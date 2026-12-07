#include "serverwindow.h"
#include "chatroom.h"
#include "chatserver.h"
#include "sessionlog.h"
#include "appconfig.h"
#include "chatprotocol.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_room(new ChatRoom(this))
    , m_server(new ChatServer(m_room, this))
    , m_logFile(new SessionLog(QCoreApplication::applicationDirPath() + QStringLiteral("/logs")))
{
    buildUi();

    connect(m_server, &ChatServer::logLine, this, &ServerWindow::appendLogLine);
    connect(m_room, &ChatRoom::onlineUsersChanged, this, &ServerWindow::updateUserList);
    connect(m_room, &ChatRoom::statisticsChanged, this, &ServerWindow::refreshStatistics);

    connect(m_flushTimer, &QTimer::timeout, this, &ServerWindow::flushLogs);
    connect(m_refreshTimer, &QTimer::timeout, this, &ServerWindow::refreshStatistics);
    m_flushTimer->start(150);
    m_refreshTimer->start(500);

    loadSettings();
    setRunningUi(false);
    updateUserList(QStringList());
    refreshStatistics();

    appendLogLine(QStringLiteral("[系统] 服务端界面已就绪，日志目录：%1").arg(m_logFile->directory()));
    appendLogLine(QStringLiteral("[系统] 协议版本 %1，单帧上限 %2 字节，空闲超时 %3 秒")
                      .arg(ChatProtocol::kVersion)
                      .arg(ChatDefaults::kMaxFrameBytes)
                      .arg(ChatDefaults::kIdleTimeoutMs / 1000));
}

ServerWindow::~ServerWindow()
{
    // 先销毁服务器，确保工作线程全部退出后再销毁 ChatRoom 与日志对象
    delete m_server;
    m_server = nullptr;
    delete m_logFile;
    m_logFile = nullptr;
}

void ServerWindow::buildUi()
{
    setWindowTitle(QStringLiteral("%1 - %2（%3）")
                       .arg(AppInfo::kServerTitle, AppInfo::kStudentName, AppInfo::kStudentId));
    resize(1080, 720);
    setMinimumSize(880, 560);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto *titleLabel = new QLabel(QStringLiteral("%1").arg(AppInfo::kServerTitle), central);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);

    m_stateLabel = new QLabel(central);
    m_stateLabel->setFont(titleFont);

    auto *studentLabel = new QLabel(
        QStringLiteral("开发者：%1（%2）").arg(AppInfo::kStudentName, AppInfo::kStudentId), central);
    studentLabel->setStyleSheet(QStringLiteral("color:#607d8b;"));

    auto *header = new QHBoxLayout;
    header->addWidget(titleLabel);
    header->addSpacing(12);
    header->addWidget(m_stateLabel);
    header->addStretch();
    header->addWidget(studentLabel);
    layout->addLayout(header);

    m_portSpin = new QSpinBox(central);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(ChatDefaults::kPort);
    m_portSpin->setFixedWidth(110);

    m_poolSpin = new QSpinBox(central);
    m_poolSpin->setRange(ChatDefaults::kMinPoolSize, ChatDefaults::kMaxPoolSize);
    m_poolSpin->setValue(ChatDefaults::kDefaultPoolSize);
    m_poolSpin->setFixedWidth(90);

    m_toggleButton = new QPushButton(QStringLiteral("启动服务器"), central);
    m_toggleButton->setMinimumWidth(120);

    m_disconnectButton = new QPushButton(QStringLiteral("断开全部客户端"), central);
    m_disconnectButton->setMinimumWidth(130);

    m_onlineLabel = new QLabel(central);
    m_threadLabel = new QLabel(central);
    m_statsLabel = new QLabel(central);
    m_statsLabel->setStyleSheet(QStringLiteral("color:#607d8b;"));

    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel(QStringLiteral("监听端口"), central));
    controls->addWidget(m_portSpin);
    controls->addSpacing(8);
    controls->addWidget(new QLabel(QStringLiteral("线程池上限"), central));
    controls->addWidget(m_poolSpin);
    controls->addSpacing(8);
    controls->addWidget(m_toggleButton);
    controls->addWidget(m_disconnectButton);
    controls->addStretch();
    controls->addWidget(m_onlineLabel);
    controls->addSpacing(12);
    controls->addWidget(m_threadLabel);
    controls->addSpacing(12);
    controls->addWidget(m_statsLabel);
    layout->addLayout(controls);

    m_logView = new QPlainTextEdit(central);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(6000);
    m_logView->setPlaceholderText(QStringLiteral("服务器日志"));
    QFont logFont(QStringLiteral("Microsoft YaHei UI"));
    logFont.setPointSize(9);
    m_logView->setFont(logFont);

    m_userList = new QListWidget(central);
    m_userList->setMinimumWidth(180);
    m_userList->setMaximumWidth(260);

    m_userTitle = new QLabel(QStringLiteral("在线用户（0）"), central);
    QFont sectionFont = m_userTitle->font();
    sectionFont.setBold(true);
    m_userTitle->setFont(sectionFont);

    auto *rightPanel = new QWidget(central);
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);
    rightLayout->addWidget(m_userTitle);
    rightLayout->addWidget(m_userList, 1);

    auto *splitter = new QSplitter(Qt::Horizontal, central);
    splitter->addWidget(m_logView);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 4);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    auto *clearButton = new QPushButton(QStringLiteral("清空日志"), central);
    auto *openDirButton = new QPushButton(QStringLiteral("打开日志目录"), central);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(clearButton);
    bottom->addWidget(openDirButton);
    bottom->addStretch();
    bottom->addWidget(new QLabel(
        QStringLiteral("日志文件：logs/server_yyyyMMdd.log"), central));
    layout->addLayout(bottom);

    setCentralWidget(central);

    m_flushTimer = new QTimer(this);
    m_refreshTimer = new QTimer(this);

    connect(m_toggleButton, &QPushButton::clicked, this, &ServerWindow::toggleServer);
    connect(m_disconnectButton, &QPushButton::clicked, this, &ServerWindow::disconnectAll);
    connect(clearButton, &QPushButton::clicked, this, &ServerWindow::clearLogView);
    connect(openDirButton, &QPushButton::clicked, this, &ServerWindow::openLogDirectory);

    statusBar()->showMessage(QStringLiteral("提示：启动服务器后，客户端默认连接 127.0.0.1:%1")
                                 .arg(ChatDefaults::kPort));
}

void ServerWindow::loadSettings()
{
    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Server"));
    m_portSpin->setValue(settings.value(QStringLiteral("port"), ChatDefaults::kPort).toInt());
    m_poolSpin->setValue(settings.value(QStringLiteral("poolSize"), ChatDefaults::kDefaultPoolSize).toInt());
    restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
}

void ServerWindow::saveSettings()
{
    QSettings settings(QStringLiteral("DGUT"), QStringLiteral("ChatLab4Server"));
    settings.setValue(QStringLiteral("port"), m_portSpin->value());
    settings.setValue(QStringLiteral("poolSize"), m_poolSpin->value());
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
}

void ServerWindow::toggleServer()
{
    if (m_server->isRunning())
        stopServer();
    else
        startServer();
}

void ServerWindow::startServer()
{
    QString error;
    if (!m_server->start(static_cast<quint16>(m_portSpin->value()), m_poolSpin->value(), &error)) {
        appendLogLine(QStringLiteral("[错误] %1").arg(error));
        flushLogs();
        QMessageBox::warning(this, QStringLiteral("启动失败"), error);
        return;
    }

    setRunningUi(true);
    refreshStatistics();
    saveSettings();
    statusBar()->showMessage(
        QStringLiteral("服务器已启动，监听端口 %1").arg(m_server->port()), 5000);
}

void ServerWindow::stopServer()
{
    if (!m_server->isRunning())
        return;

    m_server->stop();
    flushLogs();
    setRunningUi(false);
    refreshStatistics();
    statusBar()->showMessage(QStringLiteral("服务器已停止"), 5000);
}

void ServerWindow::disconnectAll()
{
    if (!m_server->isRunning())
        return;

    m_server->disconnectAllClients();
    flushLogs();
    refreshStatistics();
    statusBar()->showMessage(QStringLiteral("已断开全部客户端，服务器继续监听"), 5000);
}

void ServerWindow::setRunningUi(bool running)
{
    m_portSpin->setEnabled(!running);
    m_poolSpin->setEnabled(!running);
    m_toggleButton->setText(running ? QStringLiteral("停止服务器")
                                    : QStringLiteral("启动服务器"));
    m_disconnectButton->setEnabled(running);

    if (running) {
        m_stateLabel->setText(QStringLiteral("● 运行中"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#2e7d32;"));
    } else {
        m_stateLabel->setText(QStringLiteral("● 已停止"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#c62828;"));
    }
}

void ServerWindow::refreshStatistics()
{
    const QStringList users = m_room->onlineUsers();
    m_onlineLabel->setText(QStringLiteral("在线 %1 人").arg(users.size()));
    m_statsLabel->setText(QStringLiteral("会话 %1 | 消息 %2 条")
                              .arg(m_room->sessionCount())
                              .arg(m_room->messageCount()));
    m_threadLabel->setText(QStringLiteral("线程池 %1/%2")
                               .arg(m_server->activeThreadCount())
                               .arg(m_server->maxThreadCount()));
    m_userTitle->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
}

void ServerWindow::updateUserList(const QStringList &users)
{
    m_userList->clear();
    for (const QString &name : users)
        m_userList->addItem(name);
    m_userTitle->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
}

void ServerWindow::appendLogLine(const QString &text)
{
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                                  text);
    m_pendingLogs.append(line);

    if (m_pendingLogs.size() >= 500)
        flushLogs();
}

void ServerWindow::flushLogs()
{
    if (m_pendingLogs.isEmpty())
        return;

    const QString batch = m_pendingLogs.join(QLatin1Char('\n'));
    m_pendingLogs.clear();

    m_logView->appendPlainText(batch);

    for (const QString &line : batch.split(QLatin1Char('\n')))
        m_logFile->write(line);
    m_logFile->flush();
}

void ServerWindow::clearLogView()
{
    m_logView->clear();
    statusBar()->showMessage(QStringLiteral("界面日志已清空（日志文件保留）"), 3000);
}

void ServerWindow::openLogDirectory()
{
    const QString dir = m_logFile->directory();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    if (m_server->isRunning())
        stopServer();

    flushLogs();
    saveSettings();
    event->accept();
}
