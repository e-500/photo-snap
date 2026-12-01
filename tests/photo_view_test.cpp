#include "photoview.h"

#include <QApplication>
#include <QQuickItem>
#include <QQuickWidget>
#include <QPixmap>
#include <QWheelEvent>
#include <QtTest>

class PhotoViewTest final : public QObject
{
    Q_OBJECT

private slots:
    void qmlSceneLoads();
    void cropRatiosMapToPhotoCoordinates();
    void panningKeepsCropInsidePhoto();
    void zoomCommandsUpdateTheQmlImage();
    void qmlMouseEventsPanPhoto();
};

void PhotoViewTest::qmlSceneLoads()
{
    PhotoView view;

    QCOMPARE(view.status(), QQuickWidget::Ready);
    QVERIFY(view.rootObject());
    QVERIFY(!view.hasPhoto());
}

void PhotoViewTest::cropRatiosMapToPhotoCoordinates()
{
    PhotoView view;
    view.resize(300, 240);
    view.setPhoto(QPixmap(400, 200));
    view.setCropMode(true);

    QCOMPARE(view.cropViewportRect(), QRect(54, 24, 192, 192));
    view.fitPhotoToRect(view.cropViewportRect());

    const QRectF mappedSquare = view.mapViewportRectToPhoto(view.cropViewportRect());
    QVERIFY(QRectF(0, 0, 400, 200).contains(mappedSquare));
    QVERIFY(qAbs(mappedSquare.width() - mappedSquare.height()) < 0.0001);

    view.setCropAspectRatio(16.0 / 9.0);
    QCOMPARE(view.cropViewportRect(), QRect(30, 52, 240, 135));
    const QRectF mappedWide = view.mapViewportRectToPhoto(view.cropViewportRect());
    QVERIFY(qAbs(mappedWide.width() / mappedWide.height() - 16.0 / 9.0) < 0.0001);
}

void PhotoViewTest::panningKeepsCropInsidePhoto()
{
    PhotoView view;
    view.resize(300, 240);
    view.setPhoto(QPixmap(400, 400));
    view.setCropMode(true);
    view.fitPhotoToRect(view.cropViewportRect());
    view.zoomIn();

    QVERIFY(QMetaObject::invokeMethod(&view, "panBy", Qt::DirectConnection,
                                      Q_ARG(qreal, 0.0), Q_ARG(qreal, 10000.0)));
    const QRectF mappedCrop = view.mapViewportRectToPhoto(view.cropViewportRect());
    QVERIFY(QRectF(0, 0, 400, 400).contains(mappedCrop));
    QVERIFY(qAbs(mappedCrop.top()) < 0.0001);

    QVERIFY(QMetaObject::invokeMethod(&view, "panBy", Qt::DirectConnection,
                                      Q_ARG(qreal, 0.0), Q_ARG(qreal, -10000.0)));
    const QRectF mappedAtBottom = view.mapViewportRectToPhoto(view.cropViewportRect());
    QVERIFY(qAbs(mappedAtBottom.bottom() - 400.0) < 0.0001);
}

void PhotoViewTest::zoomCommandsUpdateTheQmlImage()
{
    PhotoView view;
    view.resize(400, 300);
    view.setPhoto(QPixmap(800, 600));

    QCOMPARE(view.zoomFactor(), qreal(0.5));
    view.zoomIn();
    QCOMPARE(view.zoomFactor(), qreal(0.625));
    QCOMPARE(view.rootObject()->property("zoomFactor").toReal(), view.zoomFactor());

    view.showActualSize();
    QCOMPARE(view.zoomFactor(), qreal(1.0));
    view.zoomOut();
    QCOMPARE(view.zoomFactor(), qreal(0.8));
}

void PhotoViewTest::qmlMouseEventsPanPhoto()
{
    PhotoView view;
    view.resize(300, 240);
    view.setPhoto(QPixmap(400, 400));
    view.setCropMode(true);
    view.fitPhotoToRect(view.cropViewportRect());
    view.zoomIn();
    view.show();
    QApplication::processEvents();

    const QRect crop = view.cropViewportRect();
    const QRectF before = view.mapViewportRectToPhoto(crop);
    const QPoint start = view.rect().center();
    QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&view, start + QPoint(10, 0), 20);
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, start + QPoint(10, 0));

    const QRectF after = view.mapViewportRectToPhoto(crop);
    QVERIFY(after.x() < before.x());

    const qreal zoomBeforeWheel = view.zoomFactor();
    const QPointF wheelPosition(view.rect().center());
    QWheelEvent wheelEvent(wheelPosition, view.mapToGlobal(wheelPosition.toPoint()),
                           QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                           Qt::ScrollUpdate, false);
    QApplication::sendEvent(&view, &wheelEvent);
    QCOMPARE(view.zoomFactor(), zoomBeforeWheel * 1.25);
}

QTEST_MAIN(PhotoViewTest)
#include "photo_view_test.moc"
