#pragma once

#include <QWidget>

class CropOverlay final : public QWidget
{
    Q_OBJECT

public:
    explicit CropOverlay(QWidget *parent = nullptr);

    void setAspectRatio(double ratio);
    QRect cropRect() const;

signals:
    void cropRectChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QWidget *m_geometrySource = nullptr;
    double m_aspectRatio = 1.0;
};
