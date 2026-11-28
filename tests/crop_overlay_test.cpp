#include "ui/CropOverlay.h"

#include <QApplication>
#include <QPalette>
#include <QtTest>

class CropOverlayTest final : public QObject
{
    Q_OBJECT

private slots:
    void cropInteriorShowsUnderlyingContent();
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

QTEST_MAIN(CropOverlayTest)
#include "crop_overlay_test.moc"
