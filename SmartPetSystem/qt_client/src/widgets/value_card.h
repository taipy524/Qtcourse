#pragma once

#include <QFrame>

class QLabel;

namespace smartpet {

class ValueCard : public QFrame
{
public:
    ValueCard(const QString &title, const QString &unit, const QString &accentColor, QWidget *parent = nullptr);
    void setValue(double value, int decimals, const QString &caption);
    void setUnavailable(const QString &caption);

private:
    QLabel *m_valueLabel = nullptr;
    QLabel *m_captionLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QString m_unit;
};

} // namespace smartpet
