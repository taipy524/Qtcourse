#include "value_card.h"

#include <QLabel>
#include <QVBoxLayout>

namespace smartpet {

ValueCard::ValueCard(const QString &title, const QString &unit, const QString &accentColor, QWidget *parent)
    : QFrame(parent)
    , m_unit(unit)
{
    setObjectName(QStringLiteral("valueCard"));
    setMinimumHeight(118);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 10);
    layout->setSpacing(2);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setObjectName(QStringLiteral("cardTitle"));
    m_valueLabel = new QLabel(QStringLiteral("--"), this);
    m_valueLabel->setObjectName(QStringLiteral("cardValue"));
    m_valueLabel->setStyleSheet(QStringLiteral("color: %1;").arg(accentColor));
    m_captionLabel = new QLabel(QStringLiteral("暂无实时数据"), this);
    m_captionLabel->setObjectName(QStringLiteral("cardStatus"));
    m_captionLabel->setWordWrap(true);

    layout->addWidget(m_titleLabel);
    layout->addWidget(m_valueLabel);
    layout->addWidget(m_captionLabel);
    layout->addStretch();
}

void ValueCard::setValue(double value, int decimals, const QString &caption)
{
    m_valueLabel->setText(QStringLiteral("%1 %2").arg(value, 0, 'f', decimals).arg(m_unit));
    m_captionLabel->setText(caption);
}

void ValueCard::setUnavailable(const QString &caption)
{
    m_valueLabel->setText(QStringLiteral("-- %1").arg(m_unit));
    m_captionLabel->setText(caption);
}

} // namespace smartpet
