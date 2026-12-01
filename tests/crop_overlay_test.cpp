#include "ui/CropOverlay.h"
#include "photoview.h"

#include <QApplication>
#include <QPalette>
#include <QPixmap>
#include <QScrollBar>
#include <QtTest>

class CropOverlayTest final : public QObject
{
    Q_OBJECT

private slots:
    void cropInteriorShowsUnderlyingContent();
    void cropFrameIsFixedAndSquare();
    void cropFrameUsesAspectRatioPresets();
    void cropFrameSupportsPortraitPresets();
    void cropFrameTracksParentResize();
    void cropFrameMapsWithinThePhoto();
    void cropFitCentersPhotoOnSquareFrameAfterScrollbarsAppear();
    void panningCanAlignImageEdgeWithCropEdge();
    void panningCanAlignTopAndBottomImageEdgesWithCropEdges();
    void cropZoomAndPanUseNormalViewBehavior();
};

void CropOverlayTest::cropInteriorShowsUnderlyingContent()
{
    QWidget background;
    background.resize(300, 240);
    background.setAutoFillBackground(true);
    QPalette palette = background.palette();
    const QColor backgroundColor(20, 120, 200);
    palette.setColor(QPalette::Window, backgroundColor);
    background.setPalette(palette);

    CropOverlay overlay(&background);
    overlay.setGeometry(background.rect());
    overlay.show();
    background.show();
    QApplication::processEvents();

    const QImage rendered = background.grab().toImage();
    QCOMPARE(rendered.pixelColor(60, 60), backgroundColor);
    QVERIFY(rendered.pixelColor(5, 5) != backgroundColor);
}

void CropOverlayTest::cropFrameIsFixedAndSquare()
{
    CropOverlay overlay;
    overlay.resize(300, 240);

    const QRect crop = overlay.cropRect();

    QCOMPARE(crop.size(), QSize(192, 192));
    QCOMPARE(crop.center(), QPoint(149, 119));
    QVERIFY(overlay.testAttribute(Qt::WA_TransparentForMouseEvents));
}

void CropOverlayTest::cropFrameUsesAspectRatioPresets()
{
    CropOverlay overlay;
    overlay.resize(300, 240);

    overlay.setAspectRatio(16.0 / 9.0);
    QCOMPARE(overlay.cropRect().size(), QSize(240, 135));

    overlay.setAspectRatio(4.0 / 3.0);
    QCOMPARE(overlay.cropRect().size(), QSize(240, 180));

    overlay.setAspectRatio(0.0);
    QCOMPARE(overlay.cropRect().size(), QSize(240, 192));
}

void CropOverlayTest::cropFrameSupportsPortraitPresets()
{
    CropOverlay overlay;
    overlay.resize(300, 240);

    overlay.setAspectRatio(3.0 / 4.0);
    QCOMPARE(overlay.cropRect().size(), QSize(144, 192));

    overlay.setAspectRatio(2.0 / 3.0);
    QCOMPARE(overlay.cropRect().size(), QSize(128, 192));

    overlay.setAspectRatio(9.0 / 16.0);
    QCOMPARE(overlay.cropRect().size(), QSize(108, 192));
}

void CropOverlayTest::cropFrameTracksParentResize()
{
    QWidget parent;
    parent.resize(300, 240);
    CropOverlay overlay(&parent);
    overlay.setGeometry(parent.rect());
    parent.show();
    QApplication::processEvents();

    parent.resize(500, 360);
    QApplication::processEvents();

    QCOMPARE(overlay.geometry(), parent.rect());
    const QRect crop = overlay.cropRect();
    QCOMPARE(crop.size(), QSize(288, 288));
    QCOMPARE(crop.center(), QPoint(249, 179));
}

void CropOverlayTest::cropFrameMapsWithinThePhoto()
{
    PhotoView view;
    view.resize(300, 240);
    view.show();
    QApplication::processEvents();

    CropOverlay overlay(&view);
    overlay.setGeometry(view.viewport()->geometry());
    connect(&overlay, &CropOverlay::cropRectChanged, &view, [&] {
        if (overlay.isVisible()) {
            const QRect cropRect = overlay.cropRect();
            view.setCropViewportRect(
                QRect(overlay.mapTo(view.viewport(), cropRect.topLeft()), cropRect.size()));
        }
    });
    const QPixmap photo(400, 200);
    view.setPhoto(photo);
    overlay.show();
    const QRect cropRectBeforeFit = overlay.cropRect();
    view.setCropViewportRect(
        QRect(overlay.mapTo(view.viewport(), cropRectBeforeFit.topLeft()),
              cropRectBeforeFit.size()));
    const QRect stabilizedCropRect = overlay.cropRect();
    view.fitPhotoToRect(
        QRect(overlay.mapTo(view.viewport(), stabilizedCropRect.topLeft()),
              stabilizedCropRect.size()));
    QApplication::processEvents();

    const QRect cropRect = overlay.cropRect();
    const QPoint cropTopLeft = overlay.mapTo(view.viewport(), cropRect.topLeft());
    const QRectF cropViewportRect(QPointF(cropTopLeft), QSizeF(cropRect.size()));
    const QRectF mappedCrop = view.viewportTransform().inverted().mapRect(cropViewportRect);
    const QRectF imageRect(QPointF(0.0, 0.0), QSizeF(photo.size()));

    QVERIFY(imageRect.contains(mappedCrop));
    QVERIFY(qAbs(mappedCrop.width() - mappedCrop.height()) < 0.0001);
}

void CropOverlayTest::cropFitCentersPhotoOnSquareFrameAfterScrollbarsAppear()
{
    PhotoView view;
    view.resize(1032, 655);
    view.show();
    QApplication::processEvents();

    CropOverlay overlay(&view);
    overlay.setGeometry(view.viewport()->geometry());
    connect(&overlay, &CropOverlay::cropRectChanged, &view, [&] {
        if (overlay.isVisible()) {
            const QRect rect = overlay.cropRect();
            view.setCropViewportRect(
                QRect(overlay.mapTo(view.viewport(), rect.topLeft()), rect.size()));
        }
    });
    const QPixmap photo(1920, 1080);
    view.setPhoto(photo);
    overlay.show();
    view.setCropViewportRect(
        QRect(overlay.mapTo(view.viewport(), overlay.cropRect().topLeft()),
              overlay.cropRect().size()));
    const QRect cropRect = overlay.cropRect();
    view.fitPhotoToRect(
        QRect(overlay.mapTo(view.viewport(), cropRect.topLeft()), cropRect.size()));
    QApplication::processEvents();

    const QRect actualCrop = overlay.cropRect();
    const QRect cropViewportRect(
        overlay.mapTo(view.viewport(), actualCrop.topLeft()), actualCrop.size());
    const QRectF imageInViewport = view.viewportTransform().mapRect(
        QRectF(QPointF(0.0, 0.0), QSizeF(photo.size())));
    QVERIFY(qAbs(imageInViewport.top() - cropViewportRect.top()) < 1.1);
    QVERIFY(qAbs(imageInViewport.bottom() - cropViewportRect.bottom()) < 1.1);
}

void CropOverlayTest::cropZoomAndPanUseNormalViewBehavior()
{
    PhotoView view;
    view.resize(100, 100);
    view.setPhoto(QPixmap(400, 200));
    view.fitPhotoToRect(QRect(0, 0, 100, 100));

    const qreal squareFitZoom = view.zoomFactor();
    QCOMPARE(squareFitZoom, qreal(0.5));

    view.zoomIn();
    QCOMPARE(view.zoomFactor(), squareFitZoom * 1.25);

    view.zoomOut();
    QCOMPARE(view.zoomFactor(), squareFitZoom);

    QCOMPARE(view.dragMode(), QGraphicsView::ScrollHandDrag);

    view.show();
    CropOverlay overlay(&view);
    overlay.setGeometry(view.viewport()->geometry());
    overlay.show();
    overlay.raise();
    QApplication::processEvents();
    QCOMPARE(overlay.geometry(), view.viewport()->geometry());

    const QPoint viewportCenter = view.viewport()->rect().center();
    const QPointF scenePositionBeforeDrag = view.mapToScene(viewportCenter);
    const QPoint cropFramePositionBeforeDrag =
        overlay.mapToGlobal(overlay.cropRect().topLeft());
    QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, viewportCenter);
    QTest::mouseMove(view.viewport(), viewportCenter + QPoint(20, 0));
    QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier,
                        viewportCenter + QPoint(20, 0));
    QVERIFY(view.mapToScene(viewportCenter) != scenePositionBeforeDrag);
    QCOMPARE(overlay.mapToGlobal(overlay.cropRect().topLeft()), cropFramePositionBeforeDrag);
    QCOMPARE(overlay.geometry(), view.viewport()->geometry());
}

void CropOverlayTest::panningCanAlignImageEdgeWithCropEdge()
{
    PhotoView view;
    view.resize(300, 240);
    view.show();
    QApplication::processEvents();

    CropOverlay overlay(&view);
    overlay.setGeometry(view.viewport()->geometry());
    overlay.show();

    const QPixmap photo(400, 200);
    view.setPhoto(photo);
    const QRect cropRect = overlay.cropRect();
    const QRect cropViewportRect(
        overlay.mapTo(view.viewport(), cropRect.topLeft()), cropRect.size());
    view.fitPhotoToRect(cropViewportRect);
    QApplication::processEvents();

    const QRectF imageInViewport = view.viewportTransform().mapRect(
        QRectF(QPointF(0.0, 0.0), QSizeF(photo.size())));
    QVERIFY(imageInViewport.right() > cropViewportRect.x() + cropViewportRect.width());

    view.horizontalScrollBar()->setValue(view.horizontalScrollBar()->maximum());

    const QRectF pannedImageInViewport = view.viewportTransform().mapRect(
        QRectF(QPointF(0.0, 0.0), QSizeF(photo.size())));
    const qreal cropRight = cropViewportRect.x() + cropViewportRect.width();
    QVERIFY(qAbs(pannedImageInViewport.right() - cropRight) < 1.0);
}

void CropOverlayTest::panningCanAlignTopAndBottomImageEdgesWithCropEdges()
{
    PhotoView view;
    view.resize(300, 240);
    view.show();
    QApplication::processEvents();

    CropOverlay overlay(&view);
    overlay.setGeometry(view.viewport()->geometry());
    connect(&overlay, &CropOverlay::cropRectChanged, &view, [&] {
        if (overlay.isVisible()) {
            const QRect cropRect = overlay.cropRect();
            view.setCropViewportRect(
                QRect(overlay.mapTo(view.viewport(), cropRect.topLeft()), cropRect.size()));
        }
    });

    const QPixmap photo(400, 400);
    view.setPhoto(photo);
    overlay.show();
    const QRect cropBeforeFit = overlay.cropRect();
    view.fitPhotoToRect(
        QRect(overlay.mapTo(view.viewport(), cropBeforeFit.topLeft()),
              cropBeforeFit.size()));
    view.zoomIn();
    QApplication::processEvents();

    auto cropRectInViewport = [&] {
        const QRect cropRect = overlay.cropRect();
        return QRect(overlay.mapTo(view.viewport(), cropRect.topLeft()), cropRect.size());
    };
    auto imageRectInViewport = [&] {
        return view.viewportTransform().mapRect(
            QRectF(QPointF(0.0, 0.0), QSizeF(photo.size())));
    };

    const QPoint dragStart = view.viewport()->rect().center();
    QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, dragStart);
    QTest::mouseMove(view.viewport(), dragStart + QPoint(0, 80));
    QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier,
                        dragStart + QPoint(0, 80));
    QApplication::processEvents();
    const QRect cropAtTop = cropRectInViewport();
    QVERIFY(qAbs(imageRectInViewport().top() - cropAtTop.top()) < 1.0);

    const QPoint secondDragStart = view.viewport()->rect().center();
    QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, secondDragStart);
    QTest::mouseMove(view.viewport(), secondDragStart - QPoint(0, 120));
    QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier,
                        secondDragStart - QPoint(0, 120));
    QApplication::processEvents();
    const QRect cropAtBottom = cropRectInViewport();
    const qreal cropBottom = cropAtBottom.y() + cropAtBottom.height();
    QVERIFY(qAbs(imageRectInViewport().bottom() - cropBottom) < 1.0);
}

QTEST_MAIN(CropOverlayTest)
#include "crop_overlay_test.moc"
