#include "trend_chart_widget.h"

#include <QDateTime>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace smartpet {

TrendChartWidget::TrendChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void TrendChartWidget::setSeries(const QVector<TrendPoint> &points, const QString &title, const QString &unit, const QColor &color)
{
    m_points = points;
    m_title = title;
    m_unit = unit;
    m_color = color;
    update();
}

void TrendChartWidget::clear()
{
    m_points.clear();
    update();
}

static QString formatY(double value, double span)
{
    if (span < 2.0)
        return QString::number(value, 'f', 2);
    if (span < 20.0)
        return QString::number(value, 'f', 1);
    return QString::number(value, 'f', 0);
}

void TrendChartWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), Qt::white);

    const QRectF full = rect();
    const QRectF plot(72.0, 52.0, qMax(10.0, full.width() - 96.0), qMax(10.0, full.height() - 102.0));

    QFont titleFont = painter.font();
    titleFont.setPointSize(11);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor(QStringLiteral("#0f172a")));
    painter.drawText(QRectF(16, 10, full.width() - 32, 26), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    QFont smallFont = painter.font();
    smallFont.setPointSize(8);
    smallFont.setBold(false);
    painter.setFont(smallFont);
    painter.setPen(QColor(QStringLiteral("#64748b")));
    painter.drawText(QRectF(16, 10, full.width() - 32, 26), Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("%1 点 · 单位 %2").arg(m_points.size()).arg(m_unit));

    // Axes and grid.
    painter.setPen(QPen(QColor(QStringLiteral("#cbd5e1")), 1.0));
    painter.drawLine(plot.bottomLeft(), plot.bottomRight());
    painter.drawLine(plot.bottomLeft(), plot.topLeft());

    if (m_points.isEmpty()) {
        painter.setPen(QColor(QStringLiteral("#94a3b8")));
        QFont emptyFont = painter.font();
        emptyFont.setPointSize(11);
        painter.setFont(emptyFont);
        painter.drawText(plot, Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    double minX = m_points.first().timestampMs;
    double maxX = m_points.first().timestampMs;
    double minY = m_points.first().value;
    double maxY = m_points.first().value;
    for (const TrendPoint &point : m_points) {
        minX = qMin(minX, point.timestampMs);
        maxX = qMax(maxX, point.timestampMs);
        minY = qMin(minY, point.value);
        maxY = qMax(maxY, point.value);
    }
    if (maxX - minX < 1.0) {
        minX -= 1000.0;
        maxX += 1000.0;
    }
    double ySpan = maxY - minY;
    if (ySpan < 1e-9) {
        const double padding = qMax(1.0, qAbs(maxY) * 0.1);
        minY -= padding;
        maxY += padding;
        ySpan = maxY - minY;
    } else {
        minY -= ySpan * 0.12;
        maxY += ySpan * 0.12;
        ySpan = maxY - minY;
    }

    auto mapX = [&](double x) { return plot.left() + (x - minX) / (maxX - minX) * plot.width(); };
    auto mapY = [&](double y) { return plot.bottom() - (y - minY) / ySpan * plot.height(); };

    const int yTicks = 5;
    for (int i = 0; i <= yTicks; ++i) {
        const double ratio = static_cast<double>(i) / yTicks;
        const double value = minY + ySpan * ratio;
        const double y = plot.bottom() - plot.height() * ratio;
        painter.setPen(QPen(QColor(QStringLiteral("#e2e8f0")), 1.0, i == 0 ? Qt::SolidLine : Qt::DotLine));
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        painter.setPen(QColor(QStringLiteral("#475569")));
        painter.drawText(QRectF(4, y - 9, plot.left() - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
                         formatY(value, ySpan));
    }

    const int xTicks = 5;
    const double spanMs = maxX - minX;
    QString xFormat = QStringLiteral("HH:mm:ss");
    if (spanMs > 2.0 * 24 * 3600 * 1000.0)
        xFormat = QStringLiteral("MM-dd");
    else if (spanMs > 2.0 * 3600 * 1000.0)
        xFormat = QStringLiteral("MM-dd HH:mm");
    else if (spanMs > 10.0 * 60 * 1000.0)
        xFormat = QStringLiteral("HH:mm");
    for (int i = 0; i <= xTicks; ++i) {
        const double ratio = static_cast<double>(i) / xTicks;
        const double xValue = minX + spanMs * ratio;
        const double x = plot.left() + plot.width() * ratio;
        painter.setPen(QColor(QStringLiteral("#475569")));
        const QString label = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(xValue)).toLocalTime().toString(xFormat);
        painter.drawText(QRectF(x - 55, plot.bottom() + 8, 110, 20), Qt::AlignHCenter | Qt::AlignTop, label);
    }

    // Line + translucent area.
    QPainterPath linePath;
    linePath.moveTo(mapX(m_points.first().timestampMs), mapY(m_points.first().value));
    for (int i = 1; i < m_points.size(); ++i)
        linePath.lineTo(mapX(m_points.at(i).timestampMs), mapY(m_points.at(i).value));

    if (m_points.size() > 1) {
        QPainterPath areaPath = linePath;
        areaPath.lineTo(mapX(m_points.last().timestampMs), plot.bottom());
        areaPath.lineTo(mapX(m_points.first().timestampMs), plot.bottom());
        areaPath.closeSubpath();
        QLinearGradient gradient(0, plot.top(), 0, plot.bottom());
        QColor topColor = m_color;
        topColor.setAlpha(60);
        QColor bottomColor = m_color;
        bottomColor.setAlpha(5);
        gradient.setColorAt(0.0, topColor);
        gradient.setColorAt(1.0, bottomColor);
        painter.fillPath(areaPath, gradient);
    }

    painter.setClipRect(plot.adjusted(-2, -2, 2, 2));
    painter.setPen(QPen(m_color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(linePath);
    if (m_points.size() <= 2) {
        painter.setBrush(m_color);
        for (const TrendPoint &point : m_points)
            painter.drawEllipse(QPointF(mapX(point.timestampMs), mapY(point.value)), 3.2, 3.2);
    }
    painter.setClipping(false);
}

} // namespace smartpet
