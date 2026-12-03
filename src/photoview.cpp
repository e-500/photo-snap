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

#include "photoview.h"

#include <QDebug>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QDropEvent>
#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QMutex>
#include <QPixmap>
#include <QQuickItem>
#include <QQuickImageProvider>
#include <QResizeEvent>
#include <QTimer>
#include <QUrl>
#include <QQmlError>

#include <algorithm>
#include <cmath>

class PhotoImageProvider final : public QQuickImageProvider
{
public:
    PhotoImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    void setImage(const QImage &image)
    {
        QMutexLocker lock(&m_mutex);
        m_image = image;
    }

    QImage requestImage(const QString &, QSize *size, const QSize &) override
    {
        QMutexLocker lock(&m_mutex);
        if (size)
            *size = m_image.size();
        return m_image;
    }

private:
    QMutex m_mutex;
    QImage m_image;
};

PhotoView::PhotoView(QWidget *parent)
    : QQuickWidget(parent),
      m_imageProvider(new PhotoImageProvider)
{
    setResizeMode(QQuickWidget::SizeRootObjectToView);
    setClearColor(QColor(QStringLiteral("#111318")));
    setAcceptDrops(true);
    engine()->addImageProvider(QStringLiteral("photo"), m_imageProvider);
    setSource(QUrl(QStringLiteral("qrc:/qml/PhotoView.qml")));

    if (status() == QQuickWidget::Error) {
        for (const QQmlError &error : errors())
            qWarning().noquote() << error.toString();
        return;
    }

    QObject *root = rootObject();
    connect(root, SIGNAL(photoClicked()), this, SIGNAL(clicked()));
    connect(root, SIGNAL(panRequested(double,double)),
            this, SLOT(panBy(qreal,qreal)));
    connect(root, SIGNAL(zoomRequested(double,double,double)),
            this, SLOT(wheelZoom(qreal,qreal,qreal)));
    connect(root, SIGNAL(cropResizeStarted(double,double,double,double)),
            this, SLOT(beginCropResize(qreal,qreal,qreal,qreal)));
    connect(root, SIGNAL(cropResizeRequested(double,double)),
            this, SLOT(resizeCrop(qreal,qreal)));
    connect(root, SIGNAL(cropResizeFinished()),
            this, SLOT(finishCropResize()));
    m_wheelZoomTimer.setInterval(16);
    m_wheelZoomTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_wheelZoomTimer, &QTimer::timeout,
            this, &PhotoView::advanceWheelZoom);
}

void PhotoView::setPhoto(const QPixmap &pixmap)
{
    stopWheelZoom();
    m_photoSize = pixmap.size();
    m_imageProvider->setImage(pixmap.toImage());
    m_imageSource = QStringLiteral("image://photo/image_%1")
                        .arg(++m_imageRevision);
    m_hasPhoto = !pixmap.isNull();
    m_cropMode = false;
    m_cropViewportRect = {};
    m_cropPixelSize = {};
    m_cropResizeActive = false;
    m_fitToWindow = true;
    m_zoom = 1.0;
    m_imagePosition = {};
    syncRoot();
    fitPhoto();
}

void PhotoView::clearPhoto()
{
    stopWheelZoom();
    m_hasPhoto = false;
    m_photoSize = {};
    m_imageSource.clear();
    m_cropMode = false;
    m_cropViewportRect = {};
    m_cropPixelSize = {};
    m_cropResizeActive = false;
    m_fitToWindow = false;
    m_zoom = 1.0;
    m_imagePosition = {};
    syncRoot();
    emit zoomChanged(m_zoom);
}

bool PhotoView::hasPhoto() const
{
    return m_hasPhoto;
}

QSize PhotoView::photoSize() const
{
    return m_photoSize;
}

qreal PhotoView::zoomFactor() const
{
    return m_zoom;
}

void PhotoView::fitPhoto()
{
    if (!hasPhoto() || width() <= 0 || height() <= 0)
        return;

    stopWheelZoom();
    m_cropMode = false;
    m_cropViewportRect = {};
    m_cropPixelSize = {};
    m_fitToWindow = true;
    m_zoom = std::clamp(qMin(qreal(width()) / m_photoSize.width(),
                             qreal(height()) / m_photoSize.height()),
                        qreal(0.05), qreal(32.0));
    centerPhoto();
    syncRoot();
    emit zoomChanged(m_zoom);
}

void PhotoView::fitPhotoToRect(const QRect &viewportRect)
{
    fitPhotoToRect(QRectF(viewportRect));
}

void PhotoView::fitPhotoToRect(const QRectF &viewportRect)
{
    if (!hasPhoto() || viewportRect.isEmpty())
        return;

    stopWheelZoom();
    m_fitToWindow = false;
    m_cropPixelSize = {};
    const qreal factor = std::clamp(qMax(
        viewportRect.width() / m_photoSize.width(),
        viewportRect.height() / m_photoSize.height()),
        qreal(0.05), qreal(32.0));
    m_zoom = factor;
    centerPhoto();
    m_cropViewportRect = viewportRect.intersected(QRectF(rect()));
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
    if (m_cropMode)
        emit cropSelectionChanged();
}

void PhotoView::setCropMode(bool enabled)
{
    stopWheelZoom();
    m_cropMode = enabled;
    m_cropResizeActive = false;
    if (!enabled)
        m_cropPixelSize = {};
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
    emit cropSelectionChanged();
}

void PhotoView::setCropAspectRatio(qreal aspectRatio)
{
    stopWheelZoom();
    m_cropAspectRatio = aspectRatio > 0.0 ? aspectRatio : 0.0;
    m_cropPixelSize = {};
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
    if (m_cropMode)
        emit cropSelectionChanged();
}

bool PhotoView::setCropPixelSize(const QSize &pixelSize)
{
    if (!hasPhoto() || !m_cropMode || pixelSize.isEmpty()
        || pixelSize.width() > m_photoSize.width()
        || pixelSize.height() > m_photoSize.height()) {
        return false;
    }

    stopWheelZoom();
    QRectF currentPhotoRect = mapViewportRectToPhoto(m_cropViewportRect);
    if (currentPhotoRect.isEmpty())
        currentPhotoRect = QRectF(QPointF(), QSizeF(m_photoSize));
    const QPointF center = currentPhotoRect.center();
    const int left = qBound(0, qRound(center.x() - pixelSize.width() / 2.0),
                            m_photoSize.width() - pixelSize.width());
    const int top = qBound(0, qRound(center.y() - pixelSize.height() / 2.0),
                           m_photoSize.height() - pixelSize.height());
    return setCropPhotoRect(QRectF(QPointF(left, top), QSizeF(pixelSize)));
}

bool PhotoView::setCropPhotoRect(const QRectF &photoRect)
{
    const QRectF imageRect{QPointF(), QSizeF(m_photoSize)};
    if (!hasPhoto() || !m_cropMode || photoRect.isEmpty()
        || width() <= 0 || height() <= 0) {
        return false;
    }

    stopWheelZoom();
    constexpr qreal edgeTolerance = 0.000001;
    QRectF boundedPhotoRect = photoRect;
    if (boundedPhotoRect.left() < -edgeTolerance
        || boundedPhotoRect.top() < -edgeTolerance
        || boundedPhotoRect.right() > imageRect.right() + edgeTolerance
        || boundedPhotoRect.bottom() > imageRect.bottom() + edgeTolerance) {
        return false;
    }
    if (qAbs(boundedPhotoRect.left()) < edgeTolerance)
        boundedPhotoRect.setLeft(0.0);
    if (qAbs(boundedPhotoRect.top()) < edgeTolerance)
        boundedPhotoRect.setTop(0.0);
    if (qAbs(boundedPhotoRect.right() - imageRect.right()) < edgeTolerance)
        boundedPhotoRect.setRight(imageRect.right());
    if (qAbs(boundedPhotoRect.bottom() - imageRect.bottom()) < edgeTolerance)
        boundedPhotoRect.setBottom(imageRect.bottom());
    if (boundedPhotoRect.isEmpty())
        return false;

    const qreal fitFactor = qMin(
        (width() * 0.8) / boundedPhotoRect.width(),
        (height() * 0.8) / boundedPhotoRect.height());
    m_cropPixelSize = boundedPhotoRect.size();
    m_fitToWindow = false;
    m_zoom = std::clamp(fitFactor, qreal(0.000001), qreal(32.0));
    updateCropViewportRect();
    m_imagePosition = m_cropViewportRect.topLeft()
        - boundedPhotoRect.topLeft() * m_zoom;
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
    emit cropSelectionChanged();
    return true;
}

bool PhotoView::isCropMode() const
{
    return m_cropMode;
}

QRect PhotoView::cropViewportRect() const
{
    return m_cropViewportRect.toAlignedRect();
}

QRectF PhotoView::cropViewportRectF() const
{
    return m_cropViewportRect;
}

QRectF PhotoView::mapViewportRectToPhoto(const QRectF &viewportRect) const
{
    if (!hasPhoto() || m_zoom <= 0.0)
        return {};

    return QRectF((viewportRect.x() - m_imagePosition.x()) / m_zoom,
                  (viewportRect.y() - m_imagePosition.y()) / m_zoom,
                  viewportRect.width() / m_zoom,
                  viewportRect.height() / m_zoom);
}

void PhotoView::showActualSize()
{
    if (!hasPhoto())
        return;
    stopWheelZoom();
    m_fitToWindow = false;
    m_zoom = 1.0;
    centerPhoto();
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
    if (m_cropMode)
        emit cropSelectionChanged();
}

void PhotoView::zoomIn()
{
    if (hasPhoto()) {
        stopWheelZoom();
        zoomAt(m_zoom * 1.25, width() / 2.0, height() / 2.0);
    }
}

void PhotoView::zoomOut()
{
    if (hasPhoto()) {
        stopWheelZoom();
        zoomAt(m_zoom / 1.25, width() / 2.0, height() / 2.0);
    }
}

void PhotoView::zoomAt(qreal factor, qreal anchorX, qreal anchorY)
{
    if (!hasPhoto())
        return;

    const qreal minimumZoom = m_cropPixelSize.isEmpty() ? 0.05 : 0.000001;
    qreal maximumZoom = 32.0;
    if (!m_cropPixelSize.isEmpty()) {
        maximumZoom = qMin(qreal(width()) / m_cropPixelSize.width(),
                           qreal(height()) / m_cropPixelSize.height());
    }
    const qreal clamped = std::clamp(factor, minimumZoom, qMax(minimumZoom, maximumZoom));
    if (qFuzzyCompare(clamped, m_zoom))
        return;

    const qreal ratio = clamped / m_zoom;
    m_imagePosition.setX(anchorX - (anchorX - m_imagePosition.x()) * ratio);
    m_imagePosition.setY(anchorY - (anchorY - m_imagePosition.y()) * ratio);
    m_zoom = clamped;
    m_fitToWindow = false;
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
    if (m_cropMode)
        emit cropSelectionChanged();
}

void PhotoView::wheelZoom(qreal delta, qreal anchorX, qreal anchorY)
{
    if (!hasPhoto() || qFuzzyIsNull(delta))
        return;

    const bool resumingSameDirection = m_wheelZoomTimer.isActive()
        && m_wheelZoomInputClock.isValid()
        && m_wheelZoomInputClock.elapsed() > 90
        && m_wheelZoomVelocity * delta > 0.0;
    m_wheelZoomAnchor = QPointF(anchorX, anchorY);
    m_wheelZoomTargetVelocity = std::clamp(delta * 2.5, qreal(-4.0), qreal(4.0));
    if (resumingSameDirection) {
        m_wheelZoomVelocity = std::clamp(
            m_wheelZoomVelocity * 2.0, qreal(-8.0), qreal(8.0));
        m_wheelZoomTargetVelocity = std::clamp(
            m_wheelZoomTargetVelocity * 2.0, qreal(-8.0), qreal(8.0));
    }
    m_wheelZoomInputClock.start();
    if (!m_wheelZoomTimer.isActive()) {
        m_wheelZoomVelocity = 0.0;
        m_wheelZoomTickClock.start();
        m_wheelZoomTimer.start();
    }
}

void PhotoView::advanceWheelZoom()
{
    if (!hasPhoto()) {
        stopWheelZoom();
        return;
    }

    const qreal elapsedSeconds = std::clamp(
        m_wheelZoomTickClock.restart() / 1000.0, qreal(0.001), qreal(0.05));
    if (m_wheelZoomInputClock.elapsed() > 90)
        m_wheelZoomTargetVelocity = 0.0;

    const qreal acceleration = 1.0 - std::exp(-elapsedSeconds / 0.085);
    m_wheelZoomVelocity +=
        (m_wheelZoomTargetVelocity - m_wheelZoomVelocity) * acceleration;
    if (qAbs(m_wheelZoomTargetVelocity) < 0.001
        && qAbs(m_wheelZoomVelocity) < 0.02) {
        stopWheelZoom();
        return;
    }

    const qreal previousZoom = m_zoom;
    zoomAt(m_zoom * std::exp(m_wheelZoomVelocity * elapsedSeconds),
           m_wheelZoomAnchor.x(), m_wheelZoomAnchor.y());
    if (qFuzzyCompare(previousZoom, m_zoom))
        stopWheelZoom();
}

void PhotoView::stopWheelZoom()
{
    m_wheelZoomTimer.stop();
    m_wheelZoomVelocity = 0.0;
    m_wheelZoomTargetVelocity = 0.0;
    m_wheelZoomTickClock.invalidate();
    m_wheelZoomInputClock.invalidate();
}

void PhotoView::panBy(qreal dx, qreal dy)
{
    if (!hasPhoto())
        return;
    m_imagePosition += QPointF(dx, dy);
    m_fitToWindow = false;
    clampImagePosition();
    syncRoot();
    if (m_cropMode)
        emit cropSelectionChanged();
}

void PhotoView::beginCropResize(qreal horizontalDirection,
                                qreal verticalDirection,
                                qreal pointerX, qreal pointerY)
{
    if (!hasPhoto() || !m_cropMode || m_cropViewportRect.isEmpty()
        || m_zoom <= 0.0) {
        return;
    }

    stopWheelZoom();
    m_cropResizeStartPhotoRect = mapViewportRectToPhoto(m_cropViewportRect);
    m_cropResizeStartPosition = QPointF(pointerX, pointerY);
    m_cropResizeStartZoom = m_zoom;
    m_cropResizeHorizontalDirection = horizontalDirection;
    m_cropResizeVerticalDirection = verticalDirection;
    m_cropResizeActive = !m_cropResizeStartPhotoRect.isEmpty();
}

void PhotoView::resizeCrop(qreal pointerX, qreal pointerY)
{
    if (!m_cropResizeActive || m_cropResizeStartZoom <= 0.0)
        return;

    const QPointF center = m_cropResizeStartPhotoRect.center();
    const qreal deltaX = (pointerX - m_cropResizeStartPosition.x())
        / m_cropResizeStartZoom;
    const qreal deltaY = (pointerY - m_cropResizeStartPosition.y())
        / m_cropResizeStartZoom;
    const qreal maximumWidth = qMin(
        2.0 * qMin(center.x(), m_photoSize.width() - center.x()),
        width() / m_cropResizeStartZoom);
    const qreal maximumHeight = qMin(
        2.0 * qMin(center.y(), m_photoSize.height() - center.y()),
        height() / m_cropResizeStartZoom);
    if (maximumWidth <= 0.0 || maximumHeight <= 0.0)
        return;

    qreal cropWidth = m_cropResizeStartPhotoRect.width()
        + 2.0 * m_cropResizeHorizontalDirection * deltaX;
    qreal cropHeight = m_cropResizeStartPhotoRect.height()
        + 2.0 * m_cropResizeVerticalDirection * deltaY;
    if (m_cropAspectRatio > 0.0) {
        const qreal ratio = m_cropAspectRatio;
        const qreal maximumAspectWidth =
            qMin(maximumWidth, maximumHeight * ratio);
        const qreal projectedWidth =
            (ratio * ratio * cropWidth + ratio * cropHeight)
            / (1.0 + ratio * ratio);
        cropWidth = std::clamp(projectedWidth,
                               qMin(qreal(1.0), maximumAspectWidth),
                               maximumAspectWidth);
        cropHeight = cropWidth / ratio;
    } else {
        cropWidth = std::clamp(cropWidth, qMin(qreal(1.0), maximumWidth),
                               maximumWidth);
        cropHeight = std::clamp(cropHeight, qMin(qreal(1.0), maximumHeight),
                                maximumHeight);
    }

    m_cropPixelSize = QSizeF(cropWidth, cropHeight);
    updateCropViewportRect();
    m_imagePosition = m_cropViewportRect.center() - center * m_zoom;
    clampImagePosition();
    syncRoot();
    emit cropSelectionChanged();
}

void PhotoView::finishCropResize()
{
    m_cropResizeActive = false;
}

void PhotoView::resizeEvent(QResizeEvent *event)
{
    QQuickWidget::resizeEvent(event);
    if (!hasPhoto())
        return;

    const QRectF sourceCrop = mapViewportRectToPhoto(m_cropViewportRect);
    updateCropViewportRect();
    if (m_cropMode && !m_cropPixelSize.isEmpty()) {
        const QPointF topLeft(
            std::clamp(sourceCrop.left(), qreal(0.0),
                       qMax(qreal(0.0), m_photoSize.width() - m_cropPixelSize.width())),
            std::clamp(sourceCrop.top(), qreal(0.0),
                       qMax(qreal(0.0), m_photoSize.height() - m_cropPixelSize.height())));
        if (!setCropPhotoRect(QRectF(topLeft, m_cropPixelSize))) {
            clampImagePosition();
            syncRoot();
        }
        return;
    }
    if (m_fitToWindow) {
        fitPhoto();
        return;
    }
    if (!m_cropMode) {
        centerPhoto();
        syncRoot();
        return;
    }
    clampImagePosition();
    syncRoot();
    if (m_cropMode)
        emit cropSelectionChanged();
}

void PhotoView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void PhotoView::dropEvent(QDropEvent *event)
{
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile())
            paths.append(url.toLocalFile());
    }
    if (!paths.isEmpty()) {
        emit filesDropped(paths);
        event->acceptProposedAction();
    }
}

void PhotoView::centerPhoto()
{
    m_imagePosition = QPointF((width() - m_photoSize.width() * m_zoom) / 2.0,
                              (height() - m_photoSize.height() * m_zoom) / 2.0);
}

void PhotoView::updateCropViewportRect()
{
    if (!m_cropMode || width() <= 0 || height() <= 0) {
        m_cropViewportRect = {};
        return;
    }

    const int maxWidth = qMax(1, qRound(width() * 0.8));
    const int maxHeight = qMax(1, qRound(height() * 0.8));
    if (!m_cropPixelSize.isEmpty()) {
        const qreal cropWidth = m_cropPixelSize.width() * m_zoom;
        const qreal cropHeight = m_cropPixelSize.height() * m_zoom;
        m_cropViewportRect = QRectF((width() - cropWidth) / 2.0,
                                    (height() - cropHeight) / 2.0,
                                    cropWidth, cropHeight);
        return;
    }

    int cropWidth = maxWidth;
    int cropHeight = maxHeight;

    if (m_cropAspectRatio > 0.0) {
        if (qreal(maxWidth) / maxHeight > m_cropAspectRatio)
            cropWidth = qMin(maxWidth, qRound(maxHeight * m_cropAspectRatio));
        else
            cropHeight = qMin(maxHeight, qRound(maxWidth / m_cropAspectRatio));
    }

    m_cropViewportRect = QRect((width() - cropWidth) / 2,
                               (height() - cropHeight) / 2,
                               cropWidth, cropHeight);
}

void PhotoView::clampImagePosition()
{
    if (!m_cropMode || m_cropViewportRect.isEmpty())
        return;

    const qreal imageWidth = m_photoSize.width() * m_zoom;
    const qreal imageHeight = m_photoSize.height() * m_zoom;
    const qreal left = m_cropViewportRect.left();
    const qreal top = m_cropViewportRect.top();
    const qreal right = left + m_cropViewportRect.width();
    const qreal bottom = top + m_cropViewportRect.height();

    if (imageWidth < m_cropViewportRect.width())
        m_imagePosition.setX((left + right - imageWidth) / 2.0);
    else
        m_imagePosition.setX(std::clamp(m_imagePosition.x(),
                                        right - imageWidth, left));

    if (imageHeight < m_cropViewportRect.height())
        m_imagePosition.setY((top + bottom - imageHeight) / 2.0);
    else
        m_imagePosition.setY(std::clamp(m_imagePosition.y(),
                                        bottom - imageHeight, top));
}

void PhotoView::syncRoot()
{
    QQuickItem *root = rootObject();
    if (!root)
        return;

    root->setProperty("imageSource", m_imageSource);
    root->setProperty("imageWidth", m_photoSize.width());
    root->setProperty("imageHeight", m_photoSize.height());
    root->setProperty("imageX", m_imagePosition.x());
    root->setProperty("imageY", m_imagePosition.y());
    root->setProperty("zoomFactor", m_zoom);
    root->setProperty("hasPhoto", m_hasPhoto);
    root->setProperty("cropMode", m_cropMode);
    root->setProperty("cropRect", m_cropViewportRect);
}
