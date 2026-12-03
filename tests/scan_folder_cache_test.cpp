#include "imagecache.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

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

    QVERIFY2(cache.removeScanFolder(folder), qPrintable(cache.errorString()));
    QVERIFY2(cache.scanFolders(&folders), qPrintable(cache.errorString()));
    QVERIFY(folders.isEmpty());
    const QStringList cachedPaths = cache.cachedImagePaths();
    QVERIFY(!cachedPaths.contains(archivedImage.path));
    QVERIFY(cachedPaths.contains(siblingImage.path));
}

QTEST_GUILESS_MAIN(ScanFolderCacheTest)
#include "scan_folder_cache_test.moc"
