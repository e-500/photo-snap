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

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdint>

struct PhotoForClustering
{
    QString photoId;
    QDateTime shootingDateTime;
    bool hasGpsPosition = false;
    double latitude = 0.0;
    double longitude = 0.0;
};

struct PhotoEvent
{
    QStringList photoIds;
    QDateTime eventStart;
    QDateTime eventEnd;
    bool hasGpsPosition = false;
    double centerLatitude = 0.0;
    double centerLongitude = 0.0;
    double extentMeters = 0.0;
};

struct PhotoClusteringConfig
{
    double gpsRadiusMeters = 500.0;
    int minSamples = 1;
    std::int64_t maxTimeGapSeconds = 12 * 60 * 60;
    std::int64_t maxEventDurationSeconds = 24 * 60 * 60;
};

class PhotoClustering final
{
public:
    static QVector<PhotoEvent> cluster(const QVector<PhotoForClustering> &photos,
                                       const PhotoClusteringConfig &config = {});
    static double distanceMeters(double latitude1, double longitude1,
                                 double latitude2, double longitude2);
};
