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
#include <QDropEvent>
#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QMutex>
#include <QPixmap>
#include <QQuickItem>
#include <QQuickImageProvider>
#include <QResizeEvent>
#include <QUrl>
#include <QQmlError>

#include <algorithm>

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
            this, SLOT(zoomAt(qreal,qreal,qreal)));
}

void PhotoView::setPhoto(const QPixmap &pixmap)
{
    m_photoSize = pixmap.size();
    m_imageProvider->setImage(pixmap.toImage());
    m_imageSource = QStringLiteral("image://photo/image_%1")
                        .arg(++m_imageRevision);
    m_hasPhoto = !pixmap.isNull();
    m_cropMode = false;
    m_cropViewportRect = {};
    m_fitToWindow = true;
    m_zoom = 1.0;
    m_imagePosition = {};
    syncRoot();
    fitPhoto();
}

void PhotoView::clearPhoto()
{
    m_hasPhoto = false;
    m_photoSize = {};
    m_imageSource.clear();
    m_cropMode = false;
    m_cropViewportRect = {};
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

qreal PhotoView::zoomFactor() const
{
    return m_zoom;
}

void PhotoView::fitPhoto()
{
    if (!hasPhoto() || width() <= 0 || height() <= 0)
        return;

    m_cropMode = false;
    m_cropViewportRect = {};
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
    if (!hasPhoto() || viewportRect.isEmpty())
        return;

    m_fitToWindow = false;
    const qreal factor = std::clamp(qMax(
        viewportRect.width() / qreal(m_photoSize.width()),
        viewportRect.height() / qreal(m_photoSize.height())),
        qreal(0.05), qreal(32.0));
    m_zoom = factor;
    centerPhoto();
    m_cropViewportRect = viewportRect.intersected(rect());
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
}

void PhotoView::setCropMode(bool enabled)
{
    m_cropMode = enabled;
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
}

void PhotoView::setCropAspectRatio(qreal aspectRatio)
{
    m_cropAspectRatio = aspectRatio > 0.0 ? aspectRatio : 0.0;
    updateCropViewportRect();
    clampImagePosition();
    syncRoot();
}

bool PhotoView::isCropMode() const
{
    return m_cropMode;
}

QRect PhotoView::cropViewportRect() const
{
    return m_cropViewportRect.toAlignedRect();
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
    m_fitToWindow = false;
    m_zoom = 1.0;
    centerPhoto();
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
}

void PhotoView::zoomIn()
{
    if (hasPhoto())
        zoomAt(m_zoom * 1.25, width() / 2.0, height() / 2.0);
}

void PhotoView::zoomOut()
{
    if (hasPhoto())
        zoomAt(m_zoom / 1.25, width() / 2.0, height() / 2.0);
}

void PhotoView::zoomAt(qreal factor, qreal anchorX, qreal anchorY)
{
    if (!hasPhoto())
        return;

    const qreal clamped = std::clamp(factor, qreal(0.05), qreal(32.0));
    if (qFuzzyCompare(clamped, m_zoom))
        return;

    const qreal ratio = clamped / m_zoom;
    m_imagePosition.setX(anchorX - (anchorX - m_imagePosition.x()) * ratio);
    m_imagePosition.setY(anchorY - (anchorY - m_imagePosition.y()) * ratio);
    m_zoom = clamped;
    m_fitToWindow = false;
    clampImagePosition();
    syncRoot();
    emit zoomChanged(m_zoom);
}

void PhotoView::panBy(qreal dx, qreal dy)
{
    if (!hasPhoto())
        return;
    m_imagePosition += QPointF(dx, dy);
    m_fitToWindow = false;
    clampImagePosition();
    syncRoot();
}

void PhotoView::resizeEvent(QResizeEvent *event)
{
    QQuickWidget::resizeEvent(event);
    if (!hasPhoto())
        return;

    updateCropViewportRect();
    if (m_fitToWindow) {
        fitPhoto();
        return;
    }
    clampImagePosition();
    syncRoot();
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
