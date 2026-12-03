#include "photoview.h"

#include <QApplication>
#include <QQuickItem>
#include <QQuickWidget>
#include <QPixmap>
#include <QWheelEvent>
#include <QtTest>

#include <cmath>

class PhotoViewTest final : public QObject
{
    Q_OBJECT

private slots:
    void qmlSceneLoads();
    void cropRatiosMapToPhotoCoordinates();
    void manualCropSizeMapsToExactPixels();
    void cropHandleResizeKeepsSelectionCentered();
    void cropHandleResizePreservesAspectRatio();
    void panningKeepsCropInsidePhoto();
    void zoomCommandsUpdateTheQmlImage();
    void resizeRecentersWithoutChangingZoom();
    void qmlMouseEventsPanPhoto();
    void wheelResumeSameDirectionBoostsSpeed();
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

void PhotoViewTest::manualCropSizeMapsToExactPixels()
{
    PhotoView view;
    view.resize(300, 240);
    view.setPhoto(QPixmap(400, 300));
    view.setCropMode(true);

    QVERIFY(view.setCropPixelSize(QSize(123, 77)));
    QRectF mappedCrop = view.mapViewportRectToPhoto(view.cropViewportRectF());
    QVERIFY(qAbs(mappedCrop.width() - 123.0) < 0.0001);
    QVERIFY(qAbs(mappedCrop.height() - 77.0) < 0.0001);
    QVERIFY(QRectF(0, 0, 400, 300).contains(mappedCrop));

    view.zoomIn();
    mappedCrop = view.mapViewportRectToPhoto(view.cropViewportRectF());
    QVERIFY(qAbs(mappedCrop.width() - 123.0) < 0.0001);
    QVERIFY(qAbs(mappedCrop.height() - 77.0) < 0.0001);
    QVERIFY(QRectF(0, 0, 400, 300).contains(mappedCrop));

    QVERIFY(QMetaObject::invokeMethod(&view, "panBy", Qt::DirectConnection,
                                      Q_ARG(qreal, -10000.0), Q_ARG(qreal, 10000.0)));
    mappedCrop = view.mapViewportRectToPhoto(view.cropViewportRectF());
    QVERIFY(qAbs(mappedCrop.width() - 123.0) < 0.0001);
    QVERIFY(qAbs(mappedCrop.height() - 77.0) < 0.0001);
    QVERIFY(QRectF(0, 0, 400, 300).contains(mappedCrop));

    view.resize(360, 270);
    QApplication::processEvents();
    mappedCrop = view.mapViewportRectToPhoto(view.cropViewportRectF());
    QVERIFY(qAbs(mappedCrop.width() - 123.0) < 0.0001);
    QVERIFY(qAbs(mappedCrop.height() - 77.0) < 0.0001);
    QVERIFY(QRectF(0, 0, 400, 300).contains(mappedCrop));
}

void PhotoViewTest::cropHandleResizeKeepsSelectionCentered()
{
    PhotoView view;
    view.resize(400, 300);
    view.show();
    QApplication::processEvents();
    view.setPhoto(QPixmap(400, 300));
    view.setCropMode(true);
    QApplication::processEvents();

    QSignalSpy clickedSpy(&view, &PhotoView::clicked);
    const QRectF before = view.mapViewportRectToPhoto(view.cropViewportRectF());
    const QPoint start(qRound(view.cropViewportRectF().left()),
                       qRound(view.cropViewportRectF().top()));
    QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&view, start - QPoint(10, 10), 20);
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier,
                        start - QPoint(10, 10));

    const QRectF after = view.mapViewportRectToPhoto(view.cropViewportRectF());
    QCOMPARE(clickedSpy.count(), 0);
    QVERIFY(after.width() > before.width());
    QVERIFY(after.height() > before.height());
    QVERIFY(qAbs(after.center().x() - before.center().x()) < 0.001);
    QVERIFY(qAbs(after.center().y() - before.center().y()) < 0.001);
    QCOMPARE(view.cropViewportRectF().center(),
             QPointF(view.width() / 2.0, view.height() / 2.0));
}

void PhotoViewTest::cropHandleResizePreservesAspectRatio()
{
    PhotoView view;
    view.resize(400, 300);
    view.show();
    QApplication::processEvents();
    view.setPhoto(QPixmap(400, 300));
    view.setCropAspectRatio(16.0 / 9.0);
    view.setCropMode(true);
    QApplication::processEvents();

    const QRectF before = view.cropViewportRectF();
    const QPoint start(qRound(before.left()), qRound(before.top()));
    QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&view, start - QPoint(10, 10), 20);
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier,
                        start - QPoint(10, 10));

    const QRectF after = view.cropViewportRectF();
    QVERIFY(after.width() > before.width());
    QVERIFY(after.height() > before.height());
    QVERIFY(qAbs(after.width() / after.height() - 16.0 / 9.0) < 0.001);
    QCOMPARE(after.center(), QPointF(view.width() / 2.0, view.height() / 2.0));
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

void PhotoViewTest::resizeRecentersWithoutChangingZoom()
{
    PhotoView view;
    view.resize(400, 300);
    view.setPhoto(QPixmap(800, 600));
    view.show();
    QApplication::processEvents();
    view.zoomIn();
    QVERIFY(QMetaObject::invokeMethod(&view, "panBy", Qt::DirectConnection,
                                      Q_ARG(qreal, 40.0), Q_ARG(qreal, 30.0)));

    const qreal zoom = view.zoomFactor();
    view.resize(600, 500);
    QApplication::processEvents();

    QCOMPARE(view.zoomFactor(), zoom);
    const qreal expectedX = (view.width() - 800.0 * zoom) / 2.0;
    const qreal expectedY = (view.height() - 600.0 * zoom) / 2.0;
    QCOMPARE(view.rootObject()->property("imageX").toReal(), expectedX);
    QCOMPARE(view.rootObject()->property("imageY").toReal(), expectedY);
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
    QCOMPARE(view.zoomFactor(), zoomBeforeWheel);
    QTRY_VERIFY_WITH_TIMEOUT(view.zoomFactor() > zoomBeforeWheel, 250);
    const qreal firstWheelFrame = view.zoomFactor();
    QTest::qWait(600);
    const qreal settledZoom = view.zoomFactor();
    QVERIFY(settledZoom > firstWheelFrame);
    QTest::qWait(50);
    QVERIFY(qAbs(view.zoomFactor() - settledZoom) < 0.0001);
}

void PhotoViewTest::wheelResumeSameDirectionBoostsSpeed()
{
    PhotoView resumedView;
    PhotoView deceleratingView;
    for (PhotoView *view : {&resumedView, &deceleratingView}) {
        view->resize(400, 300);
        view->setPhoto(QPixmap(800, 600));
        QVERIFY(QMetaObject::invokeMethod(
            view, "wheelZoom", Qt::DirectConnection,
            Q_ARG(qreal, 1.0), Q_ARG(qreal, 200.0), Q_ARG(qreal, 150.0)));
    }

    QTest::qWait(130);
    const qreal resumedStart = resumedView.zoomFactor();
    const qreal deceleratingStart = deceleratingView.zoomFactor();
    QVERIFY(QMetaObject::invokeMethod(
        &resumedView, "wheelZoom", Qt::DirectConnection,
        Q_ARG(qreal, 1.0), Q_ARG(qreal, 200.0), Q_ARG(qreal, 150.0)));
    QTest::qWait(48);

    const qreal resumedChange = std::log(resumedView.zoomFactor() / resumedStart);
    const qreal deceleratingChange =
        std::log(deceleratingView.zoomFactor() / deceleratingStart);
    QVERIFY(resumedChange > deceleratingChange);
}

QTEST_MAIN(PhotoViewTest)
#include "photo_view_test.moc"
