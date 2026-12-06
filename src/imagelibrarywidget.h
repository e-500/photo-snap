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
#include "selectedimages.h"

#include <QHash>
#include <QImage>
#include <QVector>
#include <QWidget>

class QLabel;
class QGridLayout;
class QResizeEvent;
class QScrollArea;
class QToolButton;

class ImageLibraryWidget final : public QWidget
{
    Q_OBJECT

public:
    ImageLibraryWidget(ImageCache *cache, SelectedImages *selection, QString year, QString month, ImageDateMode dateMode,
                       QScrollArea *scrollArea, QWidget *parent = nullptr);
    void refresh();
    void checkScrollPrefetch();
    void clearSelection();
    void updateSelectionAppearance();
    void applyPhotoLabelChange(const QString &imagePath, const QString &oldGuid,
                               const PhotoLabelDetails &label, bool assignmentChanged);

signals:
    void openImageRequested(const QString &path, const QImage &thumbnail);
    void photoLabelChanged(const QString &imagePath, const QString &oldGuid,
                           const PhotoLabelDetails &label, bool assignmentChanged);
    void selectionChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void arrangeThumbnails();
    void loadMoreDatabaseEntries();
    void loadMoreThumbnails();
    void selectThumbnail(QWidget *thumbnail, const QString &path, Qt::KeyboardModifiers modifiers);
    QString thumbnailToolTip(const ImageMetadata &metadata) const;
    void editPhotoLabel(const QString &imagePath, const PhotoLabelDetails &label);

    ImageCache *m_cache = nullptr;
    SelectedImages *m_selection = nullptr;
    QString m_year;
    QString m_month;
    ImageDateMode m_dateMode = ImageDateMode::ShootingDate;
    QScrollArea *m_scrollArea = nullptr;
    QGridLayout *m_gridLayout = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QVector<QString> m_thumbnailPaths;
    QVector<int> m_thumbnailEntryIndices;
    QVector<ImageMetadata> m_loadedImages;
    QVector<QWidget *> m_thumbnails;
    QVector<QLabel *> m_thumbnailImageViews;
    QVector<QImage> m_thumbnailImages;
    QHash<QString, QLabel *> m_dayHeaders;
    int m_selectionAnchor = -1;
    int m_nextDatabaseOffset = 0;
    int m_nextThumbnailEntry = 0;
    int m_nextUnloadBoundary = 100;
    int m_columns = 1;
    int m_cellSize = 132;
    int m_gridTopMargin = 12;
    int m_gridVerticalSpacing = 12;
    bool m_hasMoreDatabaseEntries = true;
    bool m_loadingDatabaseEntries = false;
};
