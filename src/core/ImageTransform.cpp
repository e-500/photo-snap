#include "ImageTransform.h"

#include <QTransform>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace ImageTransform {

double normalizeRotation(double degrees)
{
    double normalized = std::remainder(degrees, 360.0);
    if (normalized <= -180.0)
        normalized += 360.0;
    if (normalized > 180.0)
        normalized -= 360.0;
    return normalized;
}

double addQuarterTurn(double degrees)
{
    return normalizeRotation(degrees + 90.0);
}

QImage rotate(const QImage &source, double degrees)
{
    if (source.isNull())
        return {};
    const double normalized = normalizeRotation(degrees);
    if (qFuzzyIsNull(normalized))
        return source.copy();
    return source.transformed(
        QTransform().rotate(normalized),
        Qt::SmoothTransformation);
}

QImage cropNormalized(const QImage &source, const QRectF &normalizedRect)
{
    if (source.isNull())
        return {};

    const QRectF valid = normalizedRect.intersected(QRectF(0.0, 0.0, 1.0, 1.0));
    if (valid.width() <= 0.0 || valid.height() <= 0.0)
        return source.copy();

    const auto stablePixelCoordinate = [](qreal coordinate) {
        const qreal nearestPixel = std::round(coordinate);
        return qAbs(coordinate - nearestPixel) < 0.000001 ? nearestPixel : coordinate;
    };
    const QRect crop(
        qBound(0, qFloor(stablePixelCoordinate(valid.left() * source.width())),
               source.width()),
        qBound(0, qFloor(stablePixelCoordinate(valid.top() * source.height())),
               source.height()),
        qMin(source.width(), qCeil(stablePixelCoordinate(valid.width() * source.width()))),
        qMin(source.height(), qCeil(stablePixelCoordinate(valid.height() * source.height()))));
    return source.copy(crop.intersected(source.rect()));
}

}
