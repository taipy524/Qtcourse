#ifndef CHATPAGE_H
#define CHATPAGE_H

#include <QStringList>
#include <QWidget>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;

class ChatPage : public QWidget
{
    Q_OBJECT

public:
    explicit ChatPage(QWidget *parent = nullptr);

    void setSelfName(const QString &name);
    void setUserList(const QStringList &users);
    void setOnlineCount(int count);

    void appendSystem(const QString &text, const QString &time);
    void appendMessage(const QString &sender, const QString &text, const QString &time);
    void appendPrivate(const QString &sender, const QString &target,
                       const QString &text, const QString &time);
    void clearMessages();
    void clearPrivateTarget();
    void setInputFocus();

signals:
    void messageSubmitted(const QString &text);
    void privateSubmitted(const QString &target, const QString &text);
    void leaveRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void sendCurrentInput();
    void onUserDoubleClicked(QListWidgetItem *item);
    void onClearPrivateClicked();

private:
    void updatePrivateLabel();
    void appendHtml(const QString &html);

    QString m_selfName;
    QString m_privateTarget;

    QTextBrowser *m_view = nullptr;
    QListWidget *m_userList = nullptr;
    QLabel *m_userTitle = nullptr;
    QLabel *m_privateLabel = nullptr;
    QPushButton *m_clearPrivateButton = nullptr;
    QPlainTextEdit *m_input = nullptr;
};

#endif // CHATPAGE_H
