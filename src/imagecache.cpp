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

#include "imagecache.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QSet>
#include <QUuid>
#include <QVariant>

#include <cmath>
#include <utility>

namespace {
constexpr quint8 ListImagesRequest = 1;
constexpr quint8 ListPathsRequest = 2;
constexpr quint8 AddImageRequest = 3;
constexpr quint8 HideImageRequest = 4;
constexpr quint8 DeleteImageRequest = 5;
constexpr quint8 UnhideImageRequest = 6;
constexpr quint8 UpdateImageDateRequest = 7;
constexpr quint8 ListImageYearsRequest = 8;
constexpr quint8 ListImageMonthsRequest = 9;
constexpr quint8 ListImagesByMonthRequest = 10;
constexpr quint8 FindHashRequest = 11;
constexpr quint8 RelinkImageRequest = 12;
constexpr quint8 UpdateHashRequest = 13;
constexpr quint8 UpdateGpsRequest = 15;
constexpr quint8 ListUnhashedPathsRequest = 14;
constexpr quint8 ListScanFoldersRequest = 16;
constexpr quint8 AddScanFolderRequest = 17;
constexpr quint8 RemoveScanFolderRequest = 18;
constexpr quint8 MarkScanFolderCompletedRequest = 19;
constexpr quint8 ReplacePhotoLabelsRequest = 20;
constexpr quint8 UpdatePhotoLabelRequest = 21;
constexpr quint8 ListPhotoLabelsRequest = 22;
constexpr quint8 ReassignPhotoLabelRequest = 23;
constexpr quint32 MaximumResponseSize = 256u * 1024u * 1024u;

QByteArray encodeImageList(const QVector<ImageMetadata> &images)
{
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << true << QString() << static_cast<quint32>(images.size());
    for (const ImageMetadata &image : images) {
        stream << image.path << image.sizeBytes << image.format << image.shootingDateTime
               << image.creationDateTime << image.updateDateTime
               << image.hasGpsPosition << image.gpsLatitude << image.gpsLongitude << image.thumbnailPng
               << static_cast<quint32>(image.labels.size());
        for (const PhotoLabelDetails &label : image.labels) {
            stream << label.guid << label.color << label.shortText << label.description
                   << label.eventStart << label.eventEnd << label.hasGpsPosition
                   << label.gpsLatitude << label.gpsLongitude;
        }
    }
    return payload;
}

QByteArray encodeError(const QString &error)
{
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << false << error << quint32(0);
    return payload;
}

QByteArray encodePaths(const QStringList &paths)
{
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << true << QString() << static_cast<quint32>(paths.size());
    for (const QString &path : paths)
        stream << path;
    return payload;
}

QByteArray encodeStrings(const QStringList &strings)
{
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << true << QString() << static_cast<quint32>(strings.size());
    for (const QString &value : strings)
        stream << value;
    return payload;
}

QByteArray encodeAdded(bool inserted, const QString &error = QString())
{
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << error.isEmpty() << error << inserted;
    return payload;
}

QByteArray framePayload(const QByteArray &payload)
{
    QByteArray frame;
    QDataStream stream(&frame, QIODevice::WriteOnly);
    stream << static_cast<quint32>(payload.size());
    frame.append(payload);
    return frame;
}

bool readAvailable(QLocalSocket &socket, QByteArray *bytes, qsizetype required, int timeoutMs)
{
    while (bytes->size() < required) {
        if (socket.bytesAvailable() > 0)
            bytes->append(socket.readAll());
        if (bytes->size() >= required)
            break;
        if (!socket.waitForReadyRead(timeoutMs) && socket.bytesAvailable() == 0)
            return false;
    }
    return true;
}
} // namespace

class ImageCache::QSqlDatabaseHolder
{
public:
    QSqlDatabase database;
};

ImageCache &ImageCache::instance()
{
    static ImageCache cache;
    return cache;
}

ImageCache::ImageCache()
    : QObject(nullptr),
      m_connectionName(QStringLiteral("photo-snap-cache-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces))),
      m_databaseHolder(new QSqlDatabaseHolder)
{
    // Deliberately leave SQLite and the local service unopened here. A normal
    // image open must not initialize or populate the cache.
}

ImageCache::~ImageCache()
{
    if (m_server) {
        m_server->close();
        if (m_isServer)
            QLocalServer::removeServer(m_serverName);
        delete m_server;
        m_server = nullptr;
    }
    if (m_databaseHolder) {
        m_databaseHolder->database.close();
        m_databaseHolder->database = QSqlDatabase();
        delete m_databaseHolder;
        m_databaseHolder = nullptr;
    }
    QSqlDatabase::removeDatabase(m_connectionName);
    delete m_serverLock;
    m_serverLock = nullptr;
}

bool ImageCache::initialize()
{
    if (m_initialized)
        return true;

    const QString dataDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataDirectory.isEmpty() || !QDir().mkpath(dataDirectory)) {
        m_error = QStringLiteral("Could not create the application data directory.");
        return false;
    }
    m_databasePath = QDir(dataDirectory).filePath(QStringLiteral("image-cache.sqlite"));
    const QByteArray identity = QDir::cleanPath(dataDirectory).toUtf8();
    const QByteArray suffix = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex().left(24);
    m_serverName = QStringLiteral("PhotoSnap-ImageCache-%1").arg(QString::fromLatin1(suffix));

    if (tryConnectToService()) {
        m_initialized = true;
        m_isServer = false;
        m_error.clear();
        return true;
    }

    m_serverLock = new QLockFile(QDir(dataDirectory).filePath(QStringLiteral("image-cache-service.lock")));
    m_serverLock->setStaleLockTime(30000);
    if (!m_serverLock->tryLock(0)) {
        // Another process may be between acquiring the lock and listening.
        for (int attempt = 0; attempt < 30; ++attempt) {
            if (tryConnectToService(100)) {
                m_initialized = true;
                m_isServer = false;
                m_error.clear();
                return true;
            }
        }
        m_error = QStringLiteral("Another Photo Snap process is initializing the shared image cache.");
        return false;
    }

    // Check again after taking the lock to cover a simultaneous first launch.
    if (tryConnectToService()) {
        m_serverLock->unlock();
        delete m_serverLock;
        m_serverLock = nullptr;
        m_initialized = true;
        m_isServer = false;
        m_error.clear();
        return true;
    }

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_serverName)) {
        // The lock guarantees no other Photo Snap service can own this name.
        QLocalServer::removeServer(m_serverName);
        if (!m_server->listen(m_serverName)) {
            m_error = m_server->errorString();
            delete m_server;
            m_server = nullptr;
            m_serverLock->unlock();
            delete m_serverLock;
            m_serverLock = nullptr;
            return false;
        }
    }

    if (!openDatabase()) {
        m_server->close();
        QLocalServer::removeServer(m_serverName);
        delete m_server;
        m_server = nullptr;
        m_serverLock->unlock();
        delete m_serverLock;
        m_serverLock = nullptr;
        return false;
    }

    connect(m_server, &QLocalServer::newConnection, this, &ImageCache::acceptConnections);
    m_isServer = true;
    m_initialized = true;
    m_error.clear();
    return true;
}

bool ImageCache::openDatabase()
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        m_error = QStringLiteral("Qt's SQLite driver is unavailable.");
        return false;
    }

    m_databaseHolder->database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_databaseHolder->database.setDatabaseName(m_databasePath);
    m_databaseHolder->database.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!m_databaseHolder->database.open()) {
        m_error = m_databaseHolder->database.lastError().text();
        return false;
    }

    QSqlQuery query(m_databaseHolder->database);
    if (!query.exec(QStringLiteral("PRAGMA foreign_keys = ON"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS image_cache ("
            "path TEXT PRIMARY KEY, "
            "size_bytes INTEGER NOT NULL, "
            "format TEXT NOT NULL, "
            "shooting_datetime TEXT, "
            "creation_datetime TEXT, "
            "update_datetime TEXT, "
            "gps_latitude REAL, "
            "gps_longitude REAL, "
            "modified_ms INTEGER NOT NULL, "
            "thumbnail_png BLOB, "
            "thumbnail_version INTEGER NOT NULL DEFAULT 0, "
            "content_hash BLOB, "
            "is_hidden INTEGER NOT NULL DEFAULT 0, "
            "cached_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS scan_folders ("
            "path TEXT PRIMARY KEY, "
            "last_completed_scan TEXT)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS labels ("
            "guid TEXT PRIMARY KEY, "
            "color TEXT NOT NULL, "
            "short_text TEXT NOT NULL, "
            "description TEXT NOT NULL, "
            "event_start TEXT, "
            "event_end TEXT, "
            "gps_latitude REAL, "
            "gps_longitude REAL)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS image_labels ("
            "image_path TEXT NOT NULL, "
            "label_guid TEXT NOT NULL, "
            "PRIMARY KEY (image_path, label_guid), "
            "FOREIGN KEY (image_path) REFERENCES image_cache(path) ON DELETE CASCADE ON UPDATE CASCADE, "
            "FOREIGN KEY (label_guid) REFERENCES labels(guid) ON DELETE CASCADE)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }

    bool hasThumbnailColumn = false;
    bool hasThumbnailVersionColumn = false;
    bool hasHiddenColumn = false;
    bool hasCreationDateTimeColumn = false;
    bool hasUpdateDateTimeColumn = false;
    bool hasContentHashColumn = false;
    if (!query.exec(QStringLiteral("PRAGMA table_info(image_cache)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    QHash<QString, int> imageIndexByPath;
    while (query.next()) {
        if (query.value(1).toString() == QStringLiteral("thumbnail_png"))
            hasThumbnailColumn = true;
        else if (query.value(1).toString() == QStringLiteral("thumbnail_version"))
            hasThumbnailVersionColumn = true;
        else if (query.value(1).toString() == QStringLiteral("is_hidden"))
            hasHiddenColumn = true;
        else if (query.value(1).toString() == QStringLiteral("creation_datetime"))
            hasCreationDateTimeColumn = true;
        else if (query.value(1).toString() == QStringLiteral("update_datetime"))
            hasUpdateDateTimeColumn = true;
        else if (query.value(1).toString() == QStringLiteral("content_hash"))
            hasContentHashColumn = true;
    }
    if (!hasThumbnailColumn && !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN thumbnail_png BLOB"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasThumbnailVersionColumn &&
        !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN thumbnail_version INTEGER NOT NULL DEFAULT 0"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasHiddenColumn && !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN is_hidden INTEGER NOT NULL DEFAULT 0"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasCreationDateTimeColumn &&
        !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN creation_datetime TEXT"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasUpdateDateTimeColumn &&
        !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN update_datetime TEXT"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasContentHashColumn &&
        !query.exec(QStringLiteral("ALTER TABLE image_cache ADD COLUMN content_hash BLOB"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS image_cache_content_hash_idx ON image_cache(content_hash)"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }

    if (!hasUpdateDateTimeColumn &&
        !query.exec(QStringLiteral("UPDATE image_cache SET update_datetime = datetime(modified_ms / 1000, 'unixepoch') "
                                   "WHERE update_datetime IS NULL OR update_datetime = ''"))) {
        m_error = query.lastError().text();
        m_databaseHolder->database.close();
        return false;
    }
    if (!hasCreationDateTimeColumn) {
        QStringList paths;
        if (!query.exec(QStringLiteral("SELECT path FROM image_cache WHERE creation_datetime IS NULL OR creation_datetime = ''"))) {
            m_error = query.lastError().text();
            m_databaseHolder->database.close();
            return false;
        }
        while (query.next())
            paths.append(query.value(0).toString());
        query.finish();
        QSqlQuery updateQuery(m_databaseHolder->database);
        updateQuery.prepare(QStringLiteral("UPDATE image_cache SET creation_datetime = :created, update_datetime = "
                                           "COALESCE(NULLIF(:updated, ''), update_datetime) WHERE path = :path"));
        for (const QString &path : std::as_const(paths)) {
            const QFileInfo info(path);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            const QString created = info.birthTime().toString(Qt::ISODate);
#else
            const QString created = info.created().toString(Qt::ISODate);
#endif
            const QString updated = info.lastModified().toString(Qt::ISODate);
            updateQuery.bindValue(QStringLiteral(":created"), created.isEmpty() ? QVariant() : QVariant(created));
            updateQuery.bindValue(QStringLiteral(":updated"), updated.isEmpty() ? QVariant() : QVariant(updated));
            updateQuery.bindValue(QStringLiteral(":path"), path);
            if (!updateQuery.exec()) {
                m_error = updateQuery.lastError().text();
                m_databaseHolder->database.close();
                return false;
            }
        }
    }
    return true;
}

bool ImageCache::tryConnectToService(int timeoutMs)
{
    if (m_serverName.isEmpty())
        return false;
    QLocalSocket socket;
    socket.connectToServer(m_serverName);
    if (!socket.waitForConnected(timeoutMs))
        return false;
    socket.disconnectFromServer();
    return true;
}

bool ImageCache::startService()
{
    m_initialized = false;
    return initialize();
}

QVector<ImageMetadata> ImageCache::readImagesFromDatabase(int offset, int limit, const QString &year,
                                                          ImageDateMode dateMode, const QString &month)
{
    QVector<ImageMetadata> images;
    if (!m_databaseHolder || !m_databaseHolder->database.isOpen())
        return images;

    QSqlQuery query(m_databaseHolder->database);
    const QString dateColumn = dateMode == ImageDateMode::CreationDate
        ? QStringLiteral("creation_datetime") : QStringLiteral("shooting_datetime");
    QString sql = QStringLiteral(
            "SELECT path, size_bytes, format, shooting_datetime, creation_datetime, update_datetime, "
            "gps_latitude, gps_longitude, thumbnail_png "
            "FROM image_cache "
            "WHERE thumbnail_png IS NOT NULL AND thumbnail_version = 1 AND is_hidden = 0 ");
    if (year == QStringLiteral("Undated"))
        sql += QStringLiteral("AND (%1 IS NULL OR %1 = '') ").arg(dateColumn);
    else if (!year.isEmpty())
        sql += QStringLiteral("AND substr(%1, 1, 4) = :year ").arg(dateColumn);
    if (month == QStringLiteral("Undated"))
        sql += QStringLiteral("AND (%1 IS NULL OR %1 = '') ").arg(dateColumn);
    else if (!month.isEmpty() && year != QStringLiteral("Undated"))
        sql += QStringLiteral("AND substr(%1, 6, 2) = :month ").arg(dateColumn);
    sql += QStringLiteral(
            "ORDER BY CASE WHEN %1 IS NULL OR %1 = '' THEN 1 ELSE 0 END, "
            "%1 DESC, path COLLATE NOCASE ASC LIMIT :limit OFFSET :offset").arg(dateColumn);
    query.prepare(sql);
    query.bindValue(QStringLiteral(":limit"), qMax(1, limit));
    query.bindValue(QStringLiteral(":offset"), qMax(0, offset));
    if (!year.isEmpty() && year != QStringLiteral("Undated"))
        query.bindValue(QStringLiteral(":year"), year);
    if (!month.isEmpty() && month != QStringLiteral("Undated") && year != QStringLiteral("Undated"))
        query.bindValue(QStringLiteral(":month"), month);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return images;
    }

    QHash<QString, int> imageIndexByPath;
    while (query.next()) {
        ImageMetadata metadata;
        metadata.path = query.value(0).toString();
        metadata.sizeBytes = query.value(1).toLongLong();
        metadata.format = query.value(2).toString();
        metadata.shootingDateTime = query.value(3).toString();
        metadata.creationDateTime = query.value(4).toString();
        metadata.updateDateTime = query.value(5).toString();
        if (!query.value(6).isNull() && !query.value(7).isNull()) {
            metadata.hasGpsPosition = true;
            metadata.gpsLatitude = query.value(6).toDouble();
            metadata.gpsLongitude = query.value(7).toDouble();
        }
        metadata.thumbnailPng = query.value(8).toByteArray();
        imageIndexByPath.insert(metadata.path, images.size());
        images.append(std::move(metadata));
    }
    query.finish();

    constexpr int LabelQueryBatchSize = 400;
    for (int start = 0; start < images.size(); start += LabelQueryBatchSize) {
        const int end = qMin(start + LabelQueryBatchSize, images.size());
        QStringList placeholders;
        placeholders.reserve(end - start);
        for (int index = start; index < end; ++index)
            placeholders.append(QStringLiteral("?"));
        QSqlQuery labelsQuery(m_databaseHolder->database);
        labelsQuery.prepare(QStringLiteral(
            "SELECT il.image_path, l.guid, l.color, l.short_text, l.description, l.event_start, l.event_end, "
            "l.gps_latitude, l.gps_longitude "
            "FROM image_labels il JOIN labels l ON l.guid = il.label_guid "
            "WHERE il.image_path IN (%1) "
            "ORDER BY il.image_path, l.short_text COLLATE NOCASE, l.guid").arg(placeholders.join(QLatin1Char(','))));
        for (int index = start; index < end; ++index)
            labelsQuery.bindValue(index - start, images.at(index).path);
        if (!labelsQuery.exec()) {
            m_error = labelsQuery.lastError().text();
            return {};
        }
        while (labelsQuery.next()) {
            const int imageIndex = imageIndexByPath.value(labelsQuery.value(0).toString(), -1);
            if (imageIndex < 0)
                continue;
            PhotoLabelDetails label;
            label.guid = labelsQuery.value(1).toString();
            label.color = labelsQuery.value(2).toString();
            label.shortText = labelsQuery.value(3).toString();
            label.description = labelsQuery.value(4).toString();
            label.eventStart = labelsQuery.value(5).toString();
            label.eventEnd = labelsQuery.value(6).toString();
            if (!labelsQuery.value(7).isNull() && !labelsQuery.value(8).isNull()) {
                label.hasGpsPosition = true;
                label.gpsLatitude = labelsQuery.value(7).toDouble();
                label.gpsLongitude = labelsQuery.value(8).toDouble();
            }
            images[imageIndex].labels.append(std::move(label));
        }
    }
    m_error.clear();
    return images;
}

QStringList ImageCache::readImageYearsFromDatabase(ImageDateMode dateMode)
{
    QStringList years;
    if (!m_databaseHolder || !m_databaseHolder->database.isOpen())
        return years;
    QSqlQuery query(m_databaseHolder->database);
    const QString dateColumn = dateMode == ImageDateMode::CreationDate
        ? QStringLiteral("creation_datetime") : QStringLiteral("shooting_datetime");
    const QString sql = QStringLiteral(
            "SELECT photo_year FROM ("
            "SELECT DISTINCT CASE WHEN %1 IS NULL OR %1 = '' "
            "THEN 'Undated' ELSE substr(%1, 1, 4) END AS photo_year "
            "FROM image_cache WHERE thumbnail_png IS NOT NULL AND thumbnail_version = 1 AND is_hidden = 0) "
            "ORDER BY CASE WHEN photo_year = 'Undated' THEN 1 ELSE 0 END, photo_year DESC").arg(dateColumn);
    if (!query.exec(sql)) {
        m_error = query.lastError().text();
        return years;
    }
    while (query.next())
        years.append(query.value(0).toString());
    m_error.clear();
    return years;
}

QStringList ImageCache::readImageMonthsFromDatabase(const QString &year, ImageDateMode dateMode)
{
    QStringList months;
    if (!m_databaseHolder || !m_databaseHolder->database.isOpen())
        return months;
    QSqlQuery query(m_databaseHolder->database);
    const QString dateColumn = dateMode == ImageDateMode::CreationDate
        ? QStringLiteral("creation_datetime") : QStringLiteral("shooting_datetime");
    QString sql = QStringLiteral(
        "SELECT photo_month FROM ("
        "SELECT DISTINCT CASE WHEN %1 IS NULL OR %1 = '' "
        "THEN 'Undated' ELSE substr(%1, 6, 2) END AS photo_month "
        "FROM image_cache WHERE thumbnail_png IS NOT NULL AND thumbnail_version = 1 AND is_hidden = 0 ").arg(dateColumn);
    if (year == QStringLiteral("Undated"))
        sql += QStringLiteral("AND (%1 IS NULL OR %1 = '') ").arg(dateColumn);
    else
        sql += QStringLiteral("AND substr(%1, 1, 4) = :year ").arg(dateColumn);
    sql += QStringLiteral(
        ") ORDER BY CASE WHEN photo_month = 'Undated' THEN 1 ELSE 0 END, photo_month DESC");
    query.prepare(sql);
    if (year != QStringLiteral("Undated"))
        query.bindValue(QStringLiteral(":year"), year);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return months;
    }
    while (query.next())
        months.append(query.value(0).toString());
    m_error.clear();
    return months;
}

QStringList ImageCache::cachedImagePaths()
{
    if (!m_initialized && !initialize())
        return {};

    if (m_isServer) {
        QStringList paths;
        QSqlQuery query(m_databaseHolder->database);
        if (!query.exec(QStringLiteral("SELECT path FROM image_cache"))) {
            m_error = query.lastError().text();
            return paths;
        }
        while (query.next())
            paths.append(query.value(0).toString());
        return paths;
    }

    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    requestStream << ListPathsRequest;
    QByteArray payload;
    if (!sendRequestToService(request, &payload))
        return {};

    QDataStream response(payload);
    bool success = false;
    QString error;
    quint32 pathCount = 0;
    response >> success >> error >> pathCount;
    if (!success || pathCount > 10000000) {
        m_error = success ? QStringLiteral("The cache service returned an invalid path count.") : error;
        return {};
    }
    QStringList paths;
    paths.reserve(static_cast<qsizetype>(pathCount));
    for (quint32 index = 0; index < pathCount; ++index) {
        QString path;
        response >> path;
        if (response.status() != QDataStream::Ok) {
            m_error = QStringLiteral("The cache service returned invalid path data.");
            return {};
        }
        paths.append(std::move(path));
    }
    m_error.clear();
    return paths;
}

QStringList ImageCache::cachedImagePathsWithoutHash()
{
    if (!m_initialized && !initialize())
        return {};
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << ListUnhashedPathsRequest;
        QByteArray payload;
        if (!sendRequestToService(request, &payload)) return {};
        QDataStream response(payload);
        bool success = false;
        QString error;
        quint32 count = 0;
        response >> success >> error >> count;
        if (!success || count > 10000000) {
            m_error = success ? QStringLiteral("The cache service returned an invalid path count.") : error;
            return {};
        }
        QStringList paths;
        for (quint32 i = 0; i < count; ++i) {
            QString path;
            response >> path;
            paths.append(std::move(path));
        }
        m_error.clear();
        return paths;
    }
    QStringList paths;
    QSqlQuery query(m_databaseHolder->database);
    if (!query.exec(QStringLiteral("SELECT path FROM image_cache WHERE content_hash IS NULL OR content_hash = X''"))) {
        m_error = query.lastError().text();
        return paths;
    }
    while (query.next()) paths.append(query.value(0).toString());
    m_error.clear();
    return paths;
}

bool ImageCache::addImageIfNew(const ImageMetadata &image)
{
    if (!m_initialized && !initialize())
        return false;
    if (image.path.isEmpty() || image.thumbnailPng.isEmpty()) {
        m_error = QStringLiteral("A cached image requires a path and a thumbnail.");
        return false;
    }

    if (!m_isServer) {
        QByteArray request;
        QDataStream requestStream(&request, QIODevice::WriteOnly);
        requestStream << AddImageRequest << image.path << image.sizeBytes << image.format << image.shootingDateTime
                     << image.creationDateTime << image.updateDateTime
                     << image.hasGpsPosition << image.gpsLatitude << image.gpsLongitude << image.thumbnailPng
                     << image.modifiedMs << image.contentHash;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool inserted = false;
        response >> success >> error >> inserted;
        if (!success) {
            m_error = error;
            return false;
        }
        m_error.clear();
        return inserted;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO image_cache (path, size_bytes, format, shooting_datetime, creation_datetime, update_datetime, gps_latitude, gps_longitude, modified_ms, thumbnail_png, thumbnail_version, content_hash, cached_at) "
        "VALUES (:path, :size, :format, :shooting_datetime, :creation_datetime, :update_datetime, :latitude, :longitude, :modified_ms, :thumbnail, 1, :hash, CURRENT_TIMESTAMP)"));
    query.bindValue(QStringLiteral(":path"), image.path);
    query.bindValue(QStringLiteral(":size"), image.sizeBytes);
    query.bindValue(QStringLiteral(":format"), image.format);
    query.bindValue(QStringLiteral(":shooting_datetime"), image.shootingDateTime.isEmpty() ? QVariant() : QVariant(image.shootingDateTime));
    query.bindValue(QStringLiteral(":creation_datetime"), image.creationDateTime.isEmpty() ? QVariant() : QVariant(image.creationDateTime));
    query.bindValue(QStringLiteral(":update_datetime"), image.updateDateTime.isEmpty() ? QVariant() : QVariant(image.updateDateTime));
    query.bindValue(QStringLiteral(":latitude"), image.hasGpsPosition ? QVariant(image.gpsLatitude) : QVariant());
    query.bindValue(QStringLiteral(":longitude"), image.hasGpsPosition ? QVariant(image.gpsLongitude) : QVariant());
    query.bindValue(QStringLiteral(":modified_ms"), image.modifiedMs);
    query.bindValue(QStringLiteral(":thumbnail"), image.thumbnailPng);
    query.bindValue(QStringLiteral(":hash"), image.contentHash.isEmpty() ? QVariant() : QVariant(image.contentHash));
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return query.numRowsAffected() > 0;
}

QString ImageCache::cachedImagePathByHash(const QByteArray &hash)
{
    if (hash.isEmpty() || (!m_initialized && !initialize()))
        return {};
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << FindHashRequest << hash;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return {};
        QDataStream response(payload);
        bool success = false;
        QString error;
        QString path;
        response >> success >> error >> path;
        m_error = success ? QString() : error;
        return success ? path : QString();
    }
    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("SELECT path FROM image_cache WHERE content_hash = :hash LIMIT 1"));
    query.bindValue(QStringLiteral(":hash"), hash);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return {};
    }
    m_error.clear();
    return query.next() ? query.value(0).toString() : QString();
}

bool ImageCache::updateImageHash(const QString &path, const QByteArray &hash)
{
    if (path.isEmpty() || hash.isEmpty() || (!m_initialized && !initialize()))
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << UpdateHashRequest << path << hash;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = success ? QString() : error;
        return success;
    }
    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET content_hash=:hash WHERE path=:path"));
    query.bindValue(QStringLiteral(":hash"), hash);
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::updateImageGpsPosition(const QString &path, bool hasGpsPosition, double latitude, double longitude)
{
    if (!m_initialized && !initialize())
        return false;
    if (path.isEmpty() || (hasGpsPosition &&
        (!std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude) > 90.0 ||
         std::abs(longitude) > 180.0))) {
        m_error = QStringLiteral("The image path or GPS position is invalid.");
        return false;
    }
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << UpdateGpsRequest << path << hasGpsPosition << latitude << longitude;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = success ? QString() : error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET gps_latitude=:latitude, gps_longitude=:longitude WHERE path=:path"));
    query.bindValue(QStringLiteral(":latitude"), hasGpsPosition ? QVariant(latitude) : QVariant());
    query.bindValue(QStringLiteral(":longitude"), hasGpsPosition ? QVariant(longitude) : QVariant());
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::relinkImage(const QString &oldPath, const ImageMetadata &image)
{
    if (oldPath.isEmpty() || image.path.isEmpty() || image.thumbnailPng.isEmpty() || (!m_initialized && !initialize()))
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << RelinkImageRequest << oldPath << image.path << image.sizeBytes << image.format
               << image.shootingDateTime << image.creationDateTime << image.updateDateTime
               << image.hasGpsPosition << image.gpsLatitude << image.gpsLongitude << image.modifiedMs
               << image.thumbnailPng << image.contentHash;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = success ? QString() : error;
        return success && changed;
    }
    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET path=:new_path, size_bytes=:size, format=:format, "
        "shooting_datetime=:shooting, creation_datetime=:creation, update_datetime=:updated, "
        "gps_latitude=:latitude, gps_longitude=:longitude, modified_ms=:modified, thumbnail_png=:thumbnail, "
        "thumbnail_version=1, content_hash=:hash, cached_at=CURRENT_TIMESTAMP WHERE path=:old_path"));
    query.bindValue(QStringLiteral(":new_path"), image.path);
    query.bindValue(QStringLiteral(":size"), image.sizeBytes);
    query.bindValue(QStringLiteral(":format"), image.format);
    query.bindValue(QStringLiteral(":shooting"), image.shootingDateTime.isEmpty() ? QVariant() : QVariant(image.shootingDateTime));
    query.bindValue(QStringLiteral(":creation"), image.creationDateTime.isEmpty() ? QVariant() : QVariant(image.creationDateTime));
    query.bindValue(QStringLiteral(":updated"), image.updateDateTime.isEmpty() ? QVariant() : QVariant(image.updateDateTime));
    query.bindValue(QStringLiteral(":latitude"), image.hasGpsPosition ? QVariant(image.gpsLatitude) : QVariant());
    query.bindValue(QStringLiteral(":longitude"), image.hasGpsPosition ? QVariant(image.gpsLongitude) : QVariant());
    query.bindValue(QStringLiteral(":modified"), image.modifiedMs);
    query.bindValue(QStringLiteral(":thumbnail"), image.thumbnailPng);
    query.bindValue(QStringLiteral(":hash"), image.contentHash);
    query.bindValue(QStringLiteral(":old_path"), oldPath);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return query.numRowsAffected() > 0;
}

bool ImageCache::hideImage(const QString &path)
{
    if (!m_initialized && !initialize())
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream requestStream(&request, QIODevice::WriteOnly);
        requestStream << HideImageRequest << path;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET is_hidden = 1 WHERE path = :path"));
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::deleteImageEntry(const QString &path)
{
    if (!m_initialized && !initialize())
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream requestStream(&request, QIODevice::WriteOnly);
        requestStream << DeleteImageRequest << path;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool removed = false;
        response >> success >> error >> removed;
        m_error = error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("DELETE FROM image_cache WHERE path = :path"));
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::unhideImage(const QString &path)
{
    if (!m_initialized && !initialize())
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream requestStream(&request, QIODevice::WriteOnly);
        requestStream << UnhideImageRequest << path;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET is_hidden = 0 WHERE path = :path"));
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::scanFolders(QVector<ScanFolder> *folders)
{
    if (!folders || (!m_initialized && !initialize()))
        return false;

    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << ListScanFoldersRequest;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        quint32 count = 0;
        response >> success >> error >> count;
        if (!success) {
            m_error = error;
            return false;
        }
        if (count > 1000000) {
            m_error = QStringLiteral("The cache service returned an invalid scan-folder count.");
            return false;
        }
        QVector<ScanFolder> result;
        result.reserve(static_cast<qsizetype>(count));
        for (quint32 index = 0; index < count; ++index) {
            ScanFolder folder;
            response >> folder.path >> folder.lastCompletedScan;
            if (response.status() != QDataStream::Ok) {
                m_error = QStringLiteral("The cache service returned invalid scan-folder data.");
                return false;
            }
            result.append(std::move(folder));
        }
        *folders = std::move(result);
        m_error.clear();
        return true;
    }

    QVector<ScanFolder> result;
    QSqlQuery query(m_databaseHolder->database);
    if (!query.exec(QStringLiteral("SELECT path, last_completed_scan FROM scan_folders ORDER BY path"))) {
        m_error = query.lastError().text();
        return false;
    }
    while (query.next())
        result.append({query.value(0).toString(), query.value(1).toString()});
    *folders = std::move(result);
    m_error.clear();
    return true;
}

bool ImageCache::addScanFolder(const QString &path)
{
    if (path.isEmpty() || (!m_initialized && !initialize())) {
        if (path.isEmpty())
            m_error = QStringLiteral("A scan folder requires a path.");
        return false;
    }
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << AddScanFolderRequest << path;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool inserted = false;
        response >> success >> error >> inserted;
        Q_UNUSED(inserted);
        m_error = success ? QString() : error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("INSERT OR IGNORE INTO scan_folders (path) VALUES (:path)"));
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::removeScanFolder(const QString &path)
{
    if (path.isEmpty() || (!m_initialized && !initialize())) {
        if (path.isEmpty())
            m_error = QStringLiteral("A scan folder requires a path.");
        return false;
    }
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << RemoveScanFolderRequest << path;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool removed = false;
        response >> success >> error >> removed;
        m_error = success ? QString() : error;
        return success && removed;
    }

    const QString root = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!m_databaseHolder->database.transaction()) {
        m_error = m_databaseHolder->database.lastError().text();
        return false;
    }

    QStringList catalogPaths;
    QSqlQuery selectQuery(m_databaseHolder->database);
    if (!selectQuery.exec(QStringLiteral("SELECT path FROM image_cache"))) {
        m_error = selectQuery.lastError().text();
        m_databaseHolder->database.rollback();
        return false;
    }
    const QDir rootDirectory(root);
    while (selectQuery.next()) {
        const QString candidate = QDir::cleanPath(QFileInfo(selectQuery.value(0).toString()).absoluteFilePath());
        const QString relativePath = QDir::fromNativeSeparators(rootDirectory.relativeFilePath(candidate));
        const QString parentPrefix = QStringLiteral("../");
        const bool samePath = QString::compare(candidate, root,
#ifdef Q_OS_WIN
                                                Qt::CaseInsensitive
#else
                                                Qt::CaseSensitive
#endif
                                                ) == 0;
        const bool insideFolder = !samePath && !relativePath.startsWith(parentPrefix)
            && relativePath != QStringLiteral("..") && !QDir::isAbsolutePath(relativePath);
        if (samePath || insideFolder)
            catalogPaths.append(selectQuery.value(0).toString());
    }
    selectQuery.finish();

    QSqlQuery deleteImageQuery(m_databaseHolder->database);
    deleteImageQuery.prepare(QStringLiteral("DELETE FROM image_cache WHERE path = :path"));
    for (const QString &catalogPath : std::as_const(catalogPaths)) {
        deleteImageQuery.bindValue(QStringLiteral(":path"), catalogPath);
        if (!deleteImageQuery.exec()) {
            m_error = deleteImageQuery.lastError().text();
            m_databaseHolder->database.rollback();
            return false;
        }
    }
    QSqlQuery deleteFolderQuery(m_databaseHolder->database);
    deleteFolderQuery.prepare(QStringLiteral("DELETE FROM scan_folders WHERE path = :path"));
    deleteFolderQuery.bindValue(QStringLiteral(":path"), path);
    if (!deleteFolderQuery.exec()) {
        m_error = deleteFolderQuery.lastError().text();
        m_databaseHolder->database.rollback();
        return false;
    }
    if (!m_databaseHolder->database.commit()) {
        m_error = m_databaseHolder->database.lastError().text();
        m_databaseHolder->database.rollback();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::markScanFolderCompleted(const QString &path, const QString &completedAt)
{
    if (path.isEmpty() || completedAt.isEmpty() || (!m_initialized && !initialize())) {
        if (path.isEmpty() || completedAt.isEmpty())
            m_error = QStringLiteral("A completed scan requires a path and datetime.");
        return false;
    }
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << MarkScanFolderCompletedRequest << path << completedAt;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool updated = false;
        response >> success >> error >> updated;
        m_error = success ? QString() : error;
        return success && updated;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE scan_folders SET last_completed_scan = :completed_at WHERE path = :path"));
    query.bindValue(QStringLiteral(":completed_at"), completedAt);
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        m_error = QStringLiteral("The scan folder is no longer registered.");
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::updateImageShootingDateTime(const QString &path, const QString &dateTime,
                                            const QString &updateDateTime)
{
    if (!m_initialized && !initialize())
        return false;
    if (path.isEmpty() || (dateTime.isEmpty() && updateDateTime.isEmpty())) {
        m_error = QStringLiteral("A photo path and at least one metadata update are required.");
        return false;
    }
    if (!m_isServer) {
        QByteArray request;
        QDataStream requestStream(&request, QIODevice::WriteOnly);
        requestStream << UpdateImageDateRequest << path << dateTime << updateDateTime;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = error;
        return success;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral("UPDATE image_cache SET shooting_datetime = COALESCE(NULLIF(:date, ''), shooting_datetime), "
                                 "update_datetime = COALESCE(NULLIF(:updated, ''), update_datetime) "
                                 "WHERE path = :path"));
    query.bindValue(QStringLiteral(":date"), dateTime);
    query.bindValue(QStringLiteral(":updated"), updateDateTime);
    query.bindValue(QStringLiteral(":path"), path);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::replacePhotoLabels(const QVector<PhotoLabel> &labels)
{
    if (!m_initialized && !initialize())
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << ReplacePhotoLabelsRequest << static_cast<quint32>(labels.size());
        for (const PhotoLabel &label : labels) {
            stream << label.guid << label.color << label.shortText << label.description
                   << label.eventStart << label.eventEnd << label.hasGpsPosition
                   << label.gpsLatitude << label.gpsLongitude
                   << static_cast<quint32>(label.imagePaths.size());
            for (const QString &path : label.imagePaths)
                stream << path;
        }
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = success ? QString() : error;
        return success;
    }
    return writePhotoLabelsToDatabase(labels);
}

bool ImageCache::updatePhotoLabel(const PhotoLabelDetails &label)
{
    if (!m_initialized && !initialize())
        return false;
    if (!m_isServer) {
        QByteArray request;
        QDataStream stream(&request, QIODevice::WriteOnly);
        stream << UpdatePhotoLabelRequest << label.guid << label.color << label.shortText << label.description
               << label.eventStart << label.eventEnd << label.hasGpsPosition
               << label.gpsLatitude << label.gpsLongitude;
        QByteArray payload;
        if (!sendRequestToService(request, &payload))
            return false;
        QDataStream response(payload);
        bool success = false;
        QString error;
        bool changed = false;
        response >> success >> error >> changed;
        m_error = success ? QString() : error;
        return success;
    }
    return updatePhotoLabelInDatabase(label);
}

QVector<PhotoLabelDetails> ImageCache::photoLabels()
{
    if (!m_initialized && !initialize())
        return {};
    if (m_isServer)
        return readPhotoLabelsFromDatabase();

    QVector<PhotoLabelDetails> labels = requestPhotoLabelsFromService();
    if (m_error.isEmpty())
        return labels;
    if (!startService())
        return {};
    if (m_isServer)
        return readPhotoLabelsFromDatabase();
    return requestPhotoLabelsFromService();
}

QVector<PhotoLabelDetails> ImageCache::readPhotoLabelsFromDatabase()
{
    QVector<PhotoLabelDetails> labels;
    QSqlQuery query(m_databaseHolder->database);
    if (!query.exec(QStringLiteral(
            "SELECT guid, color, short_text, description, event_start, event_end, gps_latitude, gps_longitude "
            "FROM labels ORDER BY short_text COLLATE NOCASE, guid"))) {
        m_error = query.lastError().text();
        return {};
    }
    while (query.next()) {
        PhotoLabelDetails label;
        label.guid = query.value(0).toString();
        label.color = query.value(1).toString();
        label.shortText = query.value(2).toString();
        label.description = query.value(3).toString();
        label.eventStart = query.value(4).toString();
        label.eventEnd = query.value(5).toString();
        if (!query.value(6).isNull() && !query.value(7).isNull()) {
            label.hasGpsPosition = true;
            label.gpsLatitude = query.value(6).toDouble();
            label.gpsLongitude = query.value(7).toDouble();
        }
        labels.append(std::move(label));
    }
    m_error.clear();
    return labels;
}

QVector<PhotoLabelDetails> ImageCache::requestPhotoLabelsFromService()
{
    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    requestStream << ListPhotoLabelsRequest;
    QByteArray payload;
    if (!sendRequestToService(request, &payload))
        return {};

    QDataStream response(payload);
    bool success = false;
    QString error;
    quint32 labelCount = 0;
    response >> success >> error >> labelCount;
    if (!success) {
        m_error = error;
        return {};
    }
    if (labelCount > 1000000) {
        m_error = QStringLiteral("The shared image cache returned an invalid photo-label count.");
        return {};
    }

    QVector<PhotoLabelDetails> labels;
    labels.reserve(static_cast<qsizetype>(labelCount));
    for (quint32 index = 0; index < labelCount; ++index) {
        PhotoLabelDetails label;
        response >> label.guid >> label.color >> label.shortText >> label.description
                 >> label.eventStart >> label.eventEnd >> label.hasGpsPosition
                 >> label.gpsLatitude >> label.gpsLongitude;
        if (response.status() != QDataStream::Ok) {
            m_error = QStringLiteral("The shared image cache returned invalid photo-label data.");
            return {};
        }
        labels.append(std::move(label));
    }
    if (response.status() != QDataStream::Ok) {
        m_error = QStringLiteral("The shared image cache returned incomplete photo-label data.");
        return {};
    }
    m_error.clear();
    return labels;
}

bool ImageCache::reassignPhotoLabel(const QString &imagePath, const QString &oldGuid,
                                    const PhotoLabelDetails &newLabel)
{
    if (!m_initialized && !initialize())
        return false;
    if (imagePath.isEmpty() || oldGuid.isEmpty() || newLabel.guid.isEmpty()) {
        m_error = QStringLiteral("A photo path and both label identifiers are required.");
        return false;
    }
    if (oldGuid == newLabel.guid)
        return updatePhotoLabel(newLabel);
    if (m_isServer)
        return reassignPhotoLabelInDatabase(imagePath, oldGuid, newLabel);

    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    requestStream << ReassignPhotoLabelRequest << imagePath << oldGuid
                  << newLabel.guid << newLabel.color << newLabel.shortText << newLabel.description
                  << newLabel.eventStart << newLabel.eventEnd << newLabel.hasGpsPosition
                  << newLabel.gpsLatitude << newLabel.gpsLongitude;
    QByteArray payload;
    if (!sendRequestToService(request, &payload)) {
        if (!startService())
            return false;
        if (m_isServer)
            return reassignPhotoLabelInDatabase(imagePath, oldGuid, newLabel);
        if (!sendRequestToService(request, &payload))
            return false;
    }

    QDataStream response(payload);
    bool success = false;
    QString error;
    bool changed = false;
    response >> success >> error >> changed;
    if (response.status() != QDataStream::Ok) {
        m_error = QStringLiteral("The shared image cache returned an invalid label assignment response.");
        return false;
    }
    m_error = error;
    return success;
}

bool ImageCache::reassignPhotoLabelInDatabase(const QString &imagePath, const QString &oldGuid,
                                              const PhotoLabelDetails &newLabel)
{
    QSqlDatabase database = m_databaseHolder->database;
    if (!database.transaction()) {
        m_error = database.lastError().text();
        return false;
    }
    const auto failTransaction = [&](const QString &error) {
        database.rollback();
        m_error = error;
        return false;
    };

    if (!updatePhotoLabelInDatabase(newLabel))
        return failTransaction(m_error);

    QSqlQuery removeAssignment(database);
    removeAssignment.prepare(QStringLiteral(
        "DELETE FROM image_labels WHERE image_path=:path AND label_guid=:guid"));
    removeAssignment.bindValue(QStringLiteral(":path"), imagePath);
    removeAssignment.bindValue(QStringLiteral(":guid"), oldGuid);
    if (!removeAssignment.exec())
        return failTransaction(removeAssignment.lastError().text());
    if (removeAssignment.numRowsAffected() == 0)
        return failTransaction(QStringLiteral("The current photo-label assignment no longer exists."));

    QSqlQuery addAssignment(database);
    addAssignment.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO image_labels (image_path, label_guid) VALUES (:path, :guid)"));
    addAssignment.bindValue(QStringLiteral(":path"), imagePath);
    addAssignment.bindValue(QStringLiteral(":guid"), newLabel.guid);
    if (!addAssignment.exec())
        return failTransaction(addAssignment.lastError().text());
    if (!database.commit()) {
        m_error = database.lastError().text();
        database.rollback();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::writePhotoLabelsToDatabase(const QVector<PhotoLabel> &labels)
{
    QSet<QString> guids;
    for (const PhotoLabel &label : labels) {
        if (label.guid.isEmpty() || label.color.isEmpty() ||
            (label.hasGpsPosition &&
             (!std::isfinite(label.gpsLatitude) || !std::isfinite(label.gpsLongitude) ||
              std::abs(label.gpsLatitude) > 90.0 || std::abs(label.gpsLongitude) > 180.0)) ||
            guids.contains(label.guid)) {
            m_error = QStringLiteral("A photo label contains invalid or duplicate data.");
            return false;
        }
        guids.insert(label.guid);
        for (const QString &path : label.imagePaths) {
            if (path.isEmpty()) {
                m_error = QStringLiteral("A photo label contains an empty image path.");
                return false;
            }
        }
    }

    QSqlDatabase database = m_databaseHolder->database;
    if (!database.transaction()) {
        m_error = database.lastError().text();
        return false;
    }
    QSqlQuery query(database);
    const auto failTransaction = [&](const QString &error) {
        database.rollback();
        m_error = error;
        return false;
    };
    if (!query.exec(QStringLiteral("DELETE FROM image_labels")))
        return failTransaction(query.lastError().text());
    if (!query.exec(QStringLiteral("DELETE FROM labels")))
        return failTransaction(query.lastError().text());

    QSqlQuery insertLabel(database);
    insertLabel.prepare(QStringLiteral(
        "INSERT INTO labels (guid, color, short_text, description, event_start, event_end, gps_latitude, gps_longitude) "
        "VALUES (:guid, :color, COALESCE(:short_text, ''), COALESCE(:description, ''), :event_start, :event_end, :latitude, :longitude)"));
    QSqlQuery insertLink(database);
    insertLink.prepare(QStringLiteral(
        "INSERT INTO image_labels (image_path, label_guid) VALUES (:image_path, :label_guid)"));
    for (const PhotoLabel &label : labels) {
        insertLabel.bindValue(QStringLiteral(":guid"), label.guid);
        insertLabel.bindValue(QStringLiteral(":color"), label.color);
        insertLabel.bindValue(QStringLiteral(":short_text"), label.shortText);
        insertLabel.bindValue(QStringLiteral(":description"), label.description);
        insertLabel.bindValue(QStringLiteral(":event_start"), label.eventStart.isEmpty() ? QVariant() : QVariant(label.eventStart));
        insertLabel.bindValue(QStringLiteral(":event_end"), label.eventEnd.isEmpty() ? QVariant() : QVariant(label.eventEnd));
        insertLabel.bindValue(QStringLiteral(":latitude"), label.hasGpsPosition ? QVariant(label.gpsLatitude) : QVariant());
        insertLabel.bindValue(QStringLiteral(":longitude"), label.hasGpsPosition ? QVariant(label.gpsLongitude) : QVariant());
        if (!insertLabel.exec())
            return failTransaction(insertLabel.lastError().text());
        for (const QString &path : label.imagePaths) {
            insertLink.bindValue(QStringLiteral(":image_path"), path);
            insertLink.bindValue(QStringLiteral(":label_guid"), label.guid);
            if (!insertLink.exec())
                return failTransaction(insertLink.lastError().text());
        }
    }
    if (!database.commit()) {
        m_error = database.lastError().text();
        database.rollback();
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::updatePhotoLabelInDatabase(const PhotoLabelDetails &label)
{
    if (label.guid.isEmpty() || label.color.isEmpty() ||
        (label.hasGpsPosition &&
         (!std::isfinite(label.gpsLatitude) || !std::isfinite(label.gpsLongitude) ||
          std::abs(label.gpsLatitude) > 90.0 || std::abs(label.gpsLongitude) > 180.0))) {
        m_error = QStringLiteral("The photo label contains invalid data.");
        return false;
    }

    QSqlQuery query(m_databaseHolder->database);
    query.prepare(QStringLiteral(
        "UPDATE labels SET color=:color, short_text=COALESCE(:short_text, ''), "
        "description=COALESCE(:description, ''), event_start=NULLIF(:event_start, ''), "
        "event_end=NULLIF(:event_end, ''), gps_latitude=:latitude, gps_longitude=:longitude "
        "WHERE guid=:guid"));
    query.bindValue(QStringLiteral(":color"), label.color);
    query.bindValue(QStringLiteral(":short_text"), label.shortText);
    query.bindValue(QStringLiteral(":description"), label.description);
    query.bindValue(QStringLiteral(":event_start"), label.eventStart);
    query.bindValue(QStringLiteral(":event_end"), label.eventEnd);
    query.bindValue(QStringLiteral(":latitude"), label.hasGpsPosition ? QVariant(label.gpsLatitude) : QVariant());
    query.bindValue(QStringLiteral(":longitude"), label.hasGpsPosition ? QVariant(label.gpsLongitude) : QVariant());
    query.bindValue(QStringLiteral(":guid"), label.guid);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        m_error = QStringLiteral("The photo label no longer exists.");
        return false;
    }
    m_error.clear();
    return true;
}

bool ImageCache::sendRequestToService(const QByteArray &request, QByteArray *payload)
{
    QLocalSocket socket;
    socket.connectToServer(m_serverName);
    if (!socket.waitForConnected(1500)) {
        m_error = socket.errorString();
        return false;
    }
    const QByteArray framedRequest = framePayload(request);
    if (socket.write(framedRequest) != framedRequest.size() || !socket.waitForBytesWritten(1500)) {
        m_error = socket.errorString();
        return false;
    }

    QByteArray frame;
    if (!readAvailable(socket, &frame, sizeof(quint32), 5000)) {
        m_error = QStringLiteral("The shared image cache did not return a response.");
        return false;
    }
    QDataStream header(frame);
    quint32 payloadSize = 0;
    header >> payloadSize;
    if (payloadSize > MaximumResponseSize) {
        m_error = QStringLiteral("The shared image cache response is too large.");
        return false;
    }
    if (!readAvailable(socket, &frame, static_cast<qsizetype>(sizeof(quint32)) + payloadSize, 30000)) {
        m_error = QStringLiteral("The shared image cache response was incomplete.");
        return false;
    }

    *payload = frame.mid(sizeof(quint32), payloadSize);
    return true;
}

bool ImageCache::requestImagesFromService(int offset, int limit, const QString &year, ImageDateMode dateMode,
                                          const QString &month, QVector<ImageMetadata> *images)
{
    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    const quint8 operation = month.isEmpty() ? ListImagesRequest : ListImagesByMonthRequest;
    requestStream << operation << qMax(0, offset) << qMax(1, limit) << year
                  << static_cast<quint8>(dateMode);
    if (!month.isEmpty())
        requestStream << month;
    QByteArray payload;
    if (!sendRequestToService(request, &payload))
        return false;

    QDataStream response(payload);
    bool success = false;
    QString error;
    quint32 imageCount = 0;
    response >> success >> error >> imageCount;
    if (!success) {
        m_error = error;
        return false;
    }
    if (imageCount > 1000000) {
        m_error = QStringLiteral("The shared image cache returned an invalid image count.");
        return false;
    }

    images->clear();
    images->reserve(static_cast<qsizetype>(imageCount));
    for (quint32 index = 0; index < imageCount; ++index) {
        ImageMetadata metadata;
        response >> metadata.path >> metadata.sizeBytes >> metadata.format >> metadata.shootingDateTime
                 >> metadata.creationDateTime >> metadata.updateDateTime
                          >> metadata.hasGpsPosition >> metadata.gpsLatitude >> metadata.gpsLongitude >> metadata.thumbnailPng;
                 quint32 labelCount = 0;
                 response >> labelCount;
                 if (response.status() != QDataStream::Ok || labelCount > 10000) {
                     images->clear();
                     m_error = QStringLiteral("The shared image cache returned an invalid image-label count.");
                     return false;
                 }
                 metadata.labels.reserve(static_cast<qsizetype>(labelCount));
                 for (quint32 labelIndex = 0; labelIndex < labelCount; ++labelIndex) {
                     PhotoLabelDetails label;
                     response >> label.guid >> label.color >> label.shortText >> label.description
                              >> label.eventStart >> label.eventEnd >> label.hasGpsPosition
                              >> label.gpsLatitude >> label.gpsLongitude;
                     if (response.status() != QDataStream::Ok) {
                         images->clear();
                         m_error = QStringLiteral("The shared image cache returned invalid image-label data.");
                         return false;
                     }
                     metadata.labels.append(std::move(label));
                 }
        if (response.status() != QDataStream::Ok) {
            images->clear();
            m_error = QStringLiteral("The shared image cache returned invalid image data.");
            return false;
        }
        images->append(std::move(metadata));
    }

    m_error.clear();
    return true;
}

bool ImageCache::requestImageYearsFromService(ImageDateMode dateMode, QStringList *years)
{
    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    requestStream << ListImageYearsRequest << static_cast<quint8>(dateMode);
    QByteArray payload;
    if (!sendRequestToService(request, &payload))
        return false;
    QDataStream response(payload);
    bool success = false;
    QString error;
    quint32 count = 0;
    response >> success >> error >> count;
    if (!success) {
        m_error = error;
        return false;
    }
    if (count > 1000) {
        m_error = QStringLiteral("The shared image cache returned an invalid year list.");
        return false;
    }
    QStringList result;
    result.reserve(static_cast<qsizetype>(count));
    for (quint32 index = 0; index < count; ++index) {
        QString year;
        response >> year;
        if (response.status() != QDataStream::Ok) {
            m_error = QStringLiteral("The shared image cache returned invalid year data.");
            return false;
        }
        result.append(std::move(year));
    }
    *years = result;
    m_error.clear();
    return true;
}

bool ImageCache::requestImageMonthsFromService(const QString &year, ImageDateMode dateMode, QStringList *months)
{
    QByteArray request;
    QDataStream requestStream(&request, QIODevice::WriteOnly);
    requestStream << ListImageMonthsRequest << year << static_cast<quint8>(dateMode);
    QByteArray payload;
    if (!sendRequestToService(request, &payload))
        return false;
    QDataStream response(payload);
    bool success = false;
    QString error;
    quint32 count = 0;
    response >> success >> error >> count;
    if (!success) {
        m_error = error;
        return false;
    }
    if (count > 13) {
        m_error = QStringLiteral("The shared image cache returned an invalid month list.");
        return false;
    }
    QStringList result;
    result.reserve(static_cast<qsizetype>(count));
    for (quint32 index = 0; index < count; ++index) {
        QString month;
        response >> month;
        if (response.status() != QDataStream::Ok) {
            m_error = QStringLiteral("The shared image cache returned invalid month data.");
            return false;
        }
        result.append(std::move(month));
    }
    *months = result;
    m_error.clear();
    return true;
}

void ImageCache::acceptConnections()
{
    while (m_server && m_server->hasPendingConnections()) {
        QLocalSocket *socket = m_server->nextPendingConnection();
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
            QByteArray frame = socket->property("imageCacheRequestFrame").toByteArray();
            frame.append(socket->readAll());
            if (frame.size() < static_cast<qsizetype>(sizeof(quint32))) {
                socket->setProperty("imageCacheRequestFrame", frame);
                return;
            }
            QDataStream header(frame);
            quint32 requestSize = 0;
            header >> requestSize;
            if (requestSize > MaximumResponseSize) {
                socket->disconnectFromServer();
                return;
            }
            const qsizetype totalSize = static_cast<qsizetype>(sizeof(quint32)) + requestSize;
            if (frame.size() < totalSize) {
                socket->setProperty("imageCacheRequestFrame", frame);
                return;
            }
            socket->setProperty("imageCacheRequestHandled", true);
            handleClient(socket, frame.mid(sizeof(quint32), requestSize));
        });
        connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);
    }
}

void ImageCache::handleClient(QLocalSocket *socket, const QByteArray &request)
{
    QDataStream requestStream(request);
    quint8 operation = 0;
    requestStream >> operation;
    QByteArray payload;
    if (operation == ListImagesRequest || operation == ListImagesByMonthRequest) {
        int offset = 0;
        int limit = 1000;
        QString year;
        QString month;
        quint8 mode = 0;
        requestStream >> offset >> limit >> year >> mode;
        if (operation == ListImagesByMonthRequest)
            requestStream >> month;
        if (requestStream.status() != QDataStream::Ok || offset < 0 || limit <= 0 || limit > 10000 || mode > 1)
            payload = encodeError(QStringLiteral("The cache requested an invalid image page."));
        else
            payload = encodeImageList(readImagesFromDatabase(offset, limit, year,
                                                              static_cast<ImageDateMode>(mode), month));
    } else if (operation == ListImageYearsRequest) {
        quint8 mode = 0;
        requestStream >> mode;
        if (requestStream.status() != QDataStream::Ok || mode > 1)
            payload = encodeError(QStringLiteral("The cache requested an invalid date mode."));
        else
            payload = encodeStrings(readImageYearsFromDatabase(static_cast<ImageDateMode>(mode)));
    } else if (operation == ListImageMonthsRequest) {
        QString year;
        quint8 mode = 0;
        requestStream >> year >> mode;
        if (requestStream.status() != QDataStream::Ok || year.isEmpty() || mode > 1)
            payload = encodeError(QStringLiteral("The cache requested an invalid month list."));
        else
            payload = encodeStrings(readImageMonthsFromDatabase(year, static_cast<ImageDateMode>(mode)));
    } else if (operation == ListPathsRequest) {
        QStringList paths;
        QSqlQuery query(m_databaseHolder->database);
        if (!query.exec(QStringLiteral("SELECT path FROM image_cache")))
            payload = encodeError(query.lastError().text());
        else {
            while (query.next())
                paths.append(query.value(0).toString());
            payload = encodePaths(paths);
        }
    } else if (operation == ListUnhashedPathsRequest) {
        QStringList paths;
        QSqlQuery query(m_databaseHolder->database);
        if (!query.exec(QStringLiteral("SELECT path FROM image_cache WHERE content_hash IS NULL OR content_hash = X''")))
            payload = encodeError(query.lastError().text());
        else {
            while (query.next()) paths.append(query.value(0).toString());
            payload = encodePaths(paths);
        }
    } else if (operation == ListScanFoldersRequest) {
        QSqlQuery query(m_databaseHolder->database);
        if (!query.exec(QStringLiteral("SELECT path, last_completed_scan FROM scan_folders ORDER BY path"))) {
            payload = encodeError(query.lastError().text());
        } else {
            QVector<ScanFolder> folders;
            while (query.next())
                folders.append({query.value(0).toString(), query.value(1).toString()});
            QByteArray result;
            QDataStream response(&result, QIODevice::WriteOnly);
            response << true << QString() << static_cast<quint32>(folders.size());
            for (const ScanFolder &folder : std::as_const(folders))
                response << folder.path << folder.lastCompletedScan;
            payload = result;
        }
    } else if (operation == AddScanFolderRequest) {
        QString path;
        requestStream >> path;
        bool success = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty()) {
            error = QStringLiteral("The cache action sent an invalid scan-folder path.");
        } else {
            success = addScanFolder(path);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == RemoveScanFolderRequest) {
        QString path;
        requestStream >> path;
        bool success = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty()) {
            error = QStringLiteral("The cache action sent an invalid scan-folder path.");
        } else {
            success = removeScanFolder(path);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == MarkScanFolderCompletedRequest) {
        QString path;
        QString completedAt;
        requestStream >> path >> completedAt;
        bool success = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty() || completedAt.isEmpty()) {
            error = QStringLiteral("The cache action sent an invalid scan completion.");
        } else {
            success = markScanFolderCompleted(path, completedAt);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == AddImageRequest) {
        ImageMetadata image;
        requestStream >> image.path >> image.sizeBytes >> image.format >> image.shootingDateTime
                      >> image.creationDateTime >> image.updateDateTime
                      >> image.hasGpsPosition >> image.gpsLatitude >> image.gpsLongitude >> image.thumbnailPng
                      >> image.modifiedMs >> image.contentHash;
        bool inserted = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || image.path.isEmpty() || image.thumbnailPng.isEmpty()) {
            error = QStringLiteral("The scanner sent invalid image metadata.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral(
                "INSERT OR IGNORE INTO image_cache (path, size_bytes, format, shooting_datetime, creation_datetime, update_datetime, gps_latitude, gps_longitude, modified_ms, thumbnail_png, thumbnail_version, content_hash, cached_at) "
                "VALUES (:path, :size, :format, :shooting_datetime, :creation_datetime, :update_datetime, :latitude, :longitude, :modified_ms, :thumbnail, 1, :hash, CURRENT_TIMESTAMP)"));
            query.bindValue(QStringLiteral(":path"), image.path);
            query.bindValue(QStringLiteral(":size"), image.sizeBytes);
            query.bindValue(QStringLiteral(":format"), image.format);
            query.bindValue(QStringLiteral(":shooting_datetime"), image.shootingDateTime.isEmpty() ? QVariant() : QVariant(image.shootingDateTime));
            query.bindValue(QStringLiteral(":creation_datetime"), image.creationDateTime.isEmpty() ? QVariant() : QVariant(image.creationDateTime));
            query.bindValue(QStringLiteral(":update_datetime"), image.updateDateTime.isEmpty() ? QVariant() : QVariant(image.updateDateTime));
            query.bindValue(QStringLiteral(":latitude"), image.hasGpsPosition ? QVariant(image.gpsLatitude) : QVariant());
            query.bindValue(QStringLiteral(":longitude"), image.hasGpsPosition ? QVariant(image.gpsLongitude) : QVariant());
            query.bindValue(QStringLiteral(":modified_ms"), image.modifiedMs);
            query.bindValue(QStringLiteral(":thumbnail"), image.thumbnailPng);
            query.bindValue(QStringLiteral(":hash"), image.contentHash.isEmpty() ? QVariant() : QVariant(image.contentHash));
            if (query.exec())
                inserted = query.numRowsAffected() > 0;
            else
                error = query.lastError().text();
        }

        payload = encodeAdded(inserted, error);
    } else if (operation == FindHashRequest) {
        QByteArray hash;
        requestStream >> hash;
        QString path;
        QString error;
        if (requestStream.status() != QDataStream::Ok || hash.isEmpty()) {
            error = QStringLiteral("The scanner sent an invalid image hash.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral("SELECT path FROM image_cache WHERE content_hash=:hash LIMIT 1"));
            query.bindValue(QStringLiteral(":hash"), hash);
            if (query.exec()) {
                if (query.next()) path = query.value(0).toString();
            } else error = query.lastError().text();
        }
        QByteArray result;
        QDataStream response(&result, QIODevice::WriteOnly);
        response << error.isEmpty() << error << path;
        payload = result;
    } else if (operation == RelinkImageRequest) {
        ImageMetadata image;
        QString oldPath;
        requestStream >> oldPath >> image.path >> image.sizeBytes >> image.format
                      >> image.shootingDateTime >> image.creationDateTime >> image.updateDateTime
                      >> image.hasGpsPosition >> image.gpsLatitude >> image.gpsLongitude >> image.modifiedMs
                      >> image.thumbnailPng >> image.contentHash;
        bool changed = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || oldPath.isEmpty() || image.path.isEmpty() || image.thumbnailPng.isEmpty()) {
            error = QStringLiteral("The scanner sent invalid relink metadata.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral("UPDATE image_cache SET path=:new_path, size_bytes=:size, format=:format, "
                "shooting_datetime=:shooting, creation_datetime=:creation, update_datetime=:updated, "
                "gps_latitude=:latitude, gps_longitude=:longitude, modified_ms=:modified, thumbnail_png=:thumbnail, "
                "thumbnail_version=1, content_hash=:hash, cached_at=CURRENT_TIMESTAMP WHERE path=:old_path"));
            query.bindValue(QStringLiteral(":new_path"), image.path);
            query.bindValue(QStringLiteral(":size"), image.sizeBytes);
            query.bindValue(QStringLiteral(":format"), image.format);
            query.bindValue(QStringLiteral(":shooting"), image.shootingDateTime.isEmpty() ? QVariant() : QVariant(image.shootingDateTime));
            query.bindValue(QStringLiteral(":creation"), image.creationDateTime.isEmpty() ? QVariant() : QVariant(image.creationDateTime));
            query.bindValue(QStringLiteral(":updated"), image.updateDateTime.isEmpty() ? QVariant() : QVariant(image.updateDateTime));
            query.bindValue(QStringLiteral(":latitude"), image.hasGpsPosition ? QVariant(image.gpsLatitude) : QVariant());
            query.bindValue(QStringLiteral(":longitude"), image.hasGpsPosition ? QVariant(image.gpsLongitude) : QVariant());
            query.bindValue(QStringLiteral(":modified"), image.modifiedMs);
            query.bindValue(QStringLiteral(":thumbnail"), image.thumbnailPng);
            query.bindValue(QStringLiteral(":hash"), image.contentHash);
            query.bindValue(QStringLiteral(":old_path"), oldPath);
            if (query.exec()) changed = query.numRowsAffected() > 0;
            else error = query.lastError().text();
        }
        QByteArray result;
        QDataStream response(&result, QIODevice::WriteOnly);
        response << error.isEmpty() << error << changed;
        payload = result;
    } else if (operation == UpdateHashRequest) {
        QString path;
        QByteArray hash;
        requestStream >> path >> hash;
        QString error;
        bool changed = false;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty() || hash.isEmpty()) {
            error = QStringLiteral("The scanner sent an invalid image hash update.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral("UPDATE image_cache SET content_hash=:hash WHERE path=:path"));
            query.bindValue(QStringLiteral(":hash"), hash);
            query.bindValue(QStringLiteral(":path"), path);
            if (query.exec()) changed = query.numRowsAffected() > 0;
            else error = query.lastError().text();
        }
        QByteArray result;
        QDataStream response(&result, QIODevice::WriteOnly);
        response << error.isEmpty() << error << changed;
        payload = result;
    } else if (operation == UpdateGpsRequest) {
        QString path;
        bool hasGpsPosition = false;
        double latitude = 0.0;
        double longitude = 0.0;
        requestStream >> path >> hasGpsPosition >> latitude >> longitude;
        bool changed = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty() ||
            (hasGpsPosition && (!std::isfinite(latitude) || !std::isfinite(longitude) ||
                                std::abs(latitude) > 90.0 || std::abs(longitude) > 180.0))) {
            error = QStringLiteral("The cache action sent an invalid GPS update.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral("UPDATE image_cache SET gps_latitude=:latitude, gps_longitude=:longitude WHERE path=:path"));
            query.bindValue(QStringLiteral(":latitude"), hasGpsPosition ? QVariant(latitude) : QVariant());
            query.bindValue(QStringLiteral(":longitude"), hasGpsPosition ? QVariant(longitude) : QVariant());
            query.bindValue(QStringLiteral(":path"), path);
            if (query.exec())
                changed = true;
            else
                error = query.lastError().text();
        }
        payload = encodeAdded(changed, error);
    } else if (operation == UpdateImageDateRequest) {
        QString path;
        QString dateTime;
        QString updateDateTime;
        requestStream >> path >> dateTime >> updateDateTime;
        bool changed = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty() ||
            (dateTime.isEmpty() && updateDateTime.isEmpty())) {
            error = QStringLiteral("The cache action sent an invalid metadata update.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            query.prepare(QStringLiteral("UPDATE image_cache SET shooting_datetime = COALESCE(NULLIF(:date, ''), shooting_datetime), "
                                         "update_datetime = COALESCE(NULLIF(:updated, ''), update_datetime) "
                                         "WHERE path = :path"));
            query.bindValue(QStringLiteral(":date"), dateTime);
            query.bindValue(QStringLiteral(":updated"), updateDateTime);
            query.bindValue(QStringLiteral(":path"), path);
            if (query.exec())
                changed = true;
            else
                error = query.lastError().text();
        }
        payload = encodeAdded(changed, error);
    } else if (operation == ReplacePhotoLabelsRequest) {
        quint32 labelCount = 0;
        requestStream >> labelCount;
        QVector<PhotoLabel> labels;
        QString error;
        if (requestStream.status() != QDataStream::Ok || labelCount > 1000000) {
            error = QStringLiteral("The cache action sent an invalid photo-label count.");
        } else {
            labels.reserve(static_cast<qsizetype>(labelCount));
            for (quint32 index = 0; index < labelCount; ++index) {
                PhotoLabel label;
                quint32 imageCount = 0;
                requestStream >> label.guid >> label.color >> label.shortText >> label.description
                              >> label.eventStart >> label.eventEnd >> label.hasGpsPosition
                              >> label.gpsLatitude >> label.gpsLongitude >> imageCount;
                if (requestStream.status() != QDataStream::Ok || imageCount > 1000000) {
                    error = QStringLiteral("The cache action sent invalid photo-label data.");
                    break;
                }
                label.imagePaths.reserve(static_cast<qsizetype>(imageCount));
                for (quint32 imageIndex = 0; imageIndex < imageCount; ++imageIndex) {
                    QString path;
                    requestStream >> path;
                    if (requestStream.status() != QDataStream::Ok) {
                        error = QStringLiteral("The cache action sent invalid photo-label image paths.");
                        break;
                    }
                    label.imagePaths.append(std::move(path));
                }
                if (!error.isEmpty())
                    break;
                labels.append(std::move(label));
            }
            if (error.isEmpty() && requestStream.status() != QDataStream::Ok)
                error = QStringLiteral("The cache action sent incomplete photo-label data.");
        }
        bool success = false;
        if (error.isEmpty()) {
            success = writePhotoLabelsToDatabase(labels);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == UpdatePhotoLabelRequest) {
        PhotoLabelDetails label;
        requestStream >> label.guid >> label.color >> label.shortText >> label.description
                      >> label.eventStart >> label.eventEnd >> label.hasGpsPosition
                      >> label.gpsLatitude >> label.gpsLongitude;
        bool success = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || label.guid.isEmpty()) {
            error = QStringLiteral("The cache action sent invalid photo-label details.");
        } else {
            success = updatePhotoLabelInDatabase(label);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == ListPhotoLabelsRequest) {
        const QVector<PhotoLabelDetails> labels = readPhotoLabelsFromDatabase();
        const bool success = m_error.isEmpty();
        QDataStream response(&payload, QIODevice::WriteOnly);
        response << success << m_error << static_cast<quint32>(labels.size());
        for (const PhotoLabelDetails &label : labels) {
            response << label.guid << label.color << label.shortText << label.description
                     << label.eventStart << label.eventEnd << label.hasGpsPosition
                     << label.gpsLatitude << label.gpsLongitude;
        }
    } else if (operation == ReassignPhotoLabelRequest) {
        QString imagePath;
        QString oldGuid;
        PhotoLabelDetails newLabel;
        requestStream >> imagePath >> oldGuid
                      >> newLabel.guid >> newLabel.color >> newLabel.shortText >> newLabel.description
                      >> newLabel.eventStart >> newLabel.eventEnd >> newLabel.hasGpsPosition
                      >> newLabel.gpsLatitude >> newLabel.gpsLongitude;
        bool success = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || imagePath.isEmpty() ||
            oldGuid.isEmpty() || newLabel.guid.isEmpty()) {
            error = QStringLiteral("The cache action sent an invalid photo-label assignment.");
        } else {
            success = reassignPhotoLabelInDatabase(imagePath, oldGuid, newLabel);
            if (!success)
                error = m_error;
        }
        payload = encodeAdded(success, error);
    } else if (operation == HideImageRequest || operation == DeleteImageRequest || operation == UnhideImageRequest) {
        QString path;
        requestStream >> path;
        bool success = false;
        bool changed = false;
        QString error;
        if (requestStream.status() != QDataStream::Ok || path.isEmpty()) {
            error = QStringLiteral("The cache action sent an invalid image path.");
        } else {
            QSqlQuery query(m_databaseHolder->database);
            if (operation == HideImageRequest) {
                query.prepare(QStringLiteral("UPDATE image_cache SET is_hidden = 1 WHERE path = :path"));
            } else if (operation == UnhideImageRequest) {
                query.prepare(QStringLiteral("UPDATE image_cache SET is_hidden = 0 WHERE path = :path"));
            } else {
                query.prepare(QStringLiteral("DELETE FROM image_cache WHERE path = :path"));
            }
            query.bindValue(QStringLiteral(":path"), path);
            if (query.exec()) {
                success = true;
                changed = query.numRowsAffected() > 0;
            } else {
                error = query.lastError().text();
            }
        }
        payload = encodeAdded(changed, error);
        if (!error.isEmpty())
            payload = encodeAdded(false, error);
    } else {
        payload = encodeError(QStringLiteral("Unsupported image cache request."));
    }

    socket->write(framePayload(payload));
    socket->flush();
    socket->disconnectFromServer();
}

QVector<ImageMetadata> ImageCache::cachedImagesOrderedByDate(int offset, int limit, const QString &year,
                                                            ImageDateMode dateMode, const QString &month)
{
    if (!m_initialized && !initialize())
        return {};

    if (m_isServer)
        return readImagesFromDatabase(offset, limit, year, dateMode, month);

    QVector<ImageMetadata> images;
    if (requestImagesFromService(offset, limit, year, dateMode, month, &images))
        return images;

    // The process that owned the service may have exited. Re-elect an owner
    // lazily and retry once so remaining app instances can keep using cache.
    if (!startService())
        return {};
    if (m_isServer)
        return readImagesFromDatabase(offset, limit, year, dateMode, month);
    requestImagesFromService(offset, limit, year, dateMode, month, &images);
    return images;
}

QStringList ImageCache::cachedImageYearsOrdered(ImageDateMode dateMode)
{
    if (!m_initialized && !initialize())
        return {};
    if (m_isServer)
        return readImageYearsFromDatabase(dateMode);

    QStringList years;
    if (requestImageYearsFromService(dateMode, &years))
        return years;
    if (!startService())
        return {};
    if (m_isServer)
        return readImageYearsFromDatabase(dateMode);
    requestImageYearsFromService(dateMode, &years);
    return years;
}

QStringList ImageCache::cachedImageMonthsOrdered(const QString &year, ImageDateMode dateMode)
{
    if (!m_initialized && !initialize())
        return {};
    if (m_isServer)
        return readImageMonthsFromDatabase(year, dateMode);

    QStringList months;
    if (requestImageMonthsFromService(year, dateMode, &months))
        return months;
    if (!startService())
        return {};
    if (m_isServer)
        return readImageMonthsFromDatabase(year, dateMode);
    requestImageMonthsFromService(year, dateMode, &months);
    return months;
}

bool ImageCache::isAvailable() const
{
    return m_initialized;
}

QString ImageCache::databasePath() const
{
    return m_databasePath;
}

QString ImageCache::errorString() const
{
    return m_error;
}
