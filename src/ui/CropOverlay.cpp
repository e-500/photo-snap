#include "CropOverlay.h"

#include <QAbstractScrollArea>
#include <QEvent>
#include <QPainter>
#include <QPen>

CropOverlay::CropOverlay(QWidget *parent)
    : QWidget(parent)
{
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(parent)) {
        m_geometrySource = scrollArea->viewport();
        setGeometry(m_geometrySource->geometry());
    } else if (parent) {
        m_geometrySource = parent;
        setGeometry(m_geometrySource->rect());
    }
    if (m_geometrySource)
        m_geometrySource->installEventFilter(this);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void CropOverlay::setAspectRatio(double ratio)
{
    m_aspectRatio = ratio > 0.0 ? ratio : 0.0;
    update();
    emit cropRectChanged();
}

void CropOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const QRect selection = cropRect();
    const QColor maskColor(0, 0, 0, 96);
    const int right = selection.right() + 1;
    const int bottom = selection.bottom() + 1;
    painter.fillRect(QRect(0, 0, width(), selection.top()), maskColor);
    painter.fillRect(QRect(0, bottom, width(), height() - bottom), maskColor);
    painter.fillRect(QRect(0, selection.top(), selection.left(), selection.height()), maskColor);
    painter.fillRect(QRect(right, selection.top(), width() - right, selection.height()), maskColor);

    painter.setPen(QPen(QColor(255, 255, 255, 230), 1));
    painter.drawRect(selection);
    painter.setPen(QPen(QColor(255, 255, 255, 160), 1));
    for (int i = 1; i < 3; ++i) {
        painter.drawLine(selection.left() + selection.width() * i / 3, selection.top(),
                         selection.left() + selection.width() * i / 3, selection.bottom());
        painter.drawLine(selection.left(), selection.top() + selection.height() * i / 3,
                         selection.right(), selection.top() + selection.height() * i / 3);
    }
}

QRect CropOverlay::cropRect() const
{
    if (width() <= 0 || height() <= 0)
        return {};

    const int maxWidth = qMax(1, qRound(width() * 0.8));
    const int maxHeight = qMax(1, qRound(height() * 0.8));
    int cropWidth = maxWidth;
    int cropHeight = maxHeight;

    if (m_aspectRatio > 0.0) {
        if (qreal(maxWidth) / maxHeight > m_aspectRatio)
            cropWidth = qMin(maxWidth, qRound(maxHeight * m_aspectRatio));
        else
            cropHeight = qMin(maxHeight, qRound(maxWidth / m_aspectRatio));
    }

    return QRect((width() - cropWidth) / 2, (height() - cropHeight) / 2,
                 cropWidth, cropHeight);
}

bool CropOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_geometrySource
        && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        const QRect bounds = m_geometrySource == parentWidget()
            ? m_geometrySource->rect()
            : m_geometrySource->geometry();
        setGeometry(bounds);
        emit cropRectChanged();
    }
    return QWidget::eventFilter(watched, event);
}
