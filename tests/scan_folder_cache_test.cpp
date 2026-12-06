#include "imagecache.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include <algorithm>

class ScanFolderCacheTest final : public QObject
{
    Q_OBJECT

private slots:
    void persistsCompletionAndRemovesOnlyFolderCatalogEntries();
};

void ScanFolderCacheTest::persistsCompletionAndRemovesOnlyFolderCatalogEntries()
{
    static QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    QCoreApplication::setOrganizationName(QStringLiteral("PhotoSnapTests"));
    QCoreApplication::setApplicationName(
        QStringLiteral("ScanFolder-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
#if defined(Q_OS_WIN)
    qputenv("LOCALAPPDATA", dataDirectory.path().toLocal8Bit());
#elif defined(Q_OS_MACOS)
    qputenv("HOME", dataDirectory.path().toLocal8Bit());
#else
    qputenv("XDG_DATA_HOME", dataDirectory.path().toLocal8Bit());
#endif
    QStandardPaths::setTestModeEnabled(true);

    const QString folder = QDir::cleanPath(dataDirectory.filePath(QStringLiteral("archive")));
    const QString sibling = QDir::cleanPath(dataDirectory.filePath(QStringLiteral("archive-old")));
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(QDir().mkpath(sibling));

    ImageCache &cache = ImageCache::instance();
    QVERIFY2(cache.initialize(), qPrintable(cache.errorString()));
    QVERIFY2(cache.addScanFolder(folder), qPrintable(cache.errorString()));
    QVERIFY2(cache.addScanFolder(folder), qPrintable(cache.errorString()));

    const QString completedAt = QStringLiteral("2026-12-03T12:00:00.000Z");
    QVERIFY2(cache.markScanFolderCompleted(folder, completedAt), qPrintable(cache.errorString()));
    QVector<ScanFolder> folders;
    QVERIFY2(cache.scanFolders(&folders), qPrintable(cache.errorString()));
    QCOMPARE(folders.size(), 1);
    QCOMPARE(folders.first().path, folder);
    QCOMPARE(folders.first().lastCompletedScan, completedAt);

    ImageMetadata archivedImage;
    archivedImage.path = QDir(folder).filePath(
        QStringLiteral("photo-%1.jpg").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    archivedImage.format = QStringLiteral("jpg");
    archivedImage.thumbnailPng = QByteArrayLiteral("thumbnail");
    QVERIFY2(!cache.cachedImagePaths().contains(archivedImage.path),
             qPrintable(QStringLiteral("Image path already exists in %1").arg(cache.databasePath())));
    QVERIFY2(cache.addImageIfNew(archivedImage), qPrintable(cache.errorString()));
    ImageMetadata siblingImage;
    siblingImage.path = QDir(sibling).filePath(
        QStringLiteral("photo-%1.jpg").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    siblingImage.format = QStringLiteral("jpg");
    siblingImage.thumbnailPng = QByteArrayLiteral("thumbnail");
    QVERIFY2(cache.addImageIfNew(siblingImage), qPrintable(cache.errorString()));

    PhotoLabel label;
    label.guid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    label.color = QStringLiteral("#5588cc");
    label.shortText.clear();
    label.description.clear();
    label.eventStart = QStringLiteral("2026-06-01T09:00:00.000Z");
    label.eventEnd = label.eventStart;
    label.hasGpsPosition = true;
    label.gpsLatitude = 45.0;
    label.gpsLongitude = 9.0;
    label.imagePaths = {archivedImage.path};
    QVERIFY2(cache.replacePhotoLabels({label}), qPrintable(cache.errorString()));
    const QVector<ImageMetadata> labeledImages = cache.cachedImagesOrderedByDate();
    const auto labeledImage = std::find_if(labeledImages.cbegin(), labeledImages.cend(),
        [&](const ImageMetadata &image) { return image.path == archivedImage.path; });
    QVERIFY(labeledImage != labeledImages.cend());
    QCOMPARE(labeledImage->labels.size(), 1);
    QVERIFY(labeledImage->labels.first().shortText.isEmpty());

    PhotoLabelDetails editedLabel = labeledImage->labels.first();
    editedLabel.shortText = QStringLiteral("edited event");
    editedLabel.description = QStringLiteral("Edited details");
    QVERIFY2(cache.updatePhotoLabel(editedLabel), qPrintable(cache.errorString()));
    const QVector<ImageMetadata> editedImages = cache.cachedImagesOrderedByDate();
    const auto editedImage = std::find_if(editedImages.cbegin(), editedImages.cend(),
        [&](const ImageMetadata &image) { return image.path == archivedImage.path; });
    QVERIFY(editedImage != editedImages.cend());
    QCOMPARE(editedImage->labels.first().shortText, QStringLiteral("edited event"));
    QCOMPARE(editedImage->labels.first().description, QStringLiteral("Edited details"));

    PhotoLabel existingLabel;
    static_cast<PhotoLabelDetails &>(existingLabel) = editedLabel;
    existingLabel.imagePaths = {archivedImage.path};
    PhotoLabel replacementLabel;
    replacementLabel.guid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    replacementLabel.color = QStringLiteral("#cc8855");
    replacementLabel.shortText = QStringLiteral("replacement event");
    PhotoLabel untouchedLabel;
    untouchedLabel.guid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    untouchedLabel.color = QStringLiteral("#55aa88");
    untouchedLabel.shortText = QStringLiteral("untouched event");
    untouchedLabel.imagePaths = {archivedImage.path};
    QVERIFY2(cache.replacePhotoLabels({existingLabel, replacementLabel, untouchedLabel}),
             qPrintable(cache.errorString()));
    const QVector<PhotoLabelDetails> availableLabels = cache.photoLabels();
    QCOMPARE(availableLabels.size(), 3);
    QVERIFY(std::any_of(availableLabels.cbegin(), availableLabels.cend(),
        [&](const PhotoLabelDetails &available) { return available.guid == replacementLabel.guid; }));

    PhotoLabelDetails editedReplacement = replacementLabel;
    editedReplacement.shortText = QStringLiteral("edited replacement");
    editedReplacement.description = QStringLiteral("Replacement details");
    QVERIFY2(cache.reassignPhotoLabel(archivedImage.path, existingLabel.guid, editedReplacement),
             qPrintable(cache.errorString()));
    const QVector<ImageMetadata> reassignedImages = cache.cachedImagesOrderedByDate();
    const auto reassignedImage = std::find_if(reassignedImages.cbegin(), reassignedImages.cend(),
        [&](const ImageMetadata &image) { return image.path == archivedImage.path; });
    QVERIFY(reassignedImage != reassignedImages.cend());
    QCOMPARE(reassignedImage->labels.size(), 2);
    QVERIFY(std::any_of(reassignedImage->labels.cbegin(), reassignedImage->labels.cend(),
        [&](const PhotoLabelDetails &assigned) { return assigned.guid == replacementLabel.guid; }));
    QVERIFY(std::any_of(reassignedImage->labels.cbegin(), reassignedImage->labels.cend(),
        [&](const PhotoLabelDetails &assigned) { return assigned.guid == untouchedLabel.guid; }));

    const QVector<PhotoLabelDetails> updatedCatalog = cache.photoLabels();
    const auto updatedReplacementLabel = std::find_if(updatedCatalog.cbegin(), updatedCatalog.cend(),
        [&](const PhotoLabelDetails &available) { return available.guid == replacementLabel.guid; });
    QVERIFY(updatedReplacementLabel != updatedCatalog.cend());
    QCOMPARE(updatedReplacementLabel->shortText, editedReplacement.shortText);
    QCOMPARE(updatedReplacementLabel->description, editedReplacement.description);

    PhotoLabelDetails staleReplacement = editedReplacement;
    staleReplacement.shortText = QStringLiteral("must roll back");
    QVERIFY(!cache.reassignPhotoLabel(archivedImage.path, existingLabel.guid, staleReplacement));
    const QVector<ImageMetadata> unchangedImages = cache.cachedImagesOrderedByDate();
    const auto unchangedImage = std::find_if(unchangedImages.cbegin(), unchangedImages.cend(),
        [&](const ImageMetadata &image) { return image.path == archivedImage.path; });
    QVERIFY(unchangedImage != unchangedImages.cend());
    QCOMPARE(unchangedImage->labels.size(), 2);
    QVERIFY(std::any_of(unchangedImage->labels.cbegin(), unchangedImage->labels.cend(),
        [&](const PhotoLabelDetails &assigned) { return assigned.guid == replacementLabel.guid; }));
    const QVector<PhotoLabelDetails> unchangedCatalog = cache.photoLabels();
    const auto unchangedReplacementLabel = std::find_if(unchangedCatalog.cbegin(), unchangedCatalog.cend(),
        [&](const PhotoLabelDetails &available) { return available.guid == replacementLabel.guid; });
    QVERIFY(unchangedReplacementLabel != unchangedCatalog.cend());
    QCOMPARE(unchangedReplacementLabel->shortText, editedReplacement.shortText);

    QVERIFY2(cache.removeScanFolder(folder), qPrintable(cache.errorString()));
    QVERIFY2(cache.scanFolders(&folders), qPrintable(cache.errorString()));
    QVERIFY(folders.isEmpty());
    const QStringList cachedPaths = cache.cachedImagePaths();
    QVERIFY(!cachedPaths.contains(archivedImage.path));
    QVERIFY(cachedPaths.contains(siblingImage.path));
    const QVector<ImageMetadata> remainingImages = cache.cachedImagesOrderedByDate();
    const auto remainingSibling = std::find_if(remainingImages.cbegin(), remainingImages.cend(),
        [&](const ImageMetadata &image) { return image.path == siblingImage.path; });
    QVERIFY(remainingSibling != remainingImages.cend());
    QVERIFY(remainingSibling->labels.isEmpty());
}

QTEST_GUILESS_MAIN(ScanFolderCacheTest)
#include "scan_folder_cache_test.moc"
