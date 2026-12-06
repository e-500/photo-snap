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

#include "imagelibrarywidget.h"
#include "imagemetadata.h"

#include <QDateTime>
#include <QColor>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QLocale>
#include <QHBoxLayout>
#include <QSizePolicy>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <functional>
#include <utility>

namespace {
constexpr int DatabasePageSize = 1000;
constexpr int ThumbnailBatchSize = 100;
constexpr int PhotoLabelButtonHeight = 24;

QIcon photoLabelIcon(const QColor &color)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath tag;
    tag.moveTo(1.5, 5);
    tag.lineTo(8, 1.5);
    tag.lineTo(14.5, 8);
    tag.lineTo(8, 14.5);
    tag.lineTo(1.5, 8);
    tag.closeSubpath();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPath(tag);
    painter.setBrush(QColor(32, 35, 41));
    painter.drawEllipse(QPointF(8.5, 5.3), 1.2, 1.2);
    return QIcon(pixmap);
}

void setThumbnailImageStyle(QLabel *imageView, bool selected)
{
    imageView->setStyleSheet(selected
        ? QStringLiteral("border: 2px solid #55aaff; background: #202329;")
        : QStringLiteral("border: 2px solid #454b55; background: #202329;"));
}

class ThumbnailTile final : public QWidget
{
public:
    explicit ThumbnailTile(std::function<void(QWidget *, Qt::KeyboardModifiers)> selectImage,
                            std::function<void()> openImage,
                            std::function<void(const PhotoLabelDetails &)> editLabel,
                            std::function<QString()> toolTip,
                            QWidget *parent = nullptr)
        : QWidget(parent), m_selectImage(std::move(selectImage)), m_openImage(std::move(openImage)),
          m_editLabel(std::move(editLabel)), m_toolTip(std::move(toolTip))
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        m_imageView = new QLabel(this);
        m_imageView->setAlignment(Qt::AlignCenter);
        m_imageView->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_labelButtons = new QWidget(this);
        m_labelButtonsLayout = new QHBoxLayout(m_labelButtons);
        m_labelButtonsLayout->setContentsMargins(0, 0, 0, 0);
        m_labelButtonsLayout->setSpacing(0);
        m_labelButtons->setFixedHeight(PhotoLabelButtonHeight);
        layout->addWidget(m_imageView, 1, Qt::AlignCenter);
        layout->addWidget(m_labelButtons);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::ClickFocus);
    }

    QLabel *imageView() const { return m_imageView; }
    void setLabels(const QVector<PhotoLabelDetails> &labels)
    {
        while (QLayoutItem *item = m_labelButtonsLayout->takeAt(0)) {
            delete item->widget();
            delete item;
        }

        for (qsizetype index = 0; index < labels.size(); ++index) {
            const PhotoLabelDetails &label = labels.at(index);
            auto *button = new QToolButton(m_labelButtons);
            button->setAutoRaise(true);
            button->setToolButtonStyle(index == 0 ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            button->setIcon(photoLabelIcon(QColor(label.color).isValid()
                ? QColor(label.color) : QColor(QStringLiteral("#c4cbd5"))));
            button->setIconSize(QSize(16, 16));
            if (index == 0)
                button->setText(label.shortText.isEmpty() ? label.guid.left(6) : label.shortText);
            button->setToolTip(label.shortText.isEmpty() ? label.guid : label.shortText);
            if (!label.description.isEmpty())
                button->setToolTip(button->toolTip() + QStringLiteral("\n") + label.description);
            button->setCursor(Qt::PointingHandCursor);
            button->setFixedHeight(PhotoLabelButtonHeight);
            button->setSizePolicy(index == 0 ? QSizePolicy::Preferred : QSizePolicy::Fixed,
                                  QSizePolicy::Fixed);
            button->setStyleSheet(QStringLiteral(
                "QToolButton { color: #c4cbd5; border: 0; padding: 0; }"
                "QToolButton:hover { color: #ffffff; }"));
            connect(button, &QToolButton::clicked, this, [this, label]() {
                if (m_editLabel)
                    m_editLabel(label);
            });
            m_labelButtonsLayout->addWidget(button);
        }
        m_labelButtonsLayout->addStretch(1);
        m_labelButtons->setVisible(!labels.isEmpty());
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::Enter && !m_toolTipLoaded && m_toolTip) {
            setToolTip(m_toolTip());
            m_toolTipLoaded = true;
        }
        return QWidget::event(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_selectImage) {
            m_selectImage(this, event->modifiers());
            setFocus(Qt::MouseFocusReason);
        }
        QWidget::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_openImage) {
            m_openImage();
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

private:
    std::function<void(QWidget *, Qt::KeyboardModifiers)> m_selectImage;
    std::function<void()> m_openImage;
    std::function<void(const PhotoLabelDetails &)> m_editLabel;
    std::function<QString()> m_toolTip;
    QLabel *m_imageView = nullptr;
    QWidget *m_labelButtons = nullptr;
    QHBoxLayout *m_labelButtonsLayout = nullptr;
    bool m_toolTipLoaded = false;
};
}

ImageLibraryWidget::ImageLibraryWidget(ImageCache *cache, SelectedImages *selection, QString year, QString month,
                                       ImageDateMode dateMode,
                                       QScrollArea *scrollArea, QWidget *parent)
    : QWidget(parent), m_cache(cache), m_selection(selection), m_year(std::move(year)), m_month(std::move(month)),
      m_dateMode(dateMode), m_scrollArea(scrollArea)
{
    setMinimumWidth(0);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    m_gridLayout = new QGridLayout;
    m_gridLayout->setContentsMargins(12, 12, 12, 12);
    m_gridLayout->setHorizontalSpacing(12);
    m_gridLayout->setVerticalSpacing(12);
    m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto *gridHost = new QWidget(this);
    gridHost->setMinimumWidth(0);
    gridHost->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    gridHost->setLayout(m_gridLayout);
    layout->addWidget(gridHost);
    m_emptyLabel = new QLabel(tr("No photos in this year"), gridHost);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setMinimumSize(300, 150);
    m_gridLayout->addWidget(m_emptyLabel, 0, 0);

}

void ImageLibraryWidget::refresh()
{
    const bool hadSelection = m_selection && m_selection->hasSelection();
    m_dayHeaders.clear();
    m_thumbnailPaths.clear();
    m_thumbnailEntryIndices.clear();
    m_thumbnailImageViews.clear();
    m_selectionAnchor = -1;
    m_nextUnloadBoundary = ThumbnailBatchSize;
    while (QLayoutItem *item = m_gridLayout->takeAt(0)) {
        if (item->widget() && item->widget() != m_emptyLabel)
            delete item->widget();
        delete item;
    }
    m_thumbnails.clear();
    m_thumbnailImages.clear();
    m_loadedImages.clear();
    m_nextDatabaseOffset = 0;
    m_nextThumbnailEntry = 0;
    m_hasMoreDatabaseEntries = true;
    m_loadingDatabaseEntries = false;
    loadMoreDatabaseEntries();
    if (m_loadedImages.isEmpty()) {
        m_emptyLabel->setVisible(true);
        m_gridLayout->addWidget(m_emptyLabel, 0, 0);
        if (hadSelection)
            emit selectionChanged();
        return;
    }
    loadMoreThumbnails();
    if (hadSelection)
        emit selectionChanged();
}

void ImageLibraryWidget::clearSelection()
{
    m_selectionAnchor = -1;
    updateSelectionAppearance();
}

void ImageLibraryWidget::updateSelectionAppearance()
{
    for (int index = 0; index < m_thumbnails.size(); ++index) {
        const bool selected = m_selection &&
            m_selection->isImageSelected(m_thumbnailPaths.at(index), m_year, m_month);
        setThumbnailImageStyle(m_thumbnailImageViews.at(index), selected);
    }
}

void ImageLibraryWidget::applyPhotoLabelChange(const QString &imagePath, const QString &oldGuid,
                                               const PhotoLabelDetails &label, bool assignmentChanged)
{
    QVector<bool> changedImages(m_loadedImages.size(), false);
    for (int imageIndex = 0; imageIndex < m_loadedImages.size(); ++imageIndex) {
        ImageMetadata &image = m_loadedImages[imageIndex];
        bool targetLabelFound = false;
        for (PhotoLabelDetails &currentLabel : image.labels) {
            if (currentLabel.guid == label.guid) {
                currentLabel = label;
                targetLabelFound = true;
            }
        }

        if (assignmentChanged && image.path == imagePath) {
            image.labels.erase(std::remove_if(image.labels.begin(), image.labels.end(),
                [&oldGuid](const PhotoLabelDetails &currentLabel) {
                    return currentLabel.guid == oldGuid;
                }), image.labels.end());
            if (!targetLabelFound)
                image.labels.append(label);
            changedImages[imageIndex] = true;
        } else {
            changedImages[imageIndex] = targetLabelFound;
        }

        if (changedImages.at(imageIndex)) {
            std::sort(image.labels.begin(), image.labels.end(),
                [](const PhotoLabelDetails &left, const PhotoLabelDetails &right) {
                    const int textOrder = QString::compare(left.shortText, right.shortText, Qt::CaseInsensitive);
                    return textOrder == 0 ? left.guid < right.guid : textOrder < 0;
                });
        }
    }

    for (int thumbnailIndex = 0; thumbnailIndex < m_thumbnails.size(); ++thumbnailIndex) {
        const int metadataIndex = m_thumbnailEntryIndices.at(thumbnailIndex);
        if (!changedImages.at(metadataIndex))
            continue;
        static_cast<ThumbnailTile *>(m_thumbnails.at(thumbnailIndex))->setLabels(
            m_loadedImages.at(metadataIndex).labels);
    }
}

void ImageLibraryWidget::loadMoreDatabaseEntries()
{
    if (!m_cache || !m_hasMoreDatabaseEntries || m_loadingDatabaseEntries)
        return;
    m_loadingDatabaseEntries = true;
    const QVector<ImageMetadata> images =
        m_cache->cachedImagesOrderedByDate(m_nextDatabaseOffset, DatabasePageSize, m_year, m_dateMode, m_month);
    m_loadedImages += images;
    m_nextDatabaseOffset += images.size();
    m_hasMoreDatabaseEntries = images.size() == DatabasePageSize;
    m_loadingDatabaseEntries = false;
}

void ImageLibraryWidget::loadMoreThumbnails()
{
    const int targetEntry = qMin(m_nextThumbnailEntry + ThumbnailBatchSize, m_loadedImages.size());
    while (m_nextThumbnailEntry < targetEntry) {
        const int metadataIndex = m_nextThumbnailEntry++;
        const ImageMetadata metadata = m_loadedImages.at(metadataIndex);
        const QImage thumbnail = QImage::fromData(metadata.thumbnailPng, "PNG");
        if (thumbnail.isNull())
            continue;
        auto *label = new ThumbnailTile([this, path = metadata.path](QWidget *widget, Qt::KeyboardModifiers modifiers) {
            selectThumbnail(widget, path, modifiers);
        }, [this, path = metadata.path, thumbnail]() {
            emit openImageRequested(path, thumbnail);
        }, [this, path = metadata.path](const PhotoLabelDetails &label) {
            editPhotoLabel(path, label);
        }, [this, metadata]() {
            return thumbnailToolTip(metadata);
        }, this);
        label->setLabels(metadata.labels);
        const bool selected = m_selection && m_selection->isImageSelected(metadata.path, m_year, m_month);
        setThumbnailImageStyle(label->imageView(), selected);
        m_thumbnails.append(label);
        m_thumbnailImageViews.append(label->imageView());
        m_thumbnailImages.append(thumbnail);
        m_thumbnailPaths.append(metadata.path);
        m_thumbnailEntryIndices.append(metadataIndex);
    }
    arrangeThumbnails();
}

QString ImageLibraryWidget::thumbnailToolTip(const ImageMetadata &metadata) const
{
    QString shootingDate = metadata.shootingDateTime;
    const QDateTime dateTime = QDateTime::fromString(metadata.shootingDateTime, Qt::ISODate);
    if (dateTime.isValid())
        shootingDate = QLocale().toString(dateTime, QLocale::ShortFormat);
    if (shootingDate.isEmpty())
        shootingDate = QStringLiteral("—");
    const QString gpsPosition = metadata.hasGpsPosition
        ? QStringLiteral("%1, %2").arg(QLocale().toString(metadata.gpsLatitude, 'f', 6),
                                        QLocale().toString(metadata.gpsLongitude, 'f', 6))
        : QStringLiteral("—");

    QString author = readImageAuthor(metadata.path);
    QString copyright = readImageCopyright(metadata.path);
    if (author.isEmpty())
        author = QStringLiteral("—");
    if (copyright.isEmpty())
        copyright = QStringLiteral("—");

    return QStringLiteral("%1\n%2\n%3\n%4\n%5")
        .arg(tr("Shooting date: %1").arg(shootingDate), tr("GPS location: %1").arg(gpsPosition),
             tr("Author: %1").arg(author), tr("Copyright: %1").arg(copyright),
             QFileInfo(metadata.path).fileName());
}

void ImageLibraryWidget::editPhotoLabel(const QString &imagePath, const PhotoLabelDetails &label)
{
    if (!m_cache) {
        QMessageBox::warning(this, tr("Could not load photo labels"),
                             tr("Image cache unavailable."));
        return;
    }
    const QVector<PhotoLabelDetails> availableLabels = m_cache->photoLabels();
    if (availableLabels.isEmpty()) {
        QMessageBox::warning(this, tr("Could not load photo labels"),
                             m_cache->errorString().isEmpty()
                                 ? tr("No photo labels are available.")
                                 : m_cache->errorString());
        return;
    }
    const auto currentLabel = std::find_if(
        availableLabels.cbegin(), availableLabels.cend(),
        [&label](const PhotoLabelDetails &candidate) { return candidate.guid == label.guid; });
    if (currentLabel == availableLabels.cend()) {
        QMessageBox::warning(this, tr("Photo label unavailable"),
                             tr("The label assignment has changed. Refresh the library and try again."));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit photo label"));
    dialog.resize(420, 420);
    auto *form = new QFormLayout(&dialog);
    auto *labelPicker = new QComboBox(&dialog);
    labelPicker->setEditable(true);
    labelPicker->setInsertPolicy(QComboBox::NoInsert);
    labelPicker->setMaxVisibleItems(12);
    labelPicker->lineEdit()->setPlaceholderText(tr("Search labels by text"));
    labelPicker->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    labelPicker->completer()->setFilterMode(Qt::MatchContains);
    for (const PhotoLabelDetails &availableLabel : availableLabels) {
        const QString pickerText = availableLabel.shortText.isEmpty()
            ? availableLabel.guid.left(6) : availableLabel.shortText;
        labelPicker->addItem(pickerText, availableLabel.guid);
        labelPicker->setItemData(labelPicker->count() - 1, availableLabel.guid, Qt::ToolTipRole);
    }
    labelPicker->setCurrentIndex(labelPicker->findData(currentLabel->guid));

    auto *shortText = new QLineEdit(&dialog);
    auto *color = new QLineEdit(&dialog);
    color->setPlaceholderText(QStringLiteral("#RRGGBB"));
    auto *description = new QTextEdit(&dialog);
    description->setFixedHeight(72);
    auto *eventStart = new QLineEdit(&dialog);
    eventStart->setPlaceholderText(tr("ISO 8601 date and time"));
    auto *eventEnd = new QLineEdit(&dialog);
    eventEnd->setPlaceholderText(tr("ISO 8601 date and time"));
    auto *latitude = new QLineEdit(&dialog);
    auto *longitude = new QLineEdit(&dialog);

    form->addRow(tr("Label"), labelPicker);
    form->addRow(tr("Short text"), shortText);
    form->addRow(tr("Color"), color);
    form->addRow(tr("Description"), description);
    form->addRow(tr("Event start"), eventStart);
    form->addRow(tr("Event end"), eventEnd);
    form->addRow(tr("Latitude"), latitude);
    form->addRow(tr("Longitude"), longitude);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    const auto loadLabel = [shortText, color, description, eventStart, eventEnd, latitude, longitude](
                               const PhotoLabelDetails &selectedLabel) {
        shortText->setText(selectedLabel.shortText);
        color->setText(selectedLabel.color);
        description->setPlainText(selectedLabel.description);
        eventStart->setText(selectedLabel.eventStart);
        eventEnd->setText(selectedLabel.eventEnd);
        latitude->setText(selectedLabel.hasGpsPosition
                              ? QString::number(selectedLabel.gpsLatitude, 'g', 12) : QString());
        longitude->setText(selectedLabel.hasGpsPosition
                               ? QString::number(selectedLabel.gpsLongitude, 'g', 12) : QString());
    };
    QString detailSourceGuid = currentLabel->guid;
    connect(labelPicker, qOverload<int>(&QComboBox::currentIndexChanged), &dialog,
            [&, loadLabel](int index) {
        if (index < 0 || index >= availableLabels.size()) {
            detailSourceGuid = currentLabel->guid;
            loadLabel(*currentLabel);
            return;
        }
        const PhotoLabelDetails &selectedLabel = availableLabels.at(index);
        detailSourceGuid = selectedLabel.guid;
        loadLabel(selectedLabel);
    });
    loadLabel(*currentLabel);

    if (dialog.exec() != QDialog::Accepted)
        return;
    const int selectedIndex = labelPicker->currentIndex();
    const QString selectedText = labelPicker->currentText().trimmed();
    const bool hasSelection = selectedIndex >= 0 && selectedIndex < availableLabels.size() &&
        selectedText == labelPicker->itemText(selectedIndex);
    if (!selectedText.isEmpty() && !hasSelection) {
        QMessageBox::warning(this, tr("Select a photo label"),
                             tr("Choose a label from the search results."));
        return;
    }
    if (!hasSelection && detailSourceGuid != currentLabel->guid)
        loadLabel(*currentLabel);

    const PhotoLabelDetails &sourceLabel = hasSelection
        ? availableLabels.at(selectedIndex) : *currentLabel;
    PhotoLabelDetails updated = sourceLabel;
    updated.shortText = shortText->text();
    updated.color = color->text().trimmed();
    updated.description = description->toPlainText();
    updated.eventStart = eventStart->text().trimmed();
    updated.eventEnd = eventEnd->text().trimmed();
    const QColor parsedColor(updated.color);
    if (!parsedColor.isValid()) {
        QMessageBox::warning(this, tr("Invalid label color"),
                             tr("Enter a valid color such as #336699."));
        return;
    }
    updated.color = parsedColor.name(QColor::HexRgb);
    if ((!updated.eventStart.isEmpty() && !QDateTime::fromString(updated.eventStart, Qt::ISODate).isValid()) ||
        (!updated.eventEnd.isEmpty() && !QDateTime::fromString(updated.eventEnd, Qt::ISODate).isValid())) {
        QMessageBox::warning(this, tr("Invalid event date"),
                             tr("Event dates must use ISO 8601 format."));
        return;
    }
    if (!updated.eventStart.isEmpty() && !updated.eventEnd.isEmpty() &&
        QDateTime::fromString(updated.eventEnd, Qt::ISODate) <
            QDateTime::fromString(updated.eventStart, Qt::ISODate)) {
        QMessageBox::warning(this, tr("Invalid event range"),
                             tr("Event end must not be earlier than event start."));
        return;
    }

    const QString latitudeText = latitude->text().trimmed();
    const QString longitudeText = longitude->text().trimmed();
    updated.hasGpsPosition = !latitudeText.isEmpty() || !longitudeText.isEmpty();
    if (updated.hasGpsPosition) {
        bool latitudeOk = false;
        bool longitudeOk = false;
        updated.gpsLatitude = latitudeText.toDouble(&latitudeOk);
        updated.gpsLongitude = longitudeText.toDouble(&longitudeOk);
        if (!latitudeOk || !longitudeOk || !std::isfinite(updated.gpsLatitude) ||
            !std::isfinite(updated.gpsLongitude) || std::abs(updated.gpsLatitude) > 90.0 ||
            std::abs(updated.gpsLongitude) > 180.0) {
            QMessageBox::warning(this, tr("Invalid GPS coordinates"),
                                 tr("Enter both a valid latitude and longitude, or leave both blank."));
            return;
        }
    }
    const bool changingAssignment = updated.guid != currentLabel->guid;
    const bool saved = changingAssignment
        ? m_cache->reassignPhotoLabel(imagePath, currentLabel->guid, updated)
        : m_cache->updatePhotoLabel(updated);
    if (!saved) {
        QMessageBox::warning(this, changingAssignment
                                 ? tr("Could not change label assignment")
                                 : tr("Could not save photo label"),
                             m_cache->errorString());
        return;
    }
    emit photoLabelChanged(imagePath, currentLabel->guid, updated, changingAssignment);
}

void ImageLibraryWidget::checkScrollPrefetch()
{
    if (!isVisible() || m_thumbnails.isEmpty() || !m_scrollArea)
        return;
    const QPoint gridTop = mapTo(m_scrollArea->viewport(), QPoint(0, 0));
    const QRect viewportRect = m_scrollArea->viewport()->rect();
    const int gridBottom = gridTop.y() + height();
    if (gridBottom <= viewportRect.top() || gridTop.y() >= viewportRect.bottom())
        return;

    const int rowStride = qMax(1, m_cellSize + PhotoLabelButtonHeight + m_gridVerticalSpacing);
    const int visibleTop = qMax(0, -gridTop.y() - m_gridTopMargin);
    const int visibleBottom = qMax(visibleTop, viewportRect.bottom() - gridTop.y() - m_gridTopMargin);
    const int firstRow = visibleTop / rowStride;
    const int lastRow = visibleBottom / rowStride;
    const int firstVisibleIndex = qMin(m_thumbnails.size() - 1, firstRow * m_columns);
    const int lastVisibleIndex = qMin(m_thumbnails.size() - 1, (lastRow + 1) * m_columns - 1);

    const int reloadEnd = qMin(m_thumbnails.size(), lastVisibleIndex + ThumbnailBatchSize / 4 + 1);
    for (int index = firstVisibleIndex; index < reloadEnd; ++index) {
        if (!m_thumbnailImages.at(index).isNull())
            continue;
        const int metadataIndex = m_thumbnailEntryIndices.at(index);
        const QImage image = QImage::fromData(m_loadedImages.at(metadataIndex).thumbnailPng, "PNG");
        if (image.isNull())
            continue;
        m_thumbnailImages[index] = image;
        const int innerSize = qMax(1, m_cellSize - 4);
        m_thumbnailImageViews.at(index)->setPixmap(QPixmap::fromImage(image.scaled(
            innerSize, innerSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
    }

    const int nextThumbnailThreshold = qMax(0, m_thumbnails.size() - ThumbnailBatchSize / 4);
    if (lastVisibleIndex >= nextThumbnailThreshold && m_nextThumbnailEntry < m_loadedImages.size())
        loadMoreThumbnails();
    const int nextDatabaseThreshold = qMax(0, m_loadedImages.size() - DatabasePageSize / 4);
    if (m_hasMoreDatabaseEntries && lastVisibleIndex >= nextDatabaseThreshold)
        loadMoreDatabaseEntries();

    while (firstVisibleIndex >= m_nextUnloadBoundary + ThumbnailBatchSize / 4) {
        const int unloadEnd = qMin(m_nextUnloadBoundary, m_thumbnails.size());
        for (int index = m_nextUnloadBoundary - ThumbnailBatchSize; index < unloadEnd; ++index) {
            if (index < 0 || m_thumbnailImages.at(index).isNull())
                continue;
            m_thumbnailImages[index] = QImage();
            m_thumbnailImageViews.at(index)->clear();
        }
        m_nextUnloadBoundary += ThumbnailBatchSize;
    }
}

void ImageLibraryWidget::arrangeThumbnails()
{
    if (m_thumbnails.isEmpty()) {
        m_gridLayout->removeWidget(m_emptyLabel);
        m_emptyLabel->setVisible(true);
        m_gridLayout->addWidget(m_emptyLabel, 0, 0);
        return;
    }
    m_gridLayout->removeWidget(m_emptyLabel);
    m_emptyLabel->hide();
    for (QLabel *header : m_dayHeaders)
        m_gridLayout->removeWidget(header);
    for (QWidget *thumbnail : m_thumbnails)
        m_gridLayout->removeWidget(thumbnail);
    int left = 0, top = 0, right = 0, bottom = 0;
    m_gridLayout->getContentsMargins(&left, &top, &right, &bottom);
    Q_UNUSED(bottom);
    m_gridTopMargin = top;
    m_gridVerticalSpacing = m_gridLayout->verticalSpacing();
    constexpr int imageSize = 128;
    constexpr int borderWidth = 2;
    const int gap = m_gridLayout->horizontalSpacing();
    const int availableWidth = qMax(1, width() - left - right);
    const int minCellWidth = imageSize + borderWidth * 2;
    m_columns = qMax(1, (availableWidth + gap) / (minCellWidth + gap));
    m_cellSize = qMax(minCellWidth, (availableWidth - gap * (m_columns - 1)) / m_columns);
    const int innerSize = qMax(1, m_cellSize - 4);
    int row = 0;
    int column = 0;
    QString activeDay;
    for (int index = 0; index < m_thumbnails.size(); ++index) {
        QWidget *label = m_thumbnails.at(index);
        const ImageMetadata &metadata = m_loadedImages.at(m_thumbnailEntryIndices.at(index));
        const QString dateValue = m_dateMode == ImageDateMode::CreationDate
            ? metadata.creationDateTime : metadata.shootingDateTime;
        const QDateTime dateTime = QDateTime::fromString(dateValue, Qt::ISODate);
        const QString dayKey = dateTime.isValid()
            ? dateTime.date().toString(Qt::ISODate) : QStringLiteral("undated");
        if (dayKey != activeDay) {
            if (column != 0) {
                ++row;
                column = 0;
            }
            QLabel *header = m_dayHeaders.value(dayKey, nullptr);
            if (!header) {
                header = new QLabel(m_emptyLabel->parentWidget());
                header->setContentsMargins(2, 12, 2, 5);
                QFont font = header->font();
                font.setBold(true);
                header->setFont(font);
                header->setStyleSheet(QStringLiteral(
                    "color: #d9dde5; border-bottom: 1px solid #454b55;"));
                m_dayHeaders.insert(dayKey, header);
            }
            header->setText(dateTime.isValid()
                ? QLocale().toString(dateTime.date(), QStringLiteral("dddd, d MMMM yyyy"))
                : tr("Undated"));
            m_gridLayout->addWidget(header, row, 0, 1, m_columns);
            ++row;
            column = 0;
            activeDay = dayKey;
        }
        label->setFixedSize(m_cellSize, m_cellSize + PhotoLabelButtonHeight);
        const bool selected = m_selection &&
            m_selection->isImageSelected(m_thumbnailPaths.at(index), m_year, m_month);
        setThumbnailImageStyle(m_thumbnailImageViews.at(index), selected);
        if (m_thumbnailImages.at(index).isNull()) {
            m_thumbnailImageViews.at(index)->clear();
        } else {
            m_thumbnailImageViews.at(index)->setPixmap(QPixmap::fromImage(m_thumbnailImages.at(index).scaled(
                innerSize, innerSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        }
        m_gridLayout->addWidget(label, row, column);
        if (++column == m_columns) {
            ++row;
            column = 0;
        }
    }
}

void ImageLibraryWidget::selectThumbnail(QWidget *thumbnail, const QString &path,
                                         Qt::KeyboardModifiers modifiers)
{
    Q_UNUSED(thumbnail);
    const int clickedIndex = m_thumbnailPaths.indexOf(path);
    if (clickedIndex < 0)
        return;
    if (!m_selection)
        return;
    const bool control = modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::MetaModifier);
    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    if (shift && m_selectionAnchor >= 0) {
        if (!control)
            m_selection->clear();
        const int first = qMin(m_selectionAnchor, clickedIndex);
        const int last = qMax(m_selectionAnchor, clickedIndex);
        for (int index = first; index <= last; ++index)
            m_selection->setImageSelected(m_thumbnailPaths.at(index), m_year, m_month, true);
    } else if (control) {
        m_selection->toggleImage(path, m_year, m_month);
        m_selectionAnchor = clickedIndex;
    } else {
        m_selection->clear();
        m_selection->setImageSelected(path, m_year, m_month, true);
        m_selectionAnchor = clickedIndex;
    }
    updateSelectionAppearance();
    emit selectionChanged();
}

void ImageLibraryWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrangeThumbnails();
}
