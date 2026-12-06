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

#include "PhotoClustering.h"

#include <QHash>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace {
constexpr double EarthRadiusMeters = 6371000.0;
constexpr double Pi = 3.14159265358979323846;
constexpr int Unvisited = -2;
constexpr int Noise = -1;

struct UnitPoint
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct GridKey
{
    qint64 x = 0;
    qint64 y = 0;
    qint64 z = 0;

    bool operator==(const GridKey &other) const
    {
        return x == other.x && y == other.y && z == other.z;
    }
};

uint qHash(const GridKey &key, uint seed = 0)
{
    seed = static_cast<uint>(::qHash(key.x, seed));
    seed = static_cast<uint>(::qHash(key.y, seed));
    return static_cast<uint>(::qHash(key.z, seed));
}

UnitPoint toUnitPoint(double latitude, double longitude)
{
    const double lat = latitude * Pi / 180.0;
    const double lon = longitude * Pi / 180.0;
    const double cosLat = std::cos(lat);
    return {cosLat * std::cos(lon), cosLat * std::sin(lon), std::sin(lat)};
}

bool validPosition(const PhotoForClustering &photo)
{
    return photo.hasGpsPosition && std::isfinite(photo.latitude) && std::isfinite(photo.longitude) &&
           std::abs(photo.latitude) <= 90.0 && std::abs(photo.longitude) <= 180.0;
}

QVector<PhotoEvent> compactGeoClusters(const QVector<PhotoForClustering> &photos,
                                       const QVector<int> &members,
                                       const QVector<UnitPoint> &points,
                                       double radiusMeters,
                                       int minSamples,
                                       QVector<bool> *assigned)
{
    const double searchRadius = qMin(radiusMeters, Pi * EarthRadiusMeters);
    const double angularRadius = searchRadius / EarthRadiusMeters;
    const double chordRadius = 2.0 * std::sin(angularRadius / 2.0);
    const double cellSize = qMax(chordRadius, 1e-12);
    QHash<GridKey, QVector<int>> grid;
    for (int index : members) {
        const UnitPoint &point = points.at(index);
        const GridKey key{static_cast<qint64>(std::floor((point.x + 1.0) / cellSize)),
                          static_cast<qint64>(std::floor((point.y + 1.0) / cellSize)),
                          static_cast<qint64>(std::floor((point.z + 1.0) / cellSize))};
        grid[key].append(index);
    }

    const auto neighbors = [&](int index, bool skipAssigned) {
        QVector<int> result;
        const UnitPoint &point = points.at(index);
        const GridKey center{static_cast<qint64>(std::floor((point.x + 1.0) / cellSize)),
                             static_cast<qint64>(std::floor((point.y + 1.0) / cellSize)),
                             static_cast<qint64>(std::floor((point.z + 1.0) / cellSize))};
        for (qint64 dx = -1; dx <= 1; ++dx) {
            for (qint64 dy = -1; dy <= 1; ++dy) {
                for (qint64 dz = -1; dz <= 1; ++dz) {
                    const QVector<int> candidates = grid.value({center.x + dx, center.y + dy, center.z + dz});
                    for (int candidate : candidates) {
                        if (skipAssigned && assigned->at(candidate))
                            continue;
                        if (PhotoClustering::distanceMeters(
                                photos.at(index).latitude, photos.at(index).longitude,
                                photos.at(candidate).latitude, photos.at(candidate).longitude) <= radiusMeters)
                            result.append(candidate);
                    }
                }
            }
        }
        return result;
    };

    // At min_samples=1, DBSCAN reduces to connected components; bounded neighbor groups prevent chaining.
    if (minSamples <= 1) {
        QVector<PhotoEvent> events;
        for (int seed : members) {
            if (assigned->at(seed))
                continue;
            PhotoEvent event;
            event.hasGpsPosition = true;
            double latitudeTotal = 0.0;
            double longitudeTotal = 0.0;
            QVector<int> groupMembers;
            for (int candidate : neighbors(seed, true)) {
                assigned->operator[](candidate) = true;
                event.photoIds.append(photos.at(candidate).photoId);
                groupMembers.append(candidate);
                latitudeTotal += photos.at(candidate).latitude;
                longitudeTotal += photos.at(candidate).longitude;
            }
            if (event.photoIds.isEmpty())
                continue;
            event.centerLatitude = latitudeTotal / event.photoIds.size();
            event.centerLongitude = longitudeTotal / event.photoIds.size();
            for (int candidate : groupMembers)
                event.extentMeters = qMax(event.extentMeters, PhotoClustering::distanceMeters(
                    event.centerLatitude, event.centerLongitude,
                    photos.at(candidate).latitude, photos.at(candidate).longitude));
            events.append(std::move(event));
        }
        return events;
    }

    QVector<int> dbscanLabels(photos.size(), Unvisited);
    QVector<int> queuedGeneration(photos.size(), 0);
    int clusterId = 0;
    int currentGeneration = 0;
    for (int index : members) {
        if (dbscanLabels.at(index) != Unvisited)
            continue;
        const QVector<int> seedNeighbors = neighbors(index, false);
        if (seedNeighbors.size() < qMax(1, minSamples)) {
            dbscanLabels[index] = Noise;
            continue;
        }

        dbscanLabels[index] = clusterId;
        QVector<int> expansion = seedNeighbors;
        ++currentGeneration;
        for (int neighbor : seedNeighbors)
            queuedGeneration[neighbor] = currentGeneration;
        for (qsizetype cursor = 0; cursor < expansion.size(); ++cursor) {
            const int candidate = expansion.at(cursor);
            if (dbscanLabels.at(candidate) == Noise)
                dbscanLabels[candidate] = clusterId;
            if (dbscanLabels.at(candidate) != Unvisited)
                continue;
            dbscanLabels[candidate] = clusterId;
            const QVector<int> candidateNeighbors = neighbors(candidate, false);
            if (candidateNeighbors.size() >= qMax(1, minSamples)) {
                for (int neighbor : candidateNeighbors) {
                    if ((dbscanLabels.at(neighbor) == Unvisited || dbscanLabels.at(neighbor) == Noise) &&
                        queuedGeneration.at(neighbor) != currentGeneration) {
                        expansion.append(neighbor);
                        queuedGeneration[neighbor] = currentGeneration;
                    }
                }
            }
        }
        ++clusterId;
    }

    QVector<QVector<int>> dbscanClusters(clusterId);
    for (int index : members) {
        const int label = dbscanLabels.at(index);
        if (label >= 0)
            dbscanClusters[label].append(index);
    }

    QVector<PhotoEvent> events;
    for (const QVector<int> &cluster : dbscanClusters) {
        for (int seed : cluster) {
            if (assigned->at(seed))
                continue;
            PhotoEvent event;
            event.hasGpsPosition = true;
            double latitudeTotal = 0.0;
            double longitudeTotal = 0.0;
            QVector<int> groupMembers;
            for (int candidate : cluster) {
                if (assigned->at(candidate) ||
                    PhotoClustering::distanceMeters(
                        photos.at(seed).latitude, photos.at(seed).longitude,
                        photos.at(candidate).latitude, photos.at(candidate).longitude) > radiusMeters)
                    continue;
                assigned->operator[](candidate) = true;
                event.photoIds.append(photos.at(candidate).photoId);
                groupMembers.append(candidate);
                latitudeTotal += photos.at(candidate).latitude;
                longitudeTotal += photos.at(candidate).longitude;
            }
            if (event.photoIds.isEmpty())
                continue;
            event.centerLatitude = latitudeTotal / event.photoIds.size();
            event.centerLongitude = longitudeTotal / event.photoIds.size();
            for (int candidate : groupMembers)
                event.extentMeters = qMax(event.extentMeters, PhotoClustering::distanceMeters(
                    event.centerLatitude, event.centerLongitude,
                    photos.at(candidate).latitude, photos.at(candidate).longitude));
            events.append(std::move(event));
        }
    }

    for (int index : members) {
        if (dbscanLabels.at(index) != Noise || assigned->at(index))
            continue;
        PhotoEvent event;
        event.hasGpsPosition = true;
        event.centerLatitude = photos.at(index).latitude;
        event.centerLongitude = photos.at(index).longitude;
        event.photoIds.append(photos.at(index).photoId);
        assigned->operator[](index) = true;
        events.append(std::move(event));
    }
    return events;
}

void appendEventDateTime(PhotoEvent *event, const QDateTime &dateTime)
{
    if (!dateTime.isValid())
        return;
    if (!event->eventStart.isValid() || dateTime < event->eventStart)
        event->eventStart = dateTime;
    if (!event->eventEnd.isValid() || dateTime > event->eventEnd)
        event->eventEnd = dateTime;
}
}

double PhotoClustering::distanceMeters(double latitude1, double longitude1,
                                       double latitude2, double longitude2)
{
    const double lat1 = latitude1 * Pi / 180.0;
    const double lat2 = latitude2 * Pi / 180.0;
    const double dLat = lat2 - lat1;
    const double dLon = (longitude2 - longitude1) * Pi / 180.0;
    const double sinLat = std::sin(dLat / 2.0);
    const double sinLon = std::sin(dLon / 2.0);
    const double a = qBound(0.0, sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon, 1.0);
    return 2.0 * EarthRadiusMeters * std::asin(std::sqrt(a));
}

QVector<PhotoEvent> PhotoClustering::cluster(const QVector<PhotoForClustering> &photos,
                                             const PhotoClusteringConfig &config)
{
    QVector<UnitPoint> points(photos.size());
    QVector<int> geotagged;
    QVector<int> unlocated;
    QVector<bool> assigned(photos.size(), false);
    for (int index = 0; index < photos.size(); ++index) {
        if (validPosition(photos.at(index))) {
            geotagged.append(index);
            points[index] = toUnitPoint(photos.at(index).latitude, photos.at(index).longitude);
        } else {
            unlocated.append(index);
        }
    }

    const double radiusMeters = std::isfinite(config.gpsRadiusMeters)
        ? qMax(0.0, config.gpsRadiusMeters) : 500.0;
    QVector<PhotoEvent> geoEvents = compactGeoClusters(
        photos, geotagged, points, radiusMeters, config.minSamples, &assigned);
    QVector<PhotoEvent> events;
    QHash<QString, int> photoIndexById;
    for (int index = 0; index < photos.size(); ++index)
        photoIndexById.insert(photos.at(index).photoId, index);
    const qint64 maxGap = qMax<qint64>(0, config.maxTimeGapSeconds);
    const qint64 maxDuration = qMax<qint64>(0, config.maxEventDurationSeconds);

    const auto appendTemporalEvents = [&](const QVector<int> &indices, bool hasGps) {
        QVector<int> dated;
        QVector<int> undated;
        for (int index : indices) {
            (photos.at(index).shootingDateTime.isValid() ? dated : undated).append(index);
        }
        std::sort(dated.begin(), dated.end(), [&](int left, int right) {
            return photos.at(left).shootingDateTime < photos.at(right).shootingDateTime;
        });
        PhotoEvent current;
        current.hasGpsPosition = hasGps;
        QVector<int> currentIndices;
        for (int index : dated) {
            const QDateTime dateTime = photos.at(index).shootingDateTime;
            const bool splitForGap = !currentIndices.isEmpty() &&
                photos.at(index).shootingDateTime.toSecsSinceEpoch() -
                    photos.at(currentIndices.constLast()).shootingDateTime.toSecsSinceEpoch() > maxGap;
            const bool splitForDuration = !currentIndices.isEmpty() &&
                dateTime.toSecsSinceEpoch() - current.eventStart.toSecsSinceEpoch() > maxDuration;
            if (splitForGap || splitForDuration) {
                events.append(std::move(current));
                current = PhotoEvent();
                current.hasGpsPosition = hasGps;
                currentIndices.clear();
            }
            current.photoIds.append(photos.at(index).photoId);
            appendEventDateTime(&current, dateTime);
            currentIndices.append(index);
        }
        if (!current.photoIds.isEmpty())
            events.append(std::move(current));
        for (int index : undated) {
            PhotoEvent event;
            event.hasGpsPosition = hasGps;
            event.photoIds.append(photos.at(index).photoId);
            events.append(std::move(event));
        }
    };

    for (const PhotoEvent &geoEvent : std::as_const(geoEvents)) {
        QVector<int> indices;
        indices.reserve(geoEvent.photoIds.size());
        for (const QString &photoId : geoEvent.photoIds)
            if (photoIndexById.contains(photoId))
                indices.append(photoIndexById.value(photoId));
        const qsizetype startIndex = events.size();
        appendTemporalEvents(indices, true);
        for (qsizetype eventIndex = startIndex; eventIndex < events.size(); ++eventIndex) {
            PhotoEvent &event = events[eventIndex];
            double latitudeTotal = 0.0;
            double longitudeTotal = 0.0;
            for (const QString &photoId : event.photoIds) {
                const int photoIndex = photoIndexById.value(photoId, -1);
                if (photoIndex < 0)
                    continue;
                latitudeTotal += photos.at(photoIndex).latitude;
                longitudeTotal += photos.at(photoIndex).longitude;
            }
            if (!event.photoIds.isEmpty()) {
                event.centerLatitude = latitudeTotal / event.photoIds.size();
                event.centerLongitude = longitudeTotal / event.photoIds.size();
            }
            for (const QString &photoId : event.photoIds) {
                const int photoIndex = photoIndexById.value(photoId, -1);
                if (photoIndex >= 0)
                    event.extentMeters = qMax(event.extentMeters, distanceMeters(
                        event.centerLatitude, event.centerLongitude,
                        photos.at(photoIndex).latitude, photos.at(photoIndex).longitude));
            }
        }
    }

    // Keep missing-GPS photos separate from geo-clusters, but use time to recover events.
    appendTemporalEvents(unlocated, false);
    return events;
}
