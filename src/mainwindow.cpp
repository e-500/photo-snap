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

#include "mainwindow.h"

#include "photoview.h"
#include "cachebrowserwindow.h"
#include "imagemetadata.h"
#include "language.h"
#include "core/PreviewRenderer.h"
#include "core/ImageTransform.h"
#include "ui/AdjustmentPanel.h"
#include "commands/AdjustmentCommand.h"
#include "core/ImageExporter.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDebug>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QFormLayout>
#include <QGraphicsPixmapItem>
#include <QImageReader>
#include <QKeySequence>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMetaObject>
#include <QMessageBox>
#include <QPixmap>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRunnable>
#include <QStandardPaths>
#include <QSlider>
#include <QStackedWidget>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QSettings>
#include <QToolBar>
#include <QTransform>
#include <QToolButton>
#include <QtMath>
#include <QUrl>
#include <QUndoStack>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int PrefetchCacheLimitKb = 256 * 1024;

QIcon copyIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QApplication::palette().color(QPalette::ButtonText), 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(7.5, 2.5, 9, 11), 1.2, 1.2);
    painter.drawRoundedRect(QRectF(3.5, 6.5, 9, 11), 1.2, 1.2);
    return QIcon(pixmap);
}

QIcon booksIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QApplication::palette().color(QPalette::ButtonText), 1.4));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(2.5, 4, 5, 12), 1, 1);
    painter.drawLine(QPointF(5, 4.5), QPointF(5, 15.5));
    painter.drawRoundedRect(QRectF(7.5, 3, 5, 13), 1, 1);
    painter.drawLine(QPointF(10, 3.5), QPointF(10, 15.5));
    painter.drawRoundedRect(QRectF(12.5, 5, 5, 11), 1, 1);
    painter.drawLine(QPointF(15, 5.5), QPointF(15, 15.5));
    return QIcon(pixmap);
}

QIcon rotationArrowIcon(bool left)
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QApplication::palette().color(QPalette::ButtonText), 1.8,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);

    QPainterPath path;
    path.moveTo(6, 5);
    path.cubicTo(13, 3, 16, 7, 15, 11);
    path.cubicTo(14, 15, 10, 17, 7, 15);
    painter.drawPath(path);

    QPolygonF arrowHead;
    arrowHead << QPointF(3, 5) << QPointF(7, 2.5) << QPointF(7, 7.5);
    painter.setBrush(QApplication::palette().color(QPalette::ButtonText));
    painter.drawPolygon(arrowHead);
    painter.end();

    if (!left)
        pixmap = pixmap.transformed(QTransform(-1, 0, 0, 1, 20, 0));
    return QIcon(pixmap);
}

QIcon cropIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QApplication::palette().color(QPalette::ButtonText), 1.8,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path;
    path.moveTo(6, 3);
    path.lineTo(6, 14);
    path.lineTo(17, 14);
    path.moveTo(3, 6);
    path.lineTo(14, 6);
    path.lineTo(14, 17);
    painter.drawPath(path);
    return QIcon(pixmap);
}

QIcon adjustIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor color = QApplication::palette().color(QPalette::ButtonText);
    painter.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(3, 5), QPointF(17, 5));
    painter.drawLine(QPointF(3, 10), QPointF(17, 10));
    painter.drawLine(QPointF(3, 15), QPointF(17, 15));
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QPointF(8, 5), 2, 2);
    painter.drawEllipse(QPointF(13, 10), 2, 2);
    painter.drawEllipse(QPointF(6, 15), 2, 2);
    return QIcon(pixmap);
}

QIcon editTimestampIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(QApplication::palette().color(QPalette::ButtonText), 1.4);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    QPolygonF pencil;
    pencil << QPointF(4, 15) << QPointF(6, 16) << QPointF(16, 6)
           << QPointF(13, 3) << QPointF(4, 12);
    painter.drawPolygon(pencil);
    painter.drawLine(QPointF(4, 15), QPointF(3, 18));
    painter.drawLine(QPointF(4, 15), QPointF(7, 16));
    return QIcon(pixmap);
}

QIcon settingsIcon()
{
    QPixmap pixmap(20, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPolygonF gear;
    for (int tooth = 0; tooth < 8; ++tooth) {
        const qreal base = tooth * 45.0;
        for (const auto &point : {qMakePair(base, 7.0), qMakePair(base + 7.0, 9.2),
                                  qMakePair(base + 20.5, 9.2), qMakePair(base + 27.5, 7.0)}) {
            const qreal radians = qDegreesToRadians(point.first);
            gear << QPointF(10.0 + point.second * qCos(radians),
                            10.0 + point.second * qSin(radians));
        }
    }
    QPainterPath shape;
    shape.setFillRule(Qt::OddEvenFill);
    shape.addPolygon(gear);
    shape.addEllipse(QPointF(10.0, 10.0), 3.0, 3.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QApplication::palette().color(QPalette::ButtonText));
    painter.drawPath(shape);
    return QIcon(pixmap);
}

bool cropRectsNearlyEqual(const QRectF &first, const QRectF &second)
{
    constexpr qreal tolerance = 0.00000001;
    return qAbs(first.x() - second.x()) <= tolerance
        && qAbs(first.y() - second.y()) <= tolerance
        && qAbs(first.width() - second.width()) <= tolerance
        && qAbs(first.height() - second.height()) <= tolerance;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_prefetchedImages.setMaxCost(PrefetchCacheLimitKb);
    m_prefetchPool.setMaxThreadCount(1);

    setWindowTitle(QStringLiteral("Photo Snap"));
    resize(1100, 760);
    setMinimumSize(520, 360);
    auto *centralWidget = new QWidget(this);
    m_view = new PhotoView(centralWidget);
    setCentralWidget(centralWidget);
    m_adjustmentPanel = nullptr;
    m_undoStack = new QUndoStack(this);

    createActions();
    createToolbar();

    auto *centralLayout = new QVBoxLayout(centralWidget);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    auto *imageTitleBar = new QWidget(centralWidget);
    auto *imageTitleLayout = new QHBoxLayout(imageTitleBar);
    imageTitleLayout->setContentsMargins(8, 2, 8, 2);
    imageTitleLayout->setSpacing(4);
    m_rotatePanelButton = new QToolButton(imageTitleBar);
    m_rotatePanelButton->setAutoRaise(true);
    m_rotatePanelButton->setIcon(rotationArrowIcon(false));
    m_rotatePanelButton->setText(tr("Rotate"));
    m_rotatePanelButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_rotatePanelButton->setEnabled(false);
    connect(m_rotatePanelButton, &QToolButton::clicked, this, [this]() {
        activatePanel(m_activePanel == DetailPanel::Rotate
                          ? DetailPanel::None : DetailPanel::Rotate);
    });
    imageTitleLayout->addWidget(m_rotatePanelButton);
    m_cropPanelButton = new QToolButton(imageTitleBar);
    m_cropPanelButton->setAutoRaise(true);
    m_cropPanelButton->setIcon(cropIcon());
    m_cropPanelButton->setText(tr("Crop"));
    m_cropPanelButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_cropPanelButton->setEnabled(false);
    connect(m_cropPanelButton, &QToolButton::clicked, this, &MainWindow::toggleCrop);
    imageTitleLayout->addWidget(m_cropPanelButton);
    m_adjustPanelButton = new QToolButton(imageTitleBar);
    m_adjustPanelButton->setAutoRaise(true);
    m_adjustPanelButton->setIcon(adjustIcon());
    m_adjustPanelButton->setText(tr("Adjust"));
    m_adjustPanelButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_adjustPanelButton->setEnabled(false);
    connect(m_adjustPanelButton, &QToolButton::clicked, this, [this]() {
        activatePanel(m_activePanel == DetailPanel::Adjust
                          ? DetailPanel::None : DetailPanel::Adjust);
    });
    imageTitleLayout->addWidget(m_adjustPanelButton);
    m_editExifButton = new QToolButton(imageTitleBar);
    m_editExifButton->setAutoRaise(true);
    m_editExifButton->setIcon(editTimestampIcon());
    m_editExifButton->setText(tr("Metadata"));
    m_editExifButton->setEnabled(false);
    m_editExifButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_editExifButton, &QToolButton::clicked, this, &MainWindow::editExif);
    imageTitleLayout->addWidget(m_editExifButton);
    imageTitleLayout->addStretch(1);
    m_confirmButton = new QToolButton(imageTitleBar);
    m_confirmButton->setAutoRaise(true);
    m_confirmButton->setDefaultAction(m_confirmAction);
    m_confirmButton->setVisible(false);
    imageTitleLayout->addWidget(m_confirmButton);
    m_cancelButton = new QToolButton(imageTitleBar);
    m_cancelButton->setAutoRaise(true);
    m_cancelButton->setDefaultAction(m_cancelAction);
    m_cancelButton->setVisible(false);
    imageTitleLayout->addWidget(m_cancelButton);
    auto *copyButton = new QToolButton(imageTitleBar);
    copyButton->setAutoRaise(true);
    copyButton->setDefaultAction(m_copyAction);
    imageTitleLayout->addWidget(copyButton);
    m_settingsButton = new QToolButton(imageTitleBar);
    m_settingsButton->setAutoRaise(true);
    m_settingsButton->setIcon(settingsIcon());
    m_settingsButton->setText(tr("Settings"));
    m_settingsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_settingsButton, &QToolButton::clicked, this, &MainWindow::openSettings);
    imageTitleLayout->addWidget(m_settingsButton);
    m_libraryButton = new QToolButton(imageTitleBar);
    m_libraryButton->setAutoRaise(true);
    m_libraryButton->setIcon(booksIcon());
    m_libraryButton->setText(tr("Open library"));
    m_libraryButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_libraryButton, &QToolButton::clicked, m_cachedImagesAction, &QAction::trigger);
    imageTitleLayout->addWidget(m_libraryButton);
    centralLayout->addWidget(imageTitleBar);
    createDetailPanels();
    centralLayout->addWidget(m_detailPanel);
    centralLayout->addWidget(m_view, 1);
    connect(&m_document, &ImageDocument::adjustmentsChanged,
            this, &MainWindow::schedulePreview);
    connect(&m_document, &ImageDocument::documentChanged,
            this, &MainWindow::updateDocumentTitle);
    connect(&m_previewRenderer, &PreviewRenderer::previewReady,
            this, [this](quint64 requestId, const QImage &preview) {
        if (requestId != m_previewRequestId)
            return;
        m_originalPixmap = QPixmap::fromImage(preview);
        if (!m_view->isCropMode())
            m_view->setPhoto(m_originalPixmap);
    });

    auto *fileMenu = menuBar()->addMenu(tr("&File"));
    QAction *openAction = new QAction(tr("&Open…"), this);
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::chooseImage);
    fileMenu->addAction(openAction);
    addAction(openAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_exportAction);
    fileMenu->addSeparator();
    QAction *quitAction = new QAction(tr("&Quit"), this);
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
    fileMenu->addAction(quitAction);
    addAction(quitAction);

    auto *editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);

    auto *viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_zoomInAction);
    viewMenu->addAction(m_zoomOutAction);
    viewMenu->addAction(m_fitAction);
    viewMenu->addAction(m_actualSizeAction);
    viewMenu->addAction(m_rotateAction);
    viewMenu->addAction(m_copyAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_fullScreenAction);

    auto *navigateMenu = menuBar()->addMenu(tr("&Navigate"));
    navigateMenu->addAction(m_previousAction);
    navigateMenu->addAction(m_nextAction);

    menuBar()->hide();
    m_toolbar->hide();

    m_zoomLabel = new QLabel(tr("—"), this);
    m_zoomLabel->setMinimumWidth(58);
    m_zoomLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusBar()->addPermanentWidget(m_zoomLabel);
    statusBar()->showMessage(tr("Open a photo to get started · Ctrl+O"));

    connect(m_view, &PhotoView::zoomChanged, this, &MainWindow::updateZoomLabel);
    connect(m_view, &PhotoView::cropSelectionChanged,
            this, &MainWindow::updateEditActionVisibility);
    connect(m_view, &PhotoView::clicked, this, [this]() {
        if (m_cacheBrowser)
            m_cacheBrowser->clearSelection();
    });
    connect(m_view, &PhotoView::filesDropped, this, [this](const QStringList &paths) {
        if (!paths.isEmpty())
            openImage(paths.constFirst());
    });
    updateNavigationActions();
}

void MainWindow::createDetailPanels()
{
    m_detailPanel = new QStackedWidget(centralWidget());

    auto *rotatePanel = new QWidget(m_detailPanel);
    auto *rotateLayout = new QHBoxLayout(rotatePanel);
    rotateLayout->setContentsMargins(12, 8, 12, 8);
    auto *rotateLeft = new QToolButton(rotatePanel);
    rotateLeft->setAutoRaise(true);
    rotateLeft->setIcon(rotationArrowIcon(true));
    rotateLeft->setToolTip(tr("Rotate left"));
    connect(rotateLeft, &QToolButton::clicked,
            this, &MainWindow::rotateCounterClockwise);
    rotateLayout->addWidget(rotateLeft);
    m_rotationSlider = new QSlider(Qt::Horizontal, rotatePanel);
    m_rotationSlider->setRange(-60, 60);
    m_rotationSlider->setTickInterval(15);
    m_rotationSlider->setTickPosition(QSlider::TicksBelow);
    m_rotationSlider->setMinimumWidth(240);
    m_rotationSlider->setToolTip(tr("Fine rotation"));
    rotateLayout->addWidget(m_rotationSlider, 1);
    m_rotationLabel = new QLabel(QStringLiteral("0°"), rotatePanel);
    m_rotationLabel->setMinimumWidth(44);
    m_rotationLabel->setAlignment(Qt::AlignCenter);
    rotateLayout->addWidget(m_rotationLabel);
    auto *rotateRight = new QToolButton(rotatePanel);
    rotateRight->setAutoRaise(true);
    rotateRight->setIcon(rotationArrowIcon(false));
    rotateRight->setToolTip(tr("Rotate right"));
    connect(rotateRight, &QToolButton::clicked, this, &MainWindow::rotateImage);
    rotateLayout->addWidget(rotateRight);
    connect(m_rotationSlider, &QSlider::valueChanged, this, [this](int value) {
        m_rotationLabel->setText(QStringLiteral("%1°").arg(value));
        if (m_applyingAdjustmentState || !m_editSessionActive)
            return;
        m_pendingAdjustments.rotation =
            ImageTransform::normalizeRotation(m_rotationBase + value);
        updatePendingPreview();
    });
    m_detailPanel->addWidget(rotatePanel);

    auto *cropPanel = new QWidget(m_detailPanel);
    auto *cropLayout = new QHBoxLayout(cropPanel);
    cropLayout->setContentsMargins(12, 8, 12, 8);
    cropLayout->setSpacing(10);
    m_cropRatioGroup = new QButtonGroup(this);
    m_cropRatioGroup->setExclusive(true);
    const auto addPreset = [this, cropPanel, cropLayout](const QString &label, qreal ratio,
                                                        bool checked = false) {
        auto *button = new QToolButton(cropPanel);
        button->setText(label);
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setChecked(checked);
        m_cropRatioGroup->addButton(button);
        cropLayout->addWidget(button);
        connect(button, &QToolButton::toggled, this, [this, ratio](bool active) {
            if (active)
                setCropAspectRatio(ratio);
        });
    };
    addPreset(QStringLiteral("1:1"), 1.0, true);
    addPreset(QStringLiteral("4:3"), 4.0 / 3.0);
    addPreset(QStringLiteral("3:2"), 3.0 / 2.0);
    addPreset(QStringLiteral("16:9"), 16.0 / 9.0);
    auto *separator = new QWidget(cropPanel);
    separator->setFixedWidth(1);
    separator->setMinimumHeight(24);
    separator->setStyleSheet(QStringLiteral("background: palette(mid);"));
    cropLayout->addWidget(separator);
    addPreset(QStringLiteral("3:4"), 3.0 / 4.0);
    addPreset(QStringLiteral("2:3"), 2.0 / 3.0);
    addPreset(QStringLiteral("9:16"), 9.0 / 16.0);
    cropLayout->addSpacing(8);
    cropLayout->addWidget(new QLabel(tr("W"), cropPanel));
    m_cropWidthSpin = new QSpinBox(cropPanel);
    m_cropWidthSpin->setRange(1, 1000000);
    m_cropWidthSpin->setSuffix(tr(" px"));
    m_cropWidthSpin->setToolTip(tr("Crop output width in pixels"));
    cropLayout->addWidget(m_cropWidthSpin);
    cropLayout->addWidget(new QLabel(tr("H"), cropPanel));
    m_cropHeightSpin = new QSpinBox(cropPanel);
    m_cropHeightSpin->setRange(1, 1000000);
    m_cropHeightSpin->setSuffix(tr(" px"));
    m_cropHeightSpin->setToolTip(tr("Crop output height in pixels"));
    cropLayout->addWidget(m_cropHeightSpin);
    const auto setManualCropSize = [this]() {
        if (m_applyingAdjustmentState || !m_view->isCropMode())
            return;
        m_cropRatioGroup->setExclusive(false);
        for (QAbstractButton *button : m_cropRatioGroup->buttons())
            button->setChecked(false);
        m_cropRatioGroup->setExclusive(true);
        if (m_view->setCropPixelSize(
                QSize(m_cropWidthSpin->value(), m_cropHeightSpin->value()))) {
            updateCropDimensionControls();
        }
    };
    connect(m_cropWidthSpin, qOverload<int>(&QSpinBox::valueChanged),
            this, [setManualCropSize](int) { setManualCropSize(); });
    connect(m_cropHeightSpin, qOverload<int>(&QSpinBox::valueChanged),
            this, [setManualCropSize](int) { setManualCropSize(); });
    m_detailPanel->addWidget(cropPanel);

    m_adjustmentPanel = new AdjustmentPanel(m_detailPanel);
    m_detailPanel->addWidget(m_adjustmentPanel);
    connect(m_adjustmentPanel, &AdjustmentPanel::brightnessChanged,
            this, &MainWindow::setBrightness);
    connect(m_adjustmentPanel, &AdjustmentPanel::contrastChanged,
            this, &MainWindow::setContrast);
    connect(m_adjustmentPanel, &AdjustmentPanel::saturationChanged,
            this, &MainWindow::setSaturation);
    connect(m_adjustmentPanel, &AdjustmentPanel::grayscaleChanged,
            this, &MainWindow::setGrayscale);
    connect(m_adjustmentPanel, &AdjustmentPanel::sepiaChanged,
            this, &MainWindow::setSepia);
    connect(m_adjustmentPanel, &AdjustmentPanel::temperatureChanged,
            this, &MainWindow::setTemperature);
    connect(m_adjustmentPanel, &AdjustmentPanel::sharpnessChanged,
            this, &MainWindow::setSharpness);
    connect(m_adjustmentPanel, &AdjustmentPanel::resetRequested,
            this, &MainWindow::resetAdjustments);
    m_detailPanel->hide();
}

void MainWindow::openSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Settings"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *languageCombo = new QComboBox(&dialog);
    for (const QString &language : supportedLanguages())
        languageCombo->addItem(languageName(language), language);
    const QString currentLanguage = normalizedLanguage(
        QSettings().value(QStringLiteral("language"), QStringLiteral("EN-GB")).toString());
    languageCombo->setCurrentIndex(languageCombo->findData(currentLanguage));
    form->addRow(tr("Language"), languageCombo);
    layout->addLayout(form);

    auto *databasePathLabel = new QLabel(
        tr("Database file: %1").arg(QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                                         .filePath(QStringLiteral("image-cache.sqlite"))), &dialog);
    databasePathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    databasePathLabel->setWordWrap(true);
    layout->addWidget(databasePathLabel);
    auto *revealDatabaseButton = new QPushButton(tr("Reveal database in file explorer"), &dialog);
    layout->addWidget(revealDatabaseButton);
    connect(revealDatabaseButton, &QPushButton::clicked, &dialog, [this]() {
        ImageCache &cache = ImageCache::instance();
        if (!cache.initialize()) {
            QMessageBox::warning(this, tr("Image cache unavailable"), cache.errorString());
            return;
        }
        const QString directory = QFileInfo(cache.databasePath()).absolutePath();
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(directory)))
            QMessageBox::warning(this, tr("Could not open folder"), tr("Could not open %1").arg(directory));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString selectedLanguage = languageCombo->currentData().toString();
    if (selectedLanguage != currentLanguage) {
        QSettings().setValue(QStringLiteral("language"), selectedLanguage);
        QMessageBox::information(this, tr("Language changed"),
                                 tr("Restart Photo Snap to apply the language change."));
    }
}

void MainWindow::createActions()
{
    const QStyle *style = QApplication::style();
    m_previousAction = new QAction(style->standardIcon(QStyle::SP_MediaSkipBackward), tr("Previous photo"), this);
    m_previousAction->setShortcut(QKeySequence(Qt::Key_Left));
    connect(m_previousAction, &QAction::triggered, this, &MainWindow::openPreviousImage);

    m_nextAction = new QAction(style->standardIcon(QStyle::SP_MediaSkipForward), tr("Next photo"), this);
    m_nextAction->setShortcut(QKeySequence(Qt::Key_Right));
    connect(m_nextAction, &QAction::triggered, this, &MainWindow::openNextImage);

    m_zoomInAction = new QAction(style->standardIcon(QStyle::SP_ArrowUp), tr("Zoom in"), this);
    m_zoomInAction->setShortcut(QKeySequence::ZoomIn);
    connect(m_zoomInAction, &QAction::triggered, m_view, &PhotoView::zoomIn);

    m_zoomOutAction = new QAction(style->standardIcon(QStyle::SP_ArrowDown), tr("Zoom out"), this);
    m_zoomOutAction->setShortcut(QKeySequence::ZoomOut);
    connect(m_zoomOutAction, &QAction::triggered, m_view, &PhotoView::zoomOut);

    m_fitAction = new QAction(tr("Fit to window"), this);
    m_fitAction->setShortcut(QKeySequence(Qt::Key_F));
    connect(m_fitAction, &QAction::triggered, m_view, &PhotoView::fitPhoto);

    m_actualSizeAction = new QAction(tr("Actual size"), this);
    m_actualSizeAction->setShortcut(QKeySequence(Qt::Key_1));
    connect(m_actualSizeAction, &QAction::triggered, m_view, &PhotoView::showActualSize);

    m_rotateAction = new QAction(style->standardIcon(QStyle::SP_BrowserReload), tr("Rotate"), this);
    m_rotateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(m_rotateAction, &QAction::triggered, this, &MainWindow::rotateImage);

    m_rotateLeftAction = new QAction(tr("Rotate left"), this);
    connect(m_rotateLeftAction, &QAction::triggered, this, &MainWindow::rotateCounterClockwise);

    m_cropAction = new QAction(tr("Crop"), this);
    connect(m_cropAction, &QAction::triggered, this, &MainWindow::toggleCrop);

    m_confirmAction = new QAction(style->standardIcon(QStyle::SP_DialogApplyButton),
                                  tr("Confirm edits"), this);
    m_confirmAction->setEnabled(false);
    m_confirmAction->setVisible(false);
    connect(m_confirmAction, &QAction::triggered, this, &MainWindow::confirmEdits);

    m_cancelAction = new QAction(style->standardIcon(QStyle::SP_DialogCancelButton),
                                 tr("Cancel edits"), this);
    m_cancelAction->setEnabled(false);
    m_cancelAction->setVisible(false);
    connect(m_cancelAction, &QAction::triggered, this, &MainWindow::cancelEdits);

    m_copyAction = new QAction(copyIcon(), tr("Copy"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    m_copyAction->setEnabled(false);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copyImageToClipboard);

    m_exportAction = new QAction(tr("Export…"), this);
    m_exportAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    m_exportAction->setEnabled(false);
    connect(m_exportAction, &QAction::triggered, this, &MainWindow::exportImage);

    m_fullScreenAction = new QAction(tr("Full screen"), this);
    m_fullScreenAction->setShortcut(QKeySequence(Qt::Key_F11));
    connect(m_fullScreenAction, &QAction::triggered, this, &MainWindow::toggleFullScreen);

    m_cachedImagesAction = new QAction(style->standardIcon(QStyle::SP_FileDialogListView), tr("Library"), this);
    connect(m_cachedImagesAction, &QAction::triggered, this, &MainWindow::showCachedImages);
    m_cachedImagesAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+B")));

    m_undoAction = m_undoStack->createUndoAction(this, tr("Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_redoAction = m_undoStack->createRedoAction(this, tr("Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);
    connect(m_undoStack, &QUndoStack::indexChanged,
            this, [this]() {
        syncAdjustmentPanel();
        updateDocumentTitle();
        schedulePreview();
    });
    connect(m_undoStack, &QUndoStack::canUndoChanged,
            this, &MainWindow::updateDocumentTitle);
    connect(m_undoStack, &QUndoStack::canRedoChanged,
            this, &MainWindow::updateDocumentTitle);

    for (QAction *action : {m_previousAction, m_nextAction, m_zoomInAction, m_zoomOutAction,
                            m_fitAction, m_actualSizeAction, m_rotateAction, m_rotateLeftAction,
                            m_cropAction, m_confirmAction, m_cancelAction, m_copyAction,
                            m_fullScreenAction, m_cachedImagesAction, m_exportAction,
                            m_undoAction, m_redoAction})
        addAction(action);
}

void MainWindow::createToolbar()
{
    m_toolbar = addToolBar(tr("Photo tools"));
    m_toolbar->setMovable(false);
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toolbar->addAction(QApplication::style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Open"),
                        this, &MainWindow::chooseImage);
    m_toolbar->addAction(m_cachedImagesAction);
    m_toolbar->addSeparator();
    m_toolbar->addAction(m_previousAction);
    m_toolbar->addAction(m_nextAction);
    m_toolbar->addSeparator();
    m_toolbar->addAction(m_zoomOutAction);
    m_toolbar->addAction(m_zoomInAction);
    m_toolbar->addAction(m_fitAction);
    m_toolbar->addAction(m_rotateAction);
    m_toolbar->addSeparator();
    m_toolbar->addAction(m_fullScreenAction);

}

void MainWindow::showCachedImages()
{
    if (m_cacheBrowser && m_cacheBrowser->isVisible()) {
        m_cacheBrowser->hide();
        updateLibraryButtonText();
        return;
    }

    ImageCache &imageCache = ImageCache::instance();
    if (!imageCache.initialize()) {
        QMessageBox::warning(this, tr("Image cache unavailable"), imageCache.errorString());
        return;
    }

    if (!m_cacheBrowser) {
        m_cacheBrowser = new CacheBrowserWindow(&imageCache, this);
        addDockWidget(Qt::RightDockWidgetArea, m_cacheBrowser);
        resizeDocks({m_cacheBrowser}, {420}, Qt::Horizontal);
        connect(m_cacheBrowser, &CacheBrowserWindow::openImageRequested, this,
                [this](const QString &path, const QImage &thumbnail) {
            openImageWithPreview(path, thumbnail);
        });
        connect(m_cacheBrowser, &CacheBrowserWindow::selectionChanged, this, [this]() {
            const bool hasSelection = m_cacheBrowser->hasSelection();
            m_copyAction->setEnabled(!m_imageLoadPending &&
                                     (hasSelection || !m_originalPixmap.isNull()));
            m_editExifButton->setEnabled(!m_imageLoadPending &&
                                         (hasSelection || !m_currentPath.isEmpty()));
        });
        connect(m_cacheBrowser, &QDockWidget::visibilityChanged, this,
                [this]() { updateLibraryButtonText(); });
    }
    m_cacheBrowser->refresh();
    m_cacheBrowser->show();
    m_cacheBrowser->raise();
    m_cacheBrowser->activateWindow();
    updateLibraryButtonText();
}

void MainWindow::updateLibraryButtonText()
{
    if (!m_libraryButton)
        return;
    m_libraryButton->setText(tr("Open library"));
    m_libraryButton->setVisible(!m_cacheBrowser || !m_cacheBrowser->isVisible());
}

QString MainWindow::imageFilter() const
{
    QStringList extensions;
    const auto formats = QImageReader::supportedImageFormats();
    extensions.reserve(formats.size() * 2);
    for (const QByteArray &format : formats) {
        const QString extension = QString::fromLatin1(format);
        extensions.append(QStringLiteral("*.%1").arg(extension.toLower()));
        extensions.append(QStringLiteral("*.%1").arg(extension.toUpper()));
    }
    extensions.removeDuplicates();
    extensions.sort(Qt::CaseInsensitive);
    return tr("Images (%1);;All files (*)").arg(extensions.join(QLatin1Char(' ')));
}

void MainWindow::chooseImage()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open photo"),
                                                       m_currentPath.isEmpty() ? QDir::homePath()
                                                                               : QFileInfo(m_currentPath).absolutePath(),
                                                       imageFilter());
    if (!path.isEmpty())
        openImage(path);
}

void MainWindow::openImage(const QString &path)
{
    const QString absolutePath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QFileInfo fileInfo(absolutePath);
    QImage image;
    QByteArray format;
    if (PrefetchedImage *prefetched = m_prefetchedImages.object(absolutePath)) {
        if (fileInfo.exists() && fileInfo.size() == prefetched->fileSize &&
            fileInfo.lastModified().toMSecsSinceEpoch() == prefetched->modifiedMs) {
            image = prefetched->image;
            format = prefetched->format;
        } else {
            m_prefetchedImages.remove(absolutePath);
        }
    }
    if (image.isNull()) {
        QImageReader reader(absolutePath);
        reader.setAutoTransform(true);
        image = reader.read();
        format = reader.format();
        if (image.isNull()) {
            showImageOpenError(absolutePath, reader.errorString());
            return;
        }
    }

    if (!prepareToOpenImage())
        return;
    if (m_imageLoadPending) {
        ++m_imageLoadRequestId;
        setImageLoading(false);
    }
    finishOpeningImage(absolutePath, image, format);
}

void MainWindow::openImageWithPreview(const QString &path, const QImage &thumbnail)
{
    if (thumbnail.isNull()) {
        openImage(path);
        return;
    }
    if (!prepareToOpenImage())
        return;

    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    const quint64 requestId = ++m_imageLoadRequestId;
    setImageLoading(true);
    ++m_previewRequestId;
    m_activePanel = DetailPanel::None;
    m_detailPanel->hide();
    m_view->setPhoto(QPixmap::fromImage(thumbnail));
    setWindowTitle(QStringLiteral("%1 — Photo Snap").arg(QFileInfo(absolutePath).fileName()));
    statusBar()->showMessage(tr("Loading %1…").arg(QFileInfo(absolutePath).fileName()));

    m_imageLoadPool.start(QRunnable::create([this, requestId, absolutePath]() {
        QImageReader reader(absolutePath);
        reader.setAutoTransform(true);
        const QImage image = reader.read();
        const QString error = reader.errorString();
        const QByteArray format = reader.format();
        QMetaObject::invokeMethod(this, [this, requestId, absolutePath, image, error, format]() {
            if (requestId != m_imageLoadRequestId)
                return;
            if (image.isNull()) {
                const QString previousPath = m_pathBeforeImageLoad;
                const QString previousTitle = m_titleBeforeImageLoad;
                const QString previousStatus = m_statusBeforeImageLoad;
                const QPixmap previousPixmap = m_pixmapBeforeImageLoad;
                m_currentPath = previousPath;
                if (previousPixmap.isNull())
                    m_view->clearPhoto();
                else
                    m_view->setPhoto(previousPixmap);
                setWindowTitle(previousTitle);
                statusBar()->showMessage(previousStatus);
                setImageLoading(false);
                updateNavigationActions();
                showImageOpenError(absolutePath, error);
                return;
            }
            setImageLoading(false);
            finishOpeningImage(absolutePath, image, format);
        }, Qt::QueuedConnection);
    }));
}

bool MainWindow::prepareToOpenImage()
{
    if (m_editSessionActive) {
        if (m_view->isCropMode() && !captureCropSelection())
            return false;
        if (!(m_pendingAdjustments == m_editBaseline)) {
            QMessageBox confirmation(this);
            confirmation.setIcon(QMessageBox::Question);
            confirmation.setWindowTitle(tr("Unconfirmed edits"));
            confirmation.setText(
                tr("Confirm or discard the current edits before opening another photo?"));
            auto *confirmButton = confirmation.addButton(
                tr("Confirm edits"), QMessageBox::AcceptRole);
            auto *discardButton = confirmation.addButton(
                tr("Discard edits"), QMessageBox::DestructiveRole);
            auto *cancelButton = confirmation.addButton(
                QMessageBox::Cancel);
            confirmation.setDefaultButton(cancelButton);
            confirmation.exec();
            if (confirmation.clickedButton() == cancelButton)
                return false;
            if (confirmation.clickedButton() == confirmButton) {
                confirmEdits();
                if (m_editSessionActive)
                    return false;
            } else if (confirmation.clickedButton() == discardButton) {
                cancelEdits();
            } else {
                return false;
            }
        } else {
            cancelEdits();
        }
    }
    return true;
}

void MainWindow::finishOpeningImage(const QString &path, const QImage &image, const QByteArray &format)
{
    m_currentPath = QFileInfo(path).absoluteFilePath();
    m_editExifButton->setEnabled(true);
    m_rotatePanelButton->setEnabled(true);
    m_cropPanelButton->setEnabled(true);
    m_adjustPanelButton->setEnabled(true);
    m_copyAction->setEnabled(true);
    m_exportAction->setEnabled(true);
    m_originalPixmap = QPixmap::fromImage(image);
    m_document.setImage(image, m_currentPath);
    m_undoStack->clear();
    m_activePanel = DetailPanel::None;
    m_detailPanel->hide();
    updateEditActionVisibility();
    m_previewRenderer.clearCache();
    syncAdjustmentPanel();
    PreviewRenderer renderer;
    m_originalPixmap = QPixmap::fromImage(renderer.render(
        m_document.originalImage(), m_document.adjustments()));
    m_view->setPhoto(m_originalPixmap);
    setWindowTitle(QStringLiteral("%1 — Photo Snap").arg(QFileInfo(m_currentPath).fileName()));
    QStringList details = {
        QFileInfo(m_currentPath).fileName(),
        QStringLiteral("%1 × %2 px").arg(image.width()).arg(image.height()),
        QLocale().formattedDataSize(QFileInfo(m_currentPath).size()),
        QString::fromLatin1(format).toUpper()
    };
    statusBar()->showMessage(details.join(QStringLiteral("  ·  ")));
    updateNavigationActions();
    prefetchAdjacentImages();
}

void MainWindow::showImageOpenError(const QString &path, const QString &error)
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Unable to open photo"));
    dialog.setMinimumWidth(460);
    auto *layout = new QVBoxLayout(&dialog);
    auto *message = new QLabel(
        tr("Could not read “%1”.\n%2").arg(QFileInfo(path).fileName(), error), &dialog);
    message->setWordWrap(true);
    layout->addWidget(message);
    layout->addWidget(new QLabel(tr("Full path"), &dialog));
    auto *pathText = new QPlainTextEdit(&dialog);
    pathText->setReadOnly(true);
    pathText->setPlainText(QFileInfo(path).absoluteFilePath());
    pathText->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    pathText->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    pathText->setMinimumHeight(64);
    pathText->setMaximumHeight(112);
    layout->addWidget(pathText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::setImageLoading(bool loading)
{
    if (m_imageLoadPending == loading)
        return;
    m_imageLoadPending = loading;
    if (loading) {
        m_pathBeforeImageLoad = m_currentPath;
        m_titleBeforeImageLoad = windowTitle();
        m_statusBeforeImageLoad = statusBar()->currentMessage();
        m_pixmapBeforeImageLoad = m_originalPixmap;
        const QList<QAction *> actions = {
            m_previousAction, m_nextAction, m_rotateAction, m_rotateLeftAction, m_cropAction,
            m_confirmAction, m_cancelAction, m_copyAction, m_exportAction, m_undoAction, m_redoAction
        };
        for (QAction *action : actions) {
            m_savedImageLoadActions.append({action, action->isEnabled()});
            action->setEnabled(false);
        }
        const QList<QWidget *> widgets = {
            m_detailPanel, m_editExifButton, m_rotatePanelButton, m_cropPanelButton,
            m_adjustPanelButton, m_confirmButton, m_cancelButton
        };
        for (QWidget *widget : widgets) {
            m_savedImageLoadWidgets.append({widget, widget->isEnabled()});
            widget->setEnabled(false);
        }
        return;
    }

    for (const auto &state : std::as_const(m_savedImageLoadActions))
        state.first->setEnabled(state.second);
    for (const auto &state : std::as_const(m_savedImageLoadWidgets))
        state.first->setEnabled(state.second);
    m_savedImageLoadActions.clear();
    m_savedImageLoadWidgets.clear();
}

void MainWindow::prefetchAdjacentImages()
{
   const quint64 generation = m_prefetchGeneration.fetch_add(1, std::memory_order_relaxed) + 1;
   QStringList adjacentPaths;
   const QStringList files = imagesInCurrentFolder();
   if (files.size() > 1) {
       const QString currentName = QFileInfo(m_currentPath).fileName();
       const int currentIndex = files.indexOf(currentName, Qt::CaseInsensitive);
       if (currentIndex >= 0) {
           const int previousIndex = currentIndex == 0 ? files.size() - 1 : currentIndex - 1;
           const int nextIndex = currentIndex == files.size() - 1 ? 0 : currentIndex + 1;
           const QDir directory(QFileInfo(m_currentPath).absolutePath());
           for (const int index : {previousIndex, nextIndex}) {
               const QString path = QDir::cleanPath(
                   QFileInfo(directory.filePath(files.at(index))).absoluteFilePath());
               if (!adjacentPaths.contains(path))
                   adjacentPaths.append(path);
           }
       }
   }

   for (const QString &cachedPath : m_prefetchedImages.keys()) {
       if (!adjacentPaths.contains(cachedPath))
           m_prefetchedImages.remove(cachedPath);
   }

   const qint64 maximumBytes = static_cast<qint64>(PrefetchCacheLimitKb) * 1024;
   for (const QString &path : adjacentPaths) {
       const QFileInfo fileInfo(path);
       if (!fileInfo.isFile())
           continue;
       const qint64 fileSize = fileInfo.size();
       const qint64 modifiedMs = fileInfo.lastModified().toMSecsSinceEpoch();
       if (PrefetchedImage *cached = m_prefetchedImages.object(path)) {
           if (cached->fileSize == fileSize && cached->modifiedMs == modifiedMs)
               continue;
           m_prefetchedImages.remove(path);
       }

       m_prefetchPool.start(QRunnable::create(
           [this, generation, path, fileSize, modifiedMs, maximumBytes]() {
           if (m_prefetchGeneration.load(std::memory_order_relaxed) != generation)
               return;
           QImageReader reader(path);
           reader.setAutoTransform(true);
           QImage image = reader.read();
           if (image.isNull())
               return;
           const qint64 imageBytes = image.sizeInBytes();
           if (imageBytes <= 0 || imageBytes > maximumBytes)
               return;
           const QByteArray format = reader.format();
           const int costKb = static_cast<int>((imageBytes + 1023) / 1024);
           QMetaObject::invokeMethod(this,
               [this, generation, path, fileSize, modifiedMs, costKb, image, format]() {
               if (m_prefetchGeneration.load(std::memory_order_relaxed) != generation)
                   return;
               const QFileInfo currentFileInfo(path);
               if (!currentFileInfo.isFile() || currentFileInfo.size() != fileSize ||
                   currentFileInfo.lastModified().toMSecsSinceEpoch() != modifiedMs)
                   return;
               m_prefetchedImages.insert(path,
                   new PrefetchedImage{image, format, fileSize, modifiedMs}, costKb);
           }, Qt::QueuedConnection);
       }));
   }
}

QStringList MainWindow::imagesInCurrentFolder() const
{
    if (m_currentPath.isEmpty())
        return {};

    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats()) {
        const QString extension = QString::fromLatin1(format);
        patterns.append(QStringLiteral("*.%1").arg(extension.toLower()));
        patterns.append(QStringLiteral("*.%1").arg(extension.toUpper()));
    }

    QDir directory(QFileInfo(m_currentPath).absolutePath());
    QStringList files = directory.entryList(patterns, QDir::Files, QDir::Name | QDir::IgnoreCase);
    const QString currentName = QFileInfo(m_currentPath).fileName();
    if (!files.contains(currentName, Qt::CaseInsensitive))
        files.append(currentName);
    files.sort(Qt::CaseInsensitive);
    return files;
}

void MainWindow::updateNavigationActions()
{
    const QStringList files = imagesInCurrentFolder();
    const bool enabled = files.size() > 1;
    m_previousAction->setEnabled(enabled);
    m_nextAction->setEnabled(enabled);
}

void MainWindow::openPreviousImage()
{
    const QStringList files = imagesInCurrentFolder();
    if (files.size() < 2)
        return;
    const QString currentName = QFileInfo(m_currentPath).fileName();
    const int index = files.indexOf(currentName, Qt::CaseInsensitive);
    const int previous = index <= 0 ? files.size() - 1 : index - 1;
    openImage(QDir(QFileInfo(m_currentPath).absolutePath()).filePath(files.at(previous)));
}

void MainWindow::openNextImage()
{
    const QStringList files = imagesInCurrentFolder();
    if (files.size() < 2)
        return;
    const QString currentName = QFileInfo(m_currentPath).fileName();
    const int index = files.indexOf(currentName, Qt::CaseInsensitive);
    const int next = index < 0 || index == files.size() - 1 ? 0 : index + 1;
    openImage(QDir(QFileInfo(m_currentPath).absolutePath()).filePath(files.at(next)));
}

void MainWindow::rotateImage()
{
    if (m_document.originalImage().isNull())
        return;
    beginEditSession();
    if (m_activePanel != DetailPanel::Rotate)
        activatePanel(DetailPanel::Rotate);
    m_rotationBase = ImageTransform::addQuarterTurn(m_rotationBase);
    m_pendingAdjustments.rotation = m_rotationBase;
    m_applyingAdjustmentState = true;
    m_rotationSlider->setValue(0);
    m_applyingAdjustmentState = false;
    m_rotationLabel->setText(QStringLiteral("0°"));
    updatePendingPreview();
}

void MainWindow::rotateCounterClockwise()
{
    if (m_document.originalImage().isNull())
        return;
    beginEditSession();
    if (m_activePanel != DetailPanel::Rotate)
        activatePanel(DetailPanel::Rotate);
    m_rotationBase = ImageTransform::normalizeRotation(m_rotationBase - 90.0);
    m_pendingAdjustments.rotation = m_rotationBase;
    m_applyingAdjustmentState = true;
    m_rotationSlider->setValue(0);
    m_applyingAdjustmentState = false;
    m_rotationLabel->setText(QStringLiteral("0°"));
    updatePendingPreview();
}

void MainWindow::toggleCrop()
{
    if (m_document.originalImage().isNull())
        return;
    activatePanel(m_activePanel == DetailPanel::Crop
                      ? DetailPanel::None : DetailPanel::Crop);
}

void MainWindow::activatePanel(DetailPanel panel)
{
    if (m_document.originalImage().isNull())
        return;

    beginEditSession();
    const DetailPanel previousPanel = m_activePanel;
    if (previousPanel == DetailPanel::Crop) {
        if (!captureCropSelection())
            return;
        m_view->setCropMode(false);
    }

    if (panel == DetailPanel::None) {
        m_activePanel = DetailPanel::None;
        m_detailPanel->hide();
        if (previousPanel == DetailPanel::Crop)
            updatePendingPreview();
        return;
    }

    m_activePanel = panel;
    const int panelIndex = panel == DetailPanel::Rotate ? 0
        : panel == DetailPanel::Crop ? 1 : 2;
    m_detailPanel->setCurrentIndex(panelIndex);
    m_detailPanel->show();

    if (panel == DetailPanel::Crop) {
        const QImage rotatedImage = ImageTransform::rotate(
            m_document.originalImage(), m_pendingAdjustments.rotation);
        m_view->setPhoto(QPixmap::fromImage(rotatedImage));
        m_view->setCropMode(true);
        if (m_cropHasSelection) {
            const QRectF cropRect(
                m_pendingAdjustments.cropRect.x() * rotatedImage.width(),
                m_pendingAdjustments.cropRect.y() * rotatedImage.height(),
                m_pendingAdjustments.cropRect.width() * rotatedImage.width(),
                m_pendingAdjustments.cropRect.height() * rotatedImage.height());
            if (!m_view->setCropPhotoRect(cropRect)) {
                QMessageBox::warning(this, tr("Could not restore crop"),
                                     tr("The saved crop area is outside the rotated photo."));
                m_view->setCropMode(false);
                m_activePanel = DetailPanel::None;
                m_detailPanel->hide();
                return;
            }
            m_cropAspectRatio = cropRect.width() / cropRect.height();
            m_cropRatioGroup->setExclusive(false);
            for (QAbstractButton *button : m_cropRatioGroup->buttons())
                button->setChecked(false);
            m_cropRatioGroup->setExclusive(true);
        } else {
            m_view->setCropAspectRatio(m_cropAspectRatio);
            m_view->fitPhotoToRect(m_view->cropViewportRectF());
        }
        updateCropDimensionControls();
    } else if (previousPanel == DetailPanel::Crop) {
        updatePendingPreview();
    }

    if (panel == DetailPanel::Rotate)
        syncAdjustmentPanel();
}

void MainWindow::beginEditSession()
{
    if (m_editSessionActive || m_document.originalImage().isNull())
        return;

    m_editBaseline = m_document.adjustments();
    m_pendingAdjustments = m_editBaseline;
    m_editSessionActive = true;
    m_cropHasSelection = m_pendingAdjustments.cropRect != QRectF(0.0, 0.0, 1.0, 1.0);

    const double rotation = ImageTransform::normalizeRotation(m_pendingAdjustments.rotation);
    m_rotationBase = rotation;
    m_undoAction->setEnabled(false);
    m_redoAction->setEnabled(false);
    updateEditActionVisibility();
    syncAdjustmentPanel();
}

void MainWindow::confirmEdits()
{
    if (!m_editSessionActive)
        return;
    if (m_view->isCropMode() && !captureCropSelection())
        return;

    const ImageAdjustments before = m_editBaseline;
    const ImageAdjustments after = m_pendingAdjustments;
    m_view->setCropMode(false);
    m_editSessionActive = false;
    m_activePanel = DetailPanel::None;
    m_detailPanel->hide();
    updateEditActionVisibility();
    if (!(before == after)) {
        m_undoStack->push(new AdjustmentCommand(
            &m_document, before, after, tr("Edit photo"), -1));
    } else {
        schedulePreview();
    }
    m_undoAction->setEnabled(m_undoStack->canUndo());
    m_redoAction->setEnabled(m_undoStack->canRedo());
    syncAdjustmentPanel();
    updateDocumentTitle();
}

void MainWindow::cancelEdits()
{
    if (!m_editSessionActive)
        return;
    m_view->setCropMode(false);
    m_editSessionActive = false;
    m_activePanel = DetailPanel::None;
    m_pendingAdjustments = m_editBaseline;
    m_detailPanel->hide();
    updateEditActionVisibility();
    m_undoAction->setEnabled(m_undoStack->canUndo());
    m_redoAction->setEnabled(m_undoStack->canRedo());
    syncAdjustmentPanel();
    schedulePreview();
}

bool MainWindow::captureCropSelection()
{
    if (!m_view->isCropMode())
        return true;

    QRectF cropRect;
    if (!currentCropRect(&cropRect)) {
        QMessageBox::information(
            this, tr("Crop area outside photo"),
            tr("Pan or zoom the photo until it completely covers the crop area."));
        return false;
    }

    if (!cropRectsNearlyEqual(cropRect, m_pendingAdjustments.cropRect))
        m_pendingAdjustments.cropRect = cropRect;
    m_cropHasSelection = true;
    updateCropDimensionControls();
    updateEditActionVisibility();
    return true;
}

bool MainWindow::currentCropRect(QRectF *cropRect) const
{
    const QSize photoSize = m_view->photoSize();
    if (!m_view->isCropMode() || photoSize.isEmpty())
        return false;

    QRectF boundedCrop = m_view->mapViewportRectToPhoto(
        m_view->cropViewportRectF());
    const QRectF imageRect{QPointF(), QSizeF(photoSize)};
    constexpr qreal edgeTolerance = 0.000001;
    if (boundedCrop.left() < -edgeTolerance
        || boundedCrop.top() < -edgeTolerance
        || boundedCrop.right() > imageRect.right() + edgeTolerance
        || boundedCrop.bottom() > imageRect.bottom() + edgeTolerance)
        return false;
    if (qAbs(boundedCrop.left()) < edgeTolerance)
        boundedCrop.setLeft(0.0);
    if (qAbs(boundedCrop.top()) < edgeTolerance)
        boundedCrop.setTop(0.0);
    if (qAbs(boundedCrop.right() - imageRect.right()) < edgeTolerance)
        boundedCrop.setRight(imageRect.right());
    if (qAbs(boundedCrop.bottom() - imageRect.bottom()) < edgeTolerance)
        boundedCrop.setBottom(imageRect.bottom());
    if (boundedCrop.isEmpty())
        return false;

    if (cropRect) {
        *cropRect = QRectF(
            boundedCrop.x() / photoSize.width(),
            boundedCrop.y() / photoSize.height(),
            boundedCrop.width() / photoSize.width(),
            boundedCrop.height() / photoSize.height());
    }
    return true;
}

void MainWindow::updateEditActionVisibility()
{
    bool hasChanges = false;
    if (m_editSessionActive) {
        ImageAdjustments current = m_pendingAdjustments;
        if (m_view->isCropMode()) {
            QRectF cropRect;
            if (!currentCropRect(&cropRect)) {
                hasChanges = true;
            } else if (!cropRectsNearlyEqual(cropRect, current.cropRect)) {
                current.cropRect = cropRect;
            }
        }
        if (cropRectsNearlyEqual(current.cropRect, m_editBaseline.cropRect))
            current.cropRect = m_editBaseline.cropRect;
        hasChanges = hasChanges || !(current == m_editBaseline);
    }

    m_confirmAction->setVisible(hasChanges);
    m_cancelAction->setVisible(hasChanges);
    m_confirmAction->setEnabled(hasChanges);
    m_cancelAction->setEnabled(hasChanges);
    m_confirmButton->setVisible(hasChanges);
    m_cancelButton->setVisible(hasChanges);
}

void MainWindow::setCropAspectRatio(qreal ratio)
{
    if (!m_view->isCropMode())
        return;
    m_cropAspectRatio = ratio;
    m_view->setCropAspectRatio(ratio);
    m_view->fitPhotoToRect(m_view->cropViewportRectF());
    updateCropDimensionControls();
}

void MainWindow::updateCropDimensionControls()
{
    if (!m_view->isCropMode() || m_document.originalImage().isNull())
        return;
    const QImage rotatedImage = ImageTransform::rotate(
        m_document.originalImage(), m_pendingAdjustments.rotation);
    const QRectF crop = m_view->mapViewportRectToPhoto(m_view->cropViewportRectF());
    m_applyingAdjustmentState = true;
    m_cropWidthSpin->setRange(1, qMax(1, rotatedImage.width()));
    m_cropHeightSpin->setRange(1, qMax(1, rotatedImage.height()));
    if (!crop.isEmpty()) {
        m_cropWidthSpin->setValue(qBound(1, qRound(crop.width()), rotatedImage.width()));
        m_cropHeightSpin->setValue(qBound(1, qRound(crop.height()), rotatedImage.height()));
    }
    m_applyingAdjustmentState = false;
}

void MainWindow::updatePendingPreview()
{
    updateEditActionVisibility();
    if (!m_editSessionActive || m_document.originalImage().isNull()
        || m_view->isCropMode()) {
        return;
    }
    m_previewRequestId = m_previewRenderer.requestPreview(
        m_document.originalImage(), m_pendingAdjustments);
}

void MainWindow::schedulePreview()
{
    if (m_document.originalImage().isNull())
        return;
    m_previewRequestId = m_previewRenderer.requestPreview(
        m_document.originalImage(), m_document.adjustments());
}

void MainWindow::syncAdjustmentPanel()
{
    if (!m_adjustmentPanel)
        return;
    const ImageAdjustments &adjustments = m_editSessionActive
        ? m_pendingAdjustments : m_document.adjustments();
    m_applyingAdjustmentState = true;
    m_adjustmentPanel->setValues(adjustments);
    const double rotation = ImageTransform::normalizeRotation(adjustments.rotation);
    if (!m_editSessionActive)
        m_rotationBase = rotation;
    const int fineAngle = m_editSessionActive
        ? qBound(-60, qRound(ImageTransform::normalizeRotation(rotation - m_rotationBase)), 60)
        : 0;
    m_rotationSlider->setValue(fineAngle);
    m_rotationLabel->setText(QStringLiteral("%1°").arg(fineAngle));
    m_applyingAdjustmentState = false;
}

void MainWindow::updateDocumentTitle()
{
    if (m_currentPath.isEmpty()) {
        setWindowTitle(QStringLiteral("Photo Snap"));
        return;
    }
    const QString modified = m_document.isModified() ? QStringLiteral(" *") : QString();
    setWindowTitle(QStringLiteral("%1%2 — Photo Snap")
                       .arg(QFileInfo(m_currentPath).fileName(), modified));
}

void MainWindow::setBrightness(double value)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.brightness = value;
    updatePendingPreview();
}

void MainWindow::setContrast(double value)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.contrast = value;
    updatePendingPreview();
}

void MainWindow::setSaturation(double value)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.saturation = value;
    updatePendingPreview();
}

void MainWindow::setGrayscale(bool enabled)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.grayscale = enabled;
    updatePendingPreview();
}

void MainWindow::setSepia(bool enabled)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.sepia = enabled;
    updatePendingPreview();
}

void MainWindow::setTemperature(double value)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.temperature = value;
    updatePendingPreview();
}

void MainWindow::setSharpness(double value)
{
    if (m_applyingAdjustmentState || m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments.sharpness = value;
    updatePendingPreview();
}

void MainWindow::resetAdjustments()
{
    if (m_document.originalImage().isNull())
        return;
    beginEditSession();
    m_pendingAdjustments = ImageAdjustments();
    m_rotationBase = 0.0;
    m_applyingAdjustmentState = true;
    m_rotationSlider->setValue(0);
    m_adjustmentPanel->setValues(m_pendingAdjustments);
    m_applyingAdjustmentState = false;
    m_cropHasSelection = false;
    updatePendingPreview();
}

void MainWindow::undo()
{
    m_undoStack->undo();
}

void MainWindow::redo()
{
    m_undoStack->redo();
}

void MainWindow::exportImage()
{
    if (m_document.originalImage().isNull())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Export photo"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;

    auto *format = new QComboBox(&dialog);
    format->addItem(tr("JPEG"), QStringLiteral("jpg"));
    format->addItem(tr("PNG"), QStringLiteral("png"));
    format->addItem(tr("TIFF"), QStringLiteral("tiff"));
    form->addRow(tr("Format"), format);

    auto *quality = new QSpinBox(&dialog);
    quality->setRange(1, 100);
    quality->setValue(92);
    quality->setSuffix(QStringLiteral(" %"));
    form->addRow(tr("JPEG quality"), quality);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString extension = format->currentData().toString();
    QString selectedFilter;
    const QString filters = tr("JPEG (*.jpg *.jpeg);;PNG (*.png);;TIFF (*.tif *.tiff)");
    if (extension == QStringLiteral("png"))
        selectedFilter = tr("PNG (*.png)");
    else if (extension == QStringLiteral("tiff"))
        selectedFilter = tr("TIFF (*.tif *.tiff)");
    else
        selectedFilter = tr("JPEG (*.jpg *.jpeg)");
    QString defaultName = QFileInfo(m_currentPath).completeBaseName();
    defaultName += QStringLiteral("-edited.");
    defaultName += extension;
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Export photo"),
        QDir(QFileInfo(m_currentPath).absolutePath()).filePath(defaultName),
        filters, &selectedFilter);
    if (target.isEmpty())
        return;

    QString targetPath = target;
    if (QFileInfo(targetPath).suffix().isEmpty())
        targetPath += QStringLiteral(".") + extension;

    ImageExporter exporter;
    QString error;
    if (!exporter.exportImage(m_document.originalImage(),
                              m_document.adjustments(),
                              m_document.path(),
                              targetPath,
                              quality->value(),
                              &error)) {
        QMessageBox::warning(this, tr("Export failed"), error);
        return;
    }
    statusBar()->showMessage(tr("Photo exported to %1").arg(targetPath), 5000);
}

void MainWindow::copyImageToClipboard()
{
    const bool hasLibrarySelection = m_cacheBrowser && m_cacheBrowser->hasSelection();
    const QVector<ImageMetadata> selectedImages = m_cacheBrowser ? m_cacheBrowser->getSelectedImages()
                                                                  : QVector<ImageMetadata>();
    if (hasLibrarySelection) {
        if (selectedImages.isEmpty())
            return;
        QStringList selectedPaths;
        selectedPaths.reserve(selectedImages.size());
        for (const ImageMetadata &image : selectedImages)
            selectedPaths.append(image.path);
        auto *mimeData = new QMimeData;
        QList<QUrl> urls;
        urls.reserve(selectedPaths.size());
        for (const QString &path : selectedPaths)
            urls.append(QUrl::fromLocalFile(path));
        mimeData->setUrls(urls);
#ifdef Q_OS_LINUX
        QByteArray copiedFiles = "copy\n";
        for (const QUrl &url : urls) {
            copiedFiles += url.toString(QUrl::FullyEncoded).toUtf8();
            copiedFiles += '\n';
        }
        mimeData->setData("x-special/gnome-copied-files", copiedFiles);
#endif
        if (selectedPaths.size() == 1) {
            QImageReader reader(selectedPaths.constFirst());
            reader.setAutoTransform(true);
            const QImage selectedImage = reader.read();
            if (!selectedImage.isNull())
                mimeData->setImageData(selectedImage);
        }
        QApplication::clipboard()->setMimeData(mimeData);
        statusBar()->showMessage(tr("%1 selected photo(s) copied to clipboard").arg(selectedPaths.size()), 2500);
        return;
    }
    if (m_document.originalImage().isNull())
        return;
    PreviewRenderer renderer;
    const QPixmap displayedPixmap = QPixmap::fromImage(renderer.render(
        m_document.originalImage(),
        m_editSessionActive ? m_pendingAdjustments : m_document.adjustments()));
    auto *mimeData = new QMimeData;
    const QUrl currentFileUrl = QUrl::fromLocalFile(m_currentPath);
    mimeData->setUrls({currentFileUrl});
#ifdef Q_OS_LINUX
    mimeData->setData("x-special/gnome-copied-files",
                      QByteArray("copy\n") + currentFileUrl.toString(QUrl::FullyEncoded).toUtf8() + '\n');
#endif
    mimeData->setImageData(displayedPixmap.toImage());
    QApplication::clipboard()->setMimeData(mimeData);
    statusBar()->showMessage(tr("Photo copied to clipboard"), 2500);
}

void MainWindow::editExif()
{
    QStringList targetPaths;
    if (m_cacheBrowser && m_cacheBrowser->hasSelection()) {
        const QVector<ImageMetadata> selectedImages = m_cacheBrowser->getSelectedImages();
        for (const ImageMetadata &image : selectedImages)
            targetPaths.append(image.path);
    } else if (!m_currentPath.isEmpty()) {
        targetPaths.append(m_currentPath);
    }
    targetPaths.removeDuplicates();
    if (targetPaths.isEmpty())
        return;
    if (targetPaths.size() > 1 &&
        QMessageBox::question(this, tr("Edit selected photo metadata?"),
                              tr("Apply the same shooting date, GPS location, author, and copyright to all %n selected photos?",
                                 nullptr, targetPaths.size()),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    const QString initialPath = targetPaths.constFirst();
    QDateTime initialDateTime = QDateTime::fromString(readImageShotDateTime(initialPath), Qt::ISODate);
    if (!initialDateTime.isValid())
        initialDateTime = QFileInfo(initialPath).lastModified();
    double initialLatitude = 0.0;
    double initialLongitude = 0.0;
    const bool hasInitialGpsPosition = readImageGpsPosition(initialPath, &initialLatitude, &initialLongitude);

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit metadata"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *shotDateTime = new QDateTimeEdit(initialDateTime, &dialog);
    shotDateTime->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    shotDateTime->setCalendarPopup(true);
    const auto addUpdateField = [&dialog, form](const QString &label, QWidget *field, bool checked = true) {
        auto *row = new QWidget(&dialog);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto *enabled = new QCheckBox(tr("Update"), row);
        enabled->setChecked(checked);
        enabled->setToolTip(tr("When unchecked, keep each photo's existing value."));
        field->setEnabled(checked);
        rowLayout->addWidget(enabled);
        rowLayout->addWidget(field, 1);
        QObject::connect(enabled, &QCheckBox::toggled, field, &QWidget::setEnabled);
        form->addRow(label, row);
        return enabled;
    };
    auto *updateDateTime = addUpdateField(tr("Shot date/time"), shotDateTime);

    auto *latitude = new QDoubleSpinBox(&dialog);
    latitude->setRange(-90.0, 90.0);
    latitude->setDecimals(7);
    latitude->setSingleStep(0.0001);
    latitude->setValue(initialLatitude);
    auto *longitude = new QDoubleSpinBox(&dialog);
    longitude->setRange(-180.0, 180.0);
    longitude->setDecimals(7);
    longitude->setSingleStep(0.0001);
    longitude->setValue(initialLongitude);
    auto *removeGps = new QCheckBox(tr("Remove GPS location"), &dialog);
    auto *gpsEditor = new QWidget(&dialog);
    auto *gpsLayout = new QHBoxLayout(gpsEditor);
    gpsLayout->setContentsMargins(0, 0, 0, 0);
    gpsLayout->addWidget(new QLabel(tr("Latitude"), gpsEditor));
    gpsLayout->addWidget(latitude, 1);
    gpsLayout->addWidget(new QLabel(tr("Longitude"), gpsEditor));
    gpsLayout->addWidget(longitude, 1);
    gpsLayout->addWidget(removeGps);
    auto *updateGps = addUpdateField(tr("GPS location"), gpsEditor, hasInitialGpsPosition);
    connect(removeGps, &QCheckBox::toggled, &dialog, [latitude, longitude](bool remove) {
        latitude->setEnabled(!remove);
        longitude->setEnabled(!remove);
    });
    connect(updateGps, &QCheckBox::toggled, &dialog, [latitude, longitude, removeGps](bool enabled) {
        removeGps->setEnabled(enabled);
        latitude->setEnabled(enabled && !removeGps->isChecked());
        longitude->setEnabled(enabled && !removeGps->isChecked());
    });

    QSettings settings;
    auto makeSuggestionCombo = [&dialog](QStringList suggestions, const QString &currentValue) {
        auto *combo = new QComboBox(&dialog);
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        suggestions.removeDuplicates();
        if (!currentValue.trimmed().isEmpty() && !suggestions.contains(currentValue))
            suggestions.prepend(currentValue);
        combo->addItems(suggestions);
        combo->setCurrentText(currentValue);
        return combo;
    };
    QStringList authorSuggestions = settings.value(QStringLiteral("metadata/authorSuggestions")).toStringList();
    if (!authorSuggestions.contains(QStringLiteral("Photographer")))
        authorSuggestions.append(tr("Photographer"));
    auto *author = makeSuggestionCombo(authorSuggestions, readImageAuthor(initialPath));
    auto *updateAuthor = addUpdateField(tr("Author"), author);

    QStringList copyrightSuggestions = settings.value(QStringLiteral("metadata/copyrightSuggestions")).toStringList();
    copyrightSuggestions << tr("All rights reserved") << QStringLiteral("CC BY 4.0")
                        << QStringLiteral("CC BY-SA 4.0");
    auto *copyright = makeSuggestionCombo(copyrightSuggestions, readImageCopyright(initialPath));
    auto *updateCopyright = addUpdateField(tr("Copyright"), copyright);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    QPushButton *saveButton = buttons->button(QDialogButtonBox::Save);
    const auto updateSaveEnabled = [updateDateTime, updateAuthor, updateCopyright, updateGps, saveButton]() {
        saveButton->setEnabled(updateDateTime->isChecked() || updateAuthor->isChecked() ||
                                updateCopyright->isChecked() || updateGps->isChecked());
    };
    connect(updateDateTime, &QCheckBox::toggled, &dialog, updateSaveEnabled);
    connect(updateAuthor, &QCheckBox::toggled, &dialog, updateSaveEnabled);
    connect(updateCopyright, &QCheckBox::toggled, &dialog, updateSaveEnabled);
    connect(updateGps, &QCheckBox::toggled, &dialog, updateSaveEnabled);
    updateSaveEnabled();
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString shootingDateTime = updateDateTime->isChecked()
        ? shotDateTime->dateTime().toString(Qt::ISODate) : QString();
    const bool gpsPositionEnabled = updateGps->isChecked();
    const bool hasGpsPosition = gpsPositionEnabled && !removeGps->isChecked();
    QString error;
    const QString authorValue = author->currentText().trimmed();
    const QString copyrightValue = copyright->currentText().trimmed();

    auto rememberSuggestion = [](const QString &key, const QString &value) {
        if (value.isEmpty())
            return;
        QSettings recentSettings;
        QStringList values = recentSettings.value(key).toStringList();
        values.removeAll(value);
        values.prepend(value);
        while (values.size() > 20)
            values.removeLast();
        recentSettings.setValue(key, values);
    };
    rememberSuggestion(QStringLiteral("metadata/authorSuggestions"), authorValue);
    rememberSuggestion(QStringLiteral("metadata/copyrightSuggestions"), copyrightValue);

    ImageCache &cache = ImageCache::instance();
    const bool cacheAvailable = cache.initialize();
    QStringList failures;
    int saved = 0;
    for (const QString &path : std::as_const(targetPaths)) {
        error.clear();
        if (!writeImageExifMetadata(path, shotDateTime->dateTime(), authorValue, copyrightValue,
                                    updateDateTime->isChecked(), updateAuthor->isChecked(),
                                    updateCopyright->isChecked(), gpsPositionEnabled, hasGpsPosition,
                                    latitude->value(), longitude->value(), &error)) {
            failures.append(tr("%1: %2").arg(path, error));
            continue;
        }
        ++saved;
        if (!cacheAvailable)
            continue;
        QFile file(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!file.open(QIODevice::ReadOnly)) {
            failures.append(tr("%1: metadata saved, but hash could not be refreshed (%2)").arg(path, file.errorString()));
            continue;
        }
        bool hashRead = true;
        while (!file.atEnd()) {
            const QByteArray chunk = file.read(1024 * 1024);
            if (chunk.isEmpty() && file.error() != QFileDevice::NoError) {
                hashRead = false;
                failures.append(tr("%1: metadata saved, but hash could not be refreshed (%2)").arg(path, file.errorString()));
                break;
            }
            hash.addData(chunk);
        }
        if (!hashRead)
            continue;
        const QString updatedAt = QFileInfo(path).lastModified().toString(Qt::ISODate);
        const bool dateUpdated = cache.updateImageShootingDateTime(path, shootingDateTime, updatedAt);
        QString cacheError = dateUpdated ? QString() : cache.errorString();
        const bool gpsUpdated = !gpsPositionEnabled ||
            cache.updateImageGpsPosition(path, hasGpsPosition, latitude->value(), longitude->value());
        if (!gpsUpdated && cacheError.isEmpty())
            cacheError = cache.errorString();
        const bool hashUpdated = cache.updateImageHash(path, hash.result());
        if (!hashUpdated && cacheError.isEmpty())
            cacheError = cache.errorString();
        if (!dateUpdated || !gpsUpdated || !hashUpdated)
            failures.append(tr("%1: metadata saved, but the library entry could not be updated (%2)")
                                .arg(path, cacheError));
    }
    if (!failures.isEmpty())
        QMessageBox::warning(this, saved == targetPaths.size() ? tr("Some library entries could not be updated")
                                                               : tr("Some photos could not be updated"),
                             failures.join(QLatin1Char('\n')));
    if (m_cacheBrowser) {
        m_cacheBrowser->clearSelection();
        if (m_cacheBrowser->isVisible())
            m_cacheBrowser->refresh();
    }
}

void MainWindow::toggleFullScreen()
{
    if (isFullScreen()) {
        showNormal();
        if (m_wasMaximized)
            showMaximized();
        m_fullScreenAction->setText(tr("Full screen"));
    } else {
        m_wasMaximized = isMaximized();
        showFullScreen();
        m_fullScreenAction->setText(tr("Exit full screen"));
    }
}

void MainWindow::updateZoomLabel(qreal factor)
{
    m_zoomLabel->setText(m_view->hasPhoto() ? QStringLiteral("%1%").arg(qRound(factor * 100))
                                            : QStringLiteral("—"));
}
