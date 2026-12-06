#include "../src/core/PhotoClustering.h"

#include <QtTest>

#include <algorithm>

namespace {
QDateTime dateTime(const QString &value)
{
    return QDateTime::fromString(value, Qt::ISODate);
}

PhotoForClustering photo(const QString &id, const QString &time, double latitude,
                         double longitude, bool hasGps = true)
{
    return {id, dateTime(time), hasGps, latitude, longitude};
}
}

class PhotoClusteringTest final : public QObject
{
    Q_OBJECT

private slots:
    void groupsNearbyPhotosAcrossSeveralHours();
    void appliesConfigurableSpatialAndTemporalLimits();
    void separatesVisitsAndDistantLocations();
    void boundsGeographicDensityChaining();
    void splitsEventsAtMaximumDuration();
    void assignsSingleAndUnlocatedPhotosSeparately();
    void handlesMissingCaptureTimeAsIndividualEvent();
};

void PhotoClusteringTest::groupsNearbyPhotosAcrossSeveralHours()
{
    const QVector<PhotoEvent> events = PhotoClustering::cluster({
        photo(QStringLiteral("a"), QStringLiteral("2026-06-01T09:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("b"), QStringLiteral("2026-06-01T14:00:00Z"), 45.0005, 9.0),
        photo(QStringLiteral("c"), QStringLiteral("2026-06-01T21:00:00Z"), 45.0007, 9.0)
    });

    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().photoIds.size(), 3);
    QCOMPARE(events.first().eventStart, dateTime(QStringLiteral("2026-06-01T09:00:00Z")));
    QCOMPARE(events.first().eventEnd, dateTime(QStringLiteral("2026-06-01T21:00:00Z")));
    QVERIFY(events.first().hasGpsPosition);
}

void PhotoClusteringTest::appliesConfigurableSpatialAndTemporalLimits()
{
    PhotoClusteringConfig config;
    config.gpsRadiusMeters = 1000.0;
    config.maxTimeGapSeconds = 2 * 60 * 60;
    config.maxEventDurationSeconds = 3 * 60 * 60;
    const QVector<PhotoEvent> events = PhotoClustering::cluster({
        photo(QStringLiteral("a"), QStringLiteral("2026-06-01T09:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("b"), QStringLiteral("2026-06-01T10:00:00Z"), 45.005, 9.0),
        photo(QStringLiteral("c"), QStringLiteral("2026-06-01T14:00:00Z"), 45.005, 9.0)
    }, config);

    QCOMPARE(events.size(), 2);
    QCOMPARE(events.first().photoIds.size(), 2);
    QCOMPARE(events.last().photoIds.size(), 1);
}

void PhotoClusteringTest::separatesVisitsAndDistantLocations()
{
    const QVector<PhotoEvent> repeatedLocation = PhotoClustering::cluster({
        photo(QStringLiteral("morning"), QStringLiteral("2026-06-01T09:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("next-day"), QStringLiteral("2026-06-02T09:00:00Z"), 45.0, 9.0)
    });
    QCOMPARE(repeatedLocation.size(), 2);

    const QVector<PhotoEvent> distantLocations = PhotoClustering::cluster({
        photo(QStringLiteral("one"), QStringLiteral("2026-06-01T09:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("two"), QStringLiteral("2026-06-01T10:00:00Z"), 45.018, 9.0)
    });
    QCOMPARE(distantLocations.size(), 2);
}

void PhotoClusteringTest::boundsGeographicDensityChaining()
{
    QVector<PhotoForClustering> photos;
    for (int index = 0; index < 12; ++index) {
        photos.append(photo(QString::number(index), QStringLiteral("2026-06-01T10:00:00Z"),
                            45.0 + index * 0.003, 9.0));
    }

    const QVector<PhotoEvent> events = PhotoClustering::cluster(photos);
    QVERIFY(events.size() > 1);
    for (const PhotoEvent &event : events) {
        QVERIFY(event.extentMeters <= 500.0);
    }
}

void PhotoClusteringTest::splitsEventsAtMaximumDuration()
{
    const QVector<PhotoEvent> events = PhotoClustering::cluster({
        photo(QStringLiteral("a"), QStringLiteral("2026-06-01T00:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("b"), QStringLiteral("2026-06-01T12:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("c"), QStringLiteral("2026-06-02T00:00:00Z"), 45.0, 9.0),
        photo(QStringLiteral("d"), QStringLiteral("2026-06-02T01:00:00Z"), 45.0, 9.0)
    });
    QCOMPARE(events.size(), 2);
    QCOMPARE(events.first().photoIds.size(), 3);
    QCOMPARE(events.last().photoIds.size(), 1);
    QCOMPARE(events.first().eventEnd.toSecsSinceEpoch() - events.first().eventStart.toSecsSinceEpoch(),
             qint64(24 * 60 * 60));
}

void PhotoClusteringTest::assignsSingleAndUnlocatedPhotosSeparately()
{
    const QVector<PhotoEvent> single = PhotoClustering::cluster({
        photo(QStringLiteral("single"), QStringLiteral("2026-06-01T09:00:00Z"), 45.0, 9.0)
    });
    QCOMPARE(single.size(), 1);
    QCOMPARE(single.first().photoIds, QStringList{QStringLiteral("single")});

    const QVector<PhotoEvent> unlocated = PhotoClustering::cluster({
        photo(QStringLiteral("a"), QStringLiteral("2026-06-01T09:00:00Z"), 0.0, 0.0, false),
        photo(QStringLiteral("b"), QStringLiteral("2026-06-01T10:00:00Z"), 0.0, 0.0, false),
        photo(QStringLiteral("c"), QStringLiteral("2026-06-02T10:00:00Z"), 0.0, 0.0, false)
    });
    QCOMPARE(unlocated.size(), 2);
    QVERIFY(!unlocated.first().hasGpsPosition);
    QCOMPARE(unlocated.first().photoIds.size(), 2);
    QCOMPARE(unlocated.last().photoIds.size(), 1);
}

void PhotoClusteringTest::handlesMissingCaptureTimeAsIndividualEvent()
{
    const QVector<PhotoEvent> events = PhotoClustering::cluster({
        photo(QStringLiteral("unknown-time"), QString(), 45.0, 9.0),
        photo(QStringLiteral("known-time"), QStringLiteral("2026-06-01T10:00:00Z"), 45.0, 9.0)
    });
    QCOMPARE(events.size(), 2);
    const auto unknownTime = std::find_if(events.cbegin(), events.cend(), [](const PhotoEvent &event) {
        return event.photoIds.contains(QStringLiteral("unknown-time"));
    });
    const auto knownTime = std::find_if(events.cbegin(), events.cend(), [](const PhotoEvent &event) {
        return event.photoIds.contains(QStringLiteral("known-time"));
    });
    QVERIFY(unknownTime != events.cend());
    QVERIFY(knownTime != events.cend());
    QVERIFY(!unknownTime->eventStart.isValid());
    QVERIFY(knownTime->eventStart.isValid());
}

QTEST_APPLESS_MAIN(PhotoClusteringTest)
#include "photo_clustering_test.moc"
