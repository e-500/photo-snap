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

#pragma once

#include <QDialog>
#include <QStringList>

class ImageCache;
class QPushButton;
class QTableWidget;

class ScanFolderDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ScanFolderDialog(ImageCache *cache, QWidget *parent = nullptr);

signals:
    void scanRequested(const QStringList &paths);

private:
    void refreshFolders();
    void updateSelectionButtons();
    void setAllFoldersChecked(bool checked);
    void addFolder();
    void removeSelectedFolder();
    void scanSelectedFolders();

    ImageCache *m_cache = nullptr;
    QTableWidget *m_foldersTable = nullptr;
    QPushButton *m_scanButton = nullptr;
    QPushButton *m_removeButton = nullptr;
};
