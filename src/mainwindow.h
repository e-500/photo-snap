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

#include "imagecache.h"
#include "core/ImageDocument.h"
#include "core/PreviewRenderer.h"

#include <QMainWindow>
#include <QByteArray>
#include <QCache>
#include <QImage>
#include <QPair>
#include <QPixmap>
#include <QThreadPool>
#include <QStringList>
#include <QVector>

#include <atomic>

class QAction;
class QButtonGroup;
class CacheBrowserWindow;
class AdjustmentPanel;
class QUndoStack;
class QLabel;
class PhotoView;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QWidget;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    void openImage(const QString &path);

private slots:
    void chooseImage();
    void showCachedImages();
    void openPreviousImage();
    void openNextImage();
    void rotateImage();
    void rotateCounterClockwise();
    void toggleCrop();
    void setBrightness(double value);
    void setContrast(double value);
    void setSaturation(double value);
    void setGrayscale(bool enabled);
    void setSepia(bool enabled);
    void setTemperature(double value);
    void setSharpness(double value);
    void resetAdjustments();
    void undo();
    void redo();
    void copyImageToClipboard();
    void editExif();
    void toggleFullScreen();
    void updateZoomLabel(qreal factor);
    void openSettings();
    void exportImage();

private:
    struct PrefetchedImage
    {
        QImage image;
        QByteArray format;
        qint64 fileSize = 0;
        qint64 modifiedMs = 0;
    };

    enum class DetailPanel {
        None,
        Rotate,
        Crop,
        Adjust
    };

    void createActions();
    void createToolbar();
    void createDetailPanels();
    void activatePanel(DetailPanel panel);
    void beginEditSession();
    void confirmEdits();
    void cancelEdits();
    bool captureCropSelection();
    bool currentCropRect(QRectF *cropRect) const;
    void updateEditActionVisibility();
    void updatePendingPreview();
    void updateCropDimensionControls();
    void setCropAspectRatio(qreal ratio);
    void updateLibraryButtonText();
    void updateNavigationActions();
    void schedulePreview();
    void updateDocumentTitle();
    void syncAdjustmentPanel();
    void prefetchAdjacentImages();
    QStringList imagesInCurrentFolder() const;
    QString imageFilter() const;
    void openImageWithPreview(const QString &path, const QImage &thumbnail);
    bool prepareToOpenImage();
    void finishOpeningImage(const QString &path, const QImage &image, const QByteArray &format);
    void showImageOpenError(const QString &path, const QString &error);
    void setImageLoading(bool loading);

    PhotoView *m_view = nullptr;
    QAction *m_previousAction = nullptr;
    QAction *m_nextAction = nullptr;
    QAction *m_zoomInAction = nullptr;
    QAction *m_zoomOutAction = nullptr;
    QAction *m_fitAction = nullptr;
    QAction *m_actualSizeAction = nullptr;
    QAction *m_rotateAction = nullptr;
    QAction *m_rotateLeftAction = nullptr;
    QAction *m_cropAction = nullptr;
    QAction *m_confirmAction = nullptr;
    QAction *m_cancelAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_exportAction = nullptr;
    QAction *m_fullScreenAction = nullptr;
    QAction *m_cachedImagesAction = nullptr;
    QToolBar *m_toolbar = nullptr;
    QToolButton *m_editExifButton = nullptr;
    QToolButton *m_libraryButton = nullptr;
    QToolButton *m_settingsButton = nullptr;
    QToolButton *m_rotatePanelButton = nullptr;
    QToolButton *m_cropPanelButton = nullptr;
    QToolButton *m_adjustPanelButton = nullptr;
    QToolButton *m_confirmButton = nullptr;
    QToolButton *m_cancelButton = nullptr;
    QSlider *m_rotationSlider = nullptr;
    QLabel *m_rotationLabel = nullptr;
    QSpinBox *m_cropWidthSpin = nullptr;
    QSpinBox *m_cropHeightSpin = nullptr;
    QButtonGroup *m_cropRatioGroup = nullptr;
    QStackedWidget *m_detailPanel = nullptr;
    CacheBrowserWindow *m_cacheBrowser = nullptr;
    QString m_currentPath;
    ImageDocument m_document;
    QPixmap m_originalPixmap;
    double m_rotationBase = 0.0;
    AdjustmentPanel *m_adjustmentPanel = nullptr;
    PreviewRenderer m_previewRenderer;
    quint64 m_previewRequestId = 0;
    QUndoStack *m_undoStack = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    bool m_applyingAdjustmentState = false;
    ImageAdjustments m_editBaseline;
    ImageAdjustments m_pendingAdjustments;
    DetailPanel m_activePanel = DetailPanel::None;
    qreal m_cropAspectRatio = 1.0;
    QLabel *m_zoomLabel = nullptr;
    bool m_wasMaximized = false;
    bool m_editSessionActive = false;
    bool m_cropHasSelection = false;
    bool m_imageLoadPending = false;
    quint64 m_imageLoadRequestId = 0;
    QString m_pathBeforeImageLoad;
    QString m_titleBeforeImageLoad;
    QString m_statusBeforeImageLoad;
    QPixmap m_pixmapBeforeImageLoad;
    QVector<QPair<QAction *, bool>> m_savedImageLoadActions;
    QVector<QPair<QWidget *, bool>> m_savedImageLoadWidgets;
    QThreadPool m_imageLoadPool;
    QCache<QString, PrefetchedImage> m_prefetchedImages;
    QThreadPool m_prefetchPool;
    std::atomic<quint64> m_prefetchGeneration{0};
};
