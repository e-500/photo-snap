/*
 * Photo Snap is a free, cross-platform desktop application for managing a domestic picture archive.
 * Copyright (C) 2026 Andrea Piovesan
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "ScanFolderDialog.h"

#include "../imagecache.h"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

ScanFolderDialog::ScanFolderDialog(ImageCache *cache, QWidget *parent)
    : QDialog(parent), m_cache(cache)
{
    setWindowTitle(tr("Manage scan folders"));
    resize(760, 360);

    auto *layout = new QVBoxLayout(this);
    m_foldersTable = new QTableWidget(this);
    m_foldersTable->setColumnCount(2);
    m_foldersTable->setHorizontalHeaderLabels({tr("Folder"), tr("Last completed scan")});
    m_foldersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_foldersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_foldersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_foldersTable->horizontalHeader()->setStretchLastSection(true);
    m_foldersTable->verticalHeader()->hide();
    layout->addWidget(m_foldersTable);

    auto *buttons = new QHBoxLayout;
    auto *addButton = new QPushButton(tr("Add folder"), this);
    auto *selectAllButton = new QPushButton(tr("Select all"), this);
    auto *selectNoneButton = new QPushButton(tr("Select none"), this);
    m_scanButton = new QPushButton(tr("Rescan"), this);
    m_removeButton = new QPushButton(tr("Remove"), this);
    auto *closeButton = new QPushButton(tr("Close"), this);
    m_scanButton->setEnabled(false);
    m_removeButton->setEnabled(false);
    buttons->addWidget(addButton);
    buttons->addWidget(selectAllButton);
    buttons->addWidget(selectNoneButton);
    buttons->addStretch(1);
    buttons->addWidget(m_scanButton);
    buttons->addWidget(m_removeButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(addButton, &QPushButton::clicked, this, &ScanFolderDialog::addFolder);
    connect(selectAllButton, &QPushButton::clicked, this, [this]() { setAllFoldersChecked(true); });
    connect(selectNoneButton, &QPushButton::clicked, this, [this]() { setAllFoldersChecked(false); });
    connect(m_scanButton, &QPushButton::clicked, this, &ScanFolderDialog::scanSelectedFolders);
    connect(m_removeButton, &QPushButton::clicked, this, &ScanFolderDialog::removeSelectedFolder);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_foldersTable, &QTableWidget::itemSelectionChanged,
            this, &ScanFolderDialog::updateSelectionButtons);
    connect(m_foldersTable, &QTableWidget::itemChanged,
            this, &ScanFolderDialog::updateSelectionButtons);
    refreshFolders();
}

void ScanFolderDialog::refreshFolders()
{
    QVector<ScanFolder> folders;
    if (!m_cache || !m_cache->scanFolders(&folders)) {
        QMessageBox::warning(this, tr("Image cache unavailable"),
                             m_cache ? m_cache->errorString() : tr("Image cache unavailable"));
        return;
    }

    m_foldersTable->setRowCount(folders.size());
    for (qsizetype row = 0; row < folders.size(); ++row) {
        const ScanFolder &folder = folders.at(row);
        auto *pathItem = new QTableWidgetItem(folder.path);
        pathItem->setFlags(pathItem->flags() | Qt::ItemIsUserCheckable);
        pathItem->setCheckState(Qt::Checked);
        pathItem->setToolTip(tr("Rescan"));
        pathItem->setData(Qt::UserRole, folder.path);
        auto *dateItem = new QTableWidgetItem;
        if (folder.lastCompletedScan.isEmpty()) {
            dateItem->setText(tr("Never"));
        } else {
            QDateTime completedAt = QDateTime::fromString(folder.lastCompletedScan, Qt::ISODateWithMs);
            if (!completedAt.isValid())
                completedAt = QDateTime::fromString(folder.lastCompletedScan, Qt::ISODate);
            dateItem->setText(completedAt.isValid()
                                  ? QLocale().toString(completedAt.toLocalTime(), QLocale::ShortFormat)
                                  : folder.lastCompletedScan);
        }
        m_foldersTable->setItem(static_cast<int>(row), 0, pathItem);
        m_foldersTable->setItem(static_cast<int>(row), 1, dateItem);
    }
    m_foldersTable->resizeColumnsToContents();
    updateSelectionButtons();
}

void ScanFolderDialog::updateSelectionButtons()
{
    bool hasCheckedFolder = false;
    for (int row = 0; row < m_foldersTable->rowCount(); ++row) {
        const QTableWidgetItem *item = m_foldersTable->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            hasCheckedFolder = true;
            break;
        }
    }
    m_scanButton->setEnabled(hasCheckedFolder);
    m_removeButton->setEnabled(m_foldersTable->currentRow() >= 0);
}

void ScanFolderDialog::setAllFoldersChecked(bool checked)
{
    const QSignalBlocker blocker(m_foldersTable);
    const Qt::CheckState checkState = checked ? Qt::Checked : Qt::Unchecked;
    for (int row = 0; row < m_foldersTable->rowCount(); ++row) {
        if (QTableWidgetItem *item = m_foldersTable->item(row, 0))
            item->setCheckState(checkState);
    }
    updateSelectionButtons();
}

void ScanFolderDialog::addFolder()
{
    const QString selectedPath = QFileDialog::getExistingDirectory(
        this, tr("Choose a folder to scan"), QDir::homePath());
    if (selectedPath.isEmpty())
        return;

    const QString path = QDir::cleanPath(QFileInfo(selectedPath).absoluteFilePath());
    if (!m_cache->addScanFolder(path)) {
        QMessageBox::warning(this, tr("Could not add scan folder"), m_cache->errorString());
        return;
    }
    refreshFolders();
    for (int row = 0; row < m_foldersTable->rowCount(); ++row) {
        if (m_foldersTable->item(row, 0)->data(Qt::UserRole).toString() == path) {
            m_foldersTable->item(row, 0)->setCheckState(Qt::Checked);
            m_foldersTable->selectRow(row);
            break;
        }
    }
}

void ScanFolderDialog::removeSelectedFolder()
{
    const int row = m_foldersTable->currentRow();
    if (row < 0)
        return;
    const QString path = m_foldersTable->item(row, 0)->data(Qt::UserRole).toString();
    const auto answer = QMessageBox::question(
        this, tr("Remove scan folder?"),
        tr("Remove this folder and its pictures from the catalog?\n\n%1\n\n"
           "The original photo files will not be deleted.").arg(path),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    if (!m_cache->removeScanFolder(path)) {
        QMessageBox::warning(this, tr("Could not remove scan folder"), m_cache->errorString());
        return;
    }
    refreshFolders();
}

void ScanFolderDialog::scanSelectedFolders()
{
    QStringList paths;
    for (int row = 0; row < m_foldersTable->rowCount(); ++row) {
        const QTableWidgetItem *item = m_foldersTable->item(row, 0);
        if (item && item->checkState() == Qt::Checked)
            paths.append(item->data(Qt::UserRole).toString());
    }
    if (paths.isEmpty())
        return;
    emit scanRequested(paths);
    accept();
}
