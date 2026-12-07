#include "loginpage.h"
#include "appconfig.h"
#include "chatprotocol.h"

#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

LoginPage::LoginPage(QWidget *parent)
    : QWidget(parent)
{
    setStyleSheet(QStringLiteral("LoginPage { background:#eef2f5; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QLabel(
        QStringLiteral("%1的聊天室（%2）").arg(AppInfo::kStudentName, AppInfo::kStudentId), this);
    header->setStyleSheet(QStringLiteral(
        "background:#1abc9c; color:white; padding:16px 24px; font-size:24px; font-weight:bold;"));
    root->addWidget(header);

    auto *body = new QVBoxLayout;
    body->setContentsMargins(24, 24, 24, 24);
    body->addStretch();

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("loginCard"));
    card->setStyleSheet(QStringLiteral(
        "#loginCard { background:white; border:1px solid #d5dde3; border-radius:12px; }"));
    card->setMaximumWidth(460);
    card->setMinimumWidth(380);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(28, 24, 28, 24);
    cardLayout->setSpacing(10);

    auto *subtitle = new QLabel(QStringLiteral("实验四 · 多线程多用户聊天室"), card);
    subtitle->setAlignment(Qt::AlignCenter);
    subtitle->setStyleSheet(QStringLiteral("color:#546e7a; font-size:13px;"));
    cardLayout->addWidget(subtitle);

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(12);

    m_hostEdit = new QLineEdit(card);
    m_hostEdit->setPlaceholderText(QStringLiteral("例如 127.0.0.1"));
    m_hostEdit->setText(QStringLiteral("127.0.0.1"));

    m_portSpin = new QSpinBox(card);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(ChatDefaults::kPort);

    m_nameEdit = new QLineEdit(card);
    m_nameEdit->setPlaceholderText(QStringLiteral("1-16 个中英文、数字、下划线"));
    m_nameEdit->setMaxLength(ChatDefaults::kMaxNameLength);

    form->addRow(QStringLiteral("服务器 IP："), m_hostEdit);
    form->addRow(QStringLiteral("端口："), m_portSpin);
    form->addRow(QStringLiteral("昵称："), m_nameEdit);
    cardLayout->addLayout(form);

    m_loginButton = new QPushButton(QStringLiteral("登录聊天室"), card);
    m_loginButton->setMinimumHeight(38);
    m_loginButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#1abc9c; color:white; border:none; border-radius:6px; font-weight:bold; }"
        "QPushButton:hover { background:#16a085; }"
        "QPushButton:disabled { background:#b0bec5; }"));
    cardLayout->addWidget(m_loginButton);

    m_statusLabel = new QLabel(card);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setMinimumHeight(36);
    m_statusLabel->setStyleSheet(QStringLiteral("color:#c62828;"));
    cardLayout->addWidget(m_statusLabel);

    auto *center = new QHBoxLayout;
    center->addStretch();
    center->addWidget(card);
    center->addStretch();
    body->addLayout(center);
    body->addStretch();

    auto *footer = new QLabel(
        QStringLiteral("开发者：%1（%2）").arg(AppInfo::kStudentName, AppInfo::kStudentId), this);
    footer->setAlignment(Qt::AlignCenter);
    footer->setStyleSheet(QStringLiteral("color:#78909c; padding:8px;"));
    body->addWidget(footer);

    root->addLayout(body, 1);

    connect(m_loginButton, &QPushButton::clicked, this, &LoginPage::submit);
    connect(m_nameEdit, &QLineEdit::returnPressed, this, &LoginPage::submit);
    connect(m_hostEdit, &QLineEdit::returnPressed, this, &LoginPage::submit);

    loadSettings();
}

void LoginPage::setBusy(bool busy)
{
    m_hostEdit->setEnabled(!busy);
    m_portSpin->setEnabled(!busy);
    m_nameEdit->setEnabled(!busy);
    m_loginButton->setEnabled(!busy);
    m_loginButton->setText(busy ? QStringLiteral("正在连接...")
                                : QStringLiteral("登录聊天室"));
}

void LoginPage::showError(const QString &message)
{
    m_statusLabel->setStyleSheet(QStringLiteral("color:#c62828;"));
    m_statusLabel->setText(message);
}

void LoginPage::clearError()
{
    m_statusLabel->clear();
}

void LoginPage::submit()
{
    clearError();

    const QString host = m_hostEdit->text().trimmed();
    if (host.isEmpty()) {
        showError(QStringLiteral("请填写服务器 IP 或主机名"));
        return;
    }

    const QString name = ChatProtocol::normalizedName(m_nameEdit->text());
    QString error;
    if (!ChatProtocol::isValidName(name, &error)) {
        showError(error);
        m_nameEdit->setFocus();
        return;
    }

    emit loginRequested(host, static_cast<quint16>(m_portSpin->value()), name);
}

void LoginPage::loadSettings()
{
    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Client"));
    m_hostEdit->setText(settings.value(QStringLiteral("host"), QStringLiteral("127.0.0.1")).toString());
    m_portSpin->setValue(settings.value(QStringLiteral("port"), ChatDefaults::kPort).toInt());
    m_nameEdit->setText(settings.value(QStringLiteral("name")).toString());
}
