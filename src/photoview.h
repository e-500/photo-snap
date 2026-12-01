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

#include <QPointF>
#include <QQuickWidget>
#include <QStringList>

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
    void setCropMode(bool enabled);
    void setCropAspectRatio(qreal aspectRatio);
    bool isCropMode() const;
    QRect cropViewportRect() const;
    QRectF mapViewportRectToPhoto(const QRectF &viewportRect) const;
    void showActualSize();
    void zoomIn();
    void zoomOut();
    qreal zoomFactor() const;
    bool hasPhoto() const;

signals:
    void zoomChanged(qreal factor);
    void filesDropped(const QStringList &paths);
    void clicked();

private slots:
    void zoomAt(qreal factor, qreal anchorX, qreal anchorY);
    void panBy(qreal dx, qreal dy);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void centerPhoto();
    void updateCropViewportRect();
    void clampImagePosition();
    void syncRoot();

    PhotoImageProvider *m_imageProvider = nullptr;
    QSize m_photoSize;
    QPointF m_imagePosition;
    QRectF m_cropViewportRect;
    QString m_imageSource;
    qreal m_zoom = 1.0;
    qreal m_cropAspectRatio = 1.0;
    quint64 m_imageRevision = 0;
    bool m_hasPhoto = false;
    bool m_fitToWindow = true;
    bool m_cropMode = false;
};
