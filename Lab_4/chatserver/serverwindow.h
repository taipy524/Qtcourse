#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QMainWindow>
#include <QStringList>

class ChatRoom;
class ChatServer;
class SessionLog;

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTimer;

class ServerWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void toggleServer();
    void refreshStatistics();
    void flushLogs();
    void clearLogView();
    void openLogDirectory();
    void disconnectAll();

private:
    void buildUi();
    void loadSettings();
    void saveSettings();
    void startServer();
    void stopServer();
    void setRunningUi(bool running);
    void appendLogLine(const QString &text);
    void updateUserList(const QStringList &users);

    ChatRoom *m_room;
    ChatServer *m_server;
    SessionLog *m_logFile;

    QSpinBox *m_portSpin = nullptr;
    QSpinBox *m_poolSpin = nullptr;
    QPushButton *m_toggleButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QLabel *m_stateLabel = nullptr;
    QLabel *m_onlineLabel = nullptr;
    QLabel *m_threadLabel = nullptr;
    QLabel *m_statsLabel = nullptr;
    QLabel *m_userTitle = nullptr;
    QPlainTextEdit *m_logView = nullptr;
    QListWidget *m_userList = nullptr;
    QTimer *m_flushTimer = nullptr;
    QTimer *m_refreshTimer = nullptr;

    QStringList m_pendingLogs;
};

#endif // SERVERWINDOW_H
