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

#include <QElapsedTimer>
#include <QPointF>
#include <QQuickWidget>
#include <QSize>
#include <QStringList>
#include <QTimer>

class PhotoImageProvider;
class QDragEnterEvent;
class QDropEvent;
class QResizeEvent;

class PhotoView final : public QQuickWidget
{
    Q_OBJECT

public:
    explicit PhotoView(QWidget *parent = nullptr);

    void setPhoto(const QPixmap &pixmap);
    void clearPhoto();
    void fitPhoto();
    void fitPhotoToRect(const QRect &viewportRect);
    void fitPhotoToRect(const QRectF &viewportRect);
    void setCropMode(bool enabled);
    void setCropAspectRatio(qreal aspectRatio);
    bool setCropPixelSize(const QSize &pixelSize);
    bool setCropPhotoRect(const QRectF &photoRect);
    bool isCropMode() const;
    QRect cropViewportRect() const;
    QRectF cropViewportRectF() const;
    QRectF mapViewportRectToPhoto(const QRectF &viewportRect) const;
    void showActualSize();
    void zoomIn();
    void zoomOut();
    qreal zoomFactor() const;
    bool hasPhoto() const;
    QSize photoSize() const;

signals:
    void zoomChanged(qreal factor);
    void cropSelectionChanged();
    void filesDropped(const QStringList &paths);
    void clicked();

private slots:
    void zoomAt(qreal factor, qreal anchorX, qreal anchorY);
    void wheelZoom(qreal delta, qreal anchorX, qreal anchorY);
    void advanceWheelZoom();
    void panBy(qreal dx, qreal dy);
    void beginCropResize(qreal horizontalDirection, qreal verticalDirection,
                         qreal pointerX, qreal pointerY);
    void resizeCrop(qreal pointerX, qreal pointerY);
    void finishCropResize();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void centerPhoto();
    void updateCropViewportRect();
    void clampImagePosition();
    void syncRoot();
    void stopWheelZoom();

    PhotoImageProvider *m_imageProvider = nullptr;
    QSize m_photoSize;
    QSizeF m_cropPixelSize;
    QPointF m_imagePosition;
    QRectF m_cropViewportRect;
    QRectF m_cropResizeStartPhotoRect;
    QPointF m_cropResizeStartPosition;
    QString m_imageSource;
    qreal m_zoom = 1.0;
    qreal m_cropAspectRatio = 1.0;
    qreal m_cropResizeHorizontalDirection = 0.0;
    qreal m_cropResizeVerticalDirection = 0.0;
    qreal m_cropResizeStartZoom = 0.0;
    qreal m_wheelZoomVelocity = 0.0;
    qreal m_wheelZoomTargetVelocity = 0.0;
    QPointF m_wheelZoomAnchor;
    QTimer m_wheelZoomTimer;
    QElapsedTimer m_wheelZoomTickClock;
    QElapsedTimer m_wheelZoomInputClock;
    quint64 m_imageRevision = 0;
    bool m_hasPhoto = false;
    bool m_fitToWindow = true;
    bool m_cropMode = false;
    bool m_cropResizeActive = false;
};
