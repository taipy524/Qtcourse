#pragma once

#include <QColor>
#include <QVector>
#include <QWidget>

namespace smartpet {

struct TrendPoint
{
    double timestampMs = 0.0;
    double value = 0.0;
};

// Reusable QWidget + QPainter trend chart (no Qt Charts dependency).
class TrendChartWidget : public QWidget
{
public:
    explicit TrendChartWidget(QWidget *parent = nullptr);

    void setSeries(const QVector<TrendPoint> &points, const QString &title, const QString &unit, const QColor &color);
    void clear();
    QSize sizeHint() const override { return QSize(620, 340); }
    QSize minimumSizeHint() const override { return QSize(360, 240); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<TrendPoint> m_points;
    QString m_title;
    QString m_unit;
    QColor m_color = QColor(QStringLiteral("#2563eb"));
};

} // namespace smartpet
