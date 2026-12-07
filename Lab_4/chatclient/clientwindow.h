#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QMainWindow>

class ChatClient;
class ChatPage;
class LoginPage;

class QLabel;
class QStackedWidget;

class ClientWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ClientWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onLoginRequested(const QString &host, quint16 port, const QString &name);
    void onLoginSucceeded(const QStringList &users);
    void onLoginFailed(const QString &reason);
    void onStateChanged(int state, const QString &text);
    void onUserListChanged(const QStringList &users);
    void onMessageReceived(const QString &sender, const QString &text,
                           const QString &time, qint64 seq);
    void onPrivateReceived(const QString &sender, const QString &target,
                           const QString &text, const QString &time, qint64 seq);
    void onSystemMessage(const QString &text, const QString &time);
    void onServerError(const QString &code, const QString &text);
    void onRttMeasured(qint64 milliseconds);
    void onLeaveRequested();

private:
    void buildUi();
    void loadSettings();
    void saveSettings();
    void returnToLogin();
    void setStatusColor(const QString &colorName);

    QStackedWidget *m_stack = nullptr;
    LoginPage *m_login = nullptr;
    ChatPage *m_chat = nullptr;
    ChatClient *m_client = nullptr;

    QLabel *m_stateLabel = nullptr;
    QLabel *m_onlineLabel = nullptr;
    QLabel *m_rttLabel = nullptr;

    QString m_host;
    quint16 m_port = 0;
    bool m_reconnectNoticeShown = false;
};

#endif // CLIENTWINDOW_H
