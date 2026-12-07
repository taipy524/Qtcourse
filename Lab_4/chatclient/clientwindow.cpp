#include "clientwindow.h"
#include "chatclient.h"
#include "chatpage.h"
#include "loginpage.h"
#include "appconfig.h"
#include "chatprotocol.h"

#include <QCloseEvent>
#include <QLabel>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>

ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_client(new ChatClient(this))
{
    buildUi();

    connect(m_login, &LoginPage::loginRequested, this, &ClientWindow::onLoginRequested);
    connect(m_chat, &ChatPage::messageSubmitted, m_client, &ChatClient::sendMessage);
    connect(m_chat, &ChatPage::privateSubmitted, m_client, &ChatClient::sendPrivateMessage);
    connect(m_chat, &ChatPage::leaveRequested, this, &ClientWindow::onLeaveRequested);

    connect(m_client, &ChatClient::loginSucceeded, this, &ClientWindow::onLoginSucceeded);
    connect(m_client, &ChatClient::loginFailed, this, &ClientWindow::onLoginFailed);
    connect(m_client, &ChatClient::stateChanged, this, &ClientWindow::onStateChanged);
    connect(m_client, &ChatClient::userListChanged, this, &ClientWindow::onUserListChanged);
    connect(m_client, &ChatClient::messageReceived, this, &ClientWindow::onMessageReceived);
    connect(m_client, &ChatClient::privateReceived, this, &ClientWindow::onPrivateReceived);
    connect(m_client, &ChatClient::systemMessage, this, &ClientWindow::onSystemMessage);
    connect(m_client, &ChatClient::serverError, this, &ClientWindow::onServerError);
    connect(m_client, &ChatClient::rttMeasured, this, &ClientWindow::onRttMeasured);

    loadSettings();
    setStatusColor(QStringLiteral("#607d8b"));
    statusBar()->showMessage(QStringLiteral("请输入服务器地址与昵称后登录"), 5000);
}

void ClientWindow::buildUi()
{
    setWindowTitle(QStringLiteral("%1 - %2（%3）")
                       .arg(AppInfo::kClientTitle, AppInfo::kStudentName, AppInfo::kStudentId));
    resize(900, 640);
    setMinimumSize(760, 520);

    m_stack = new QStackedWidget(this);

    m_login = new LoginPage(this);
    m_chat = new ChatPage(this);
    m_stack->addWidget(m_login);
    m_stack->addWidget(m_chat);
    m_stack->setCurrentWidget(m_login);
    setCentralWidget(m_stack);

    m_stateLabel = new QLabel(QStringLiteral("未连接"), this);
    m_onlineLabel = new QLabel(QStringLiteral("在线 0 人"), this);
    m_rttLabel = new QLabel(QStringLiteral("延迟 -"), this);
    auto *studentLabel = new QLabel(
        QStringLiteral("学号 %1 | %2").arg(AppInfo::kStudentId, AppInfo::kStudentName), this);
    studentLabel->setStyleSheet(QStringLiteral("color:#607d8b;"));

    statusBar()->addWidget(m_stateLabel, 1);
    statusBar()->addPermanentWidget(m_onlineLabel);
    statusBar()->addPermanentWidget(m_rttLabel);
    statusBar()->addPermanentWidget(studentLabel);
}

void ClientWindow::loadSettings()
{
    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Client"));
    restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
}

void ClientWindow::saveSettings()
{
    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Client"));
    settings.setValue(QStringLiteral("host"), m_host);
    settings.setValue(QStringLiteral("port"), m_port);
    settings.setValue(QStringLiteral("name"), m_client->userName());
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
}

void ClientWindow::onLoginRequested(const QString &host, quint16 port, const QString &name)
{
    m_host = host;
    m_port = port;
    m_reconnectNoticeShown = false;

    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Client"));
    settings.setValue(QStringLiteral("host"), host);
    settings.setValue(QStringLiteral("port"), port);
    settings.setValue(QStringLiteral("name"), name);

    m_login->clearError();
    m_login->setBusy(true);
    m_client->connectToServer(host, port, name);
}

void ClientWindow::onLoginSucceeded(const QStringList &users)
{
    const bool reconnected = (m_stack->currentWidget() == m_chat);

    m_login->setBusy(false);
    m_login->clearError();
    m_reconnectNoticeShown = false;

    m_chat->setSelfName(m_client->userName());
    if (!reconnected)
        m_chat->clearMessages();
    m_chat->setUserList(users);
    m_chat->appendSystem(
        reconnected
            ? QStringLiteral("已重新连接到服务器 %1:%2，当前在线 %3 人")
                  .arg(m_host)
                  .arg(m_port)
                  .arg(users.size())
            : QStringLiteral("已连接服务器 %1:%2，当前在线 %3 人")
                  .arg(m_host)
                  .arg(m_port)
                  .arg(users.size()),
        ChatProtocol::timeString());

    m_stack->setCurrentWidget(m_chat);
    m_chat->setInputFocus();

    setWindowTitle(QStringLiteral("%1的聊天室（%2） - %3")
                       .arg(AppInfo::kStudentName, AppInfo::kStudentId, m_client->userName()));
}

void ClientWindow::onLoginFailed(const QString &reason)
{
    m_login->setBusy(false);
    m_login->showError(reason);
    setStatusColor(QStringLiteral("#c62828"));
    m_stateLabel->setText(QStringLiteral("登录失败"));
    statusBar()->showMessage(reason, 8000);

    if (m_stack->currentWidget() == m_chat)
        returnToLogin();

    m_login->setBusy(false);
}

void ClientWindow::onStateChanged(int state, const QString &text)
{
    switch (static_cast<ChatClient::State>(state)) {
    case ChatClient::Online:
        setStatusColor(QStringLiteral("#2e7d32"));
        break;
    case ChatClient::Reconnecting:
        setStatusColor(QStringLiteral("#ef6c00"));
        break;
    case ChatClient::Connecting:
        setStatusColor(QStringLiteral("#1565c0"));
        break;
    case ChatClient::Disconnected:
    default:
        setStatusColor(QStringLiteral("#c62828"));
        break;
    }

    m_stateLabel->setText(text);

    if (static_cast<ChatClient::State>(state) == ChatClient::Reconnecting
        && m_stack->currentWidget() == m_chat) {
        if (!m_reconnectNoticeShown) {
            m_reconnectNoticeShown = true;
            m_chat->appendSystem(text, ChatProtocol::timeString());
        }
    }
}

void ClientWindow::onUserListChanged(const QStringList &users)
{
    m_chat->setUserList(users);
    m_onlineLabel->setText(QStringLiteral("在线 %1 人").arg(users.size()));
}

void ClientWindow::onMessageReceived(const QString &sender, const QString &text,
                                     const QString &time, qint64 seq)
{
    Q_UNUSED(seq)
    m_chat->appendMessage(sender, text, time);
}

void ClientWindow::onPrivateReceived(const QString &sender, const QString &target,
                                     const QString &text, const QString &time, qint64 seq)
{
    Q_UNUSED(seq)
    m_chat->appendPrivate(sender, target, text, time);
}

void ClientWindow::onSystemMessage(const QString &text, const QString &time)
{
    if (m_stack->currentWidget() == m_chat)
        m_chat->appendSystem(text, time);
    statusBar()->showMessage(text, 4000);
}

void ClientWindow::onServerError(const QString &code, const QString &text)
{
    Q_UNUSED(code)
    if (m_stack->currentWidget() == m_chat)
        m_chat->appendSystem(QStringLiteral("服务器提示：%1").arg(text), ChatProtocol::timeString());
    statusBar()->showMessage(text, 6000);
}

void ClientWindow::onRttMeasured(qint64 milliseconds)
{
    m_rttLabel->setText(QStringLiteral("延迟 %1 ms").arg(milliseconds));
}

void ClientWindow::onLeaveRequested()
{
    m_client->disconnectFromServer(true);
    returnToLogin();
    statusBar()->showMessage(QStringLiteral("已退出聊天室"), 4000);
}

void ClientWindow::returnToLogin()
{
    m_chat->clearPrivateTarget();
    m_chat->clearMessages();
    m_stack->setCurrentWidget(m_login);
    m_login->setBusy(false);
    m_onlineLabel->setText(QStringLiteral("在线 0 人"));
    m_rttLabel->setText(QStringLiteral("延迟 -"));
    setStatusColor(QStringLiteral("#607d8b"));
    m_stateLabel->setText(QStringLiteral("未连接"));
    setWindowTitle(QStringLiteral("%1 - %2（%3）")
                       .arg(AppInfo::kClientTitle, AppInfo::kStudentName, AppInfo::kStudentId));
}

void ClientWindow::setStatusColor(const QString &colorName)
{
    m_stateLabel->setStyleSheet(QStringLiteral("color:%1; font-weight:bold;").arg(colorName));
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    m_client->disconnectFromServer(true);
    event->accept();
}
