#include "chatpage.h"
#include "appconfig.h"
#include "chatprotocol.h"

#include <QColor>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBrowser>
#include <QVBoxLayout>

ChatPage::ChatPage(QWidget *parent)
    : QWidget(parent)
{
    setStyleSheet(QStringLiteral("ChatPage { background:#eef2f5; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QLabel(
        QStringLiteral("%1的聊天室（%2）").arg(AppInfo::kStudentName, AppInfo::kStudentId), this);
    header->setStyleSheet(QStringLiteral(
        "background:#1abc9c; color:white; padding:10px 20px; font-size:20px; font-weight:bold;"));
    root->addWidget(header);

    auto *body = new QVBoxLayout;
    body->setContentsMargins(12, 10, 12, 10);
    body->setSpacing(8);

    m_view = new QTextBrowser(this);
    m_view->setOpenExternalLinks(false);
    m_view->setStyleSheet(QStringLiteral(
        "QTextBrowser { background:white; border:1px solid #cfd8dc; border-radius:6px; padding:6px; }"));

    m_userList = new QListWidget(this);
    m_userList->setToolTip(QStringLiteral("双击某个用户即可发起私聊"));
    m_userList->setMaximumWidth(220);
    m_userList->setMinimumWidth(160);

    m_userTitle = new QLabel(QStringLiteral("在线用户（0）"), this);
    m_userTitle->setStyleSheet(QStringLiteral("font-weight:bold; color:#37474f;"));

    auto *userTip = new QLabel(QStringLiteral("双击用户可私聊"), this);
    userTip->setStyleSheet(QStringLiteral("color:#90a4ae; font-size:12px;"));

    auto *userPanel = new QWidget(this);
    auto *userLayout = new QVBoxLayout(userPanel);
    userLayout->setContentsMargins(0, 0, 0, 0);
    userLayout->setSpacing(4);
    userLayout->addWidget(m_userTitle);
    userLayout->addWidget(m_userList, 1);
    userLayout->addWidget(userTip);

    auto *middle = new QHBoxLayout;
    middle->setSpacing(8);
    middle->addWidget(m_view, 1);
    middle->addWidget(userPanel);
    body->addLayout(middle, 1);

    m_privateLabel = new QLabel(this);
    m_privateLabel->setStyleSheet(QStringLiteral("color:#6a1b9a;"));

    m_clearPrivateButton = new QPushButton(QStringLiteral("取消私聊"), this);
    m_clearPrivateButton->setVisible(false);

    auto *privateRow = new QHBoxLayout;
    privateRow->addWidget(m_privateLabel);
    privateRow->addWidget(m_clearPrivateButton);
    privateRow->addStretch();
    body->addLayout(privateRow);
    updatePrivateLabel();

    m_input = new QPlainTextEdit(this);
    m_input->setPlaceholderText(
        QStringLiteral("输入消息，Enter 发送，Shift+Enter 换行（单条最多 %1 字）")
            .arg(ChatDefaults::kMaxTextLength));
    m_input->setFixedHeight(76);
    m_input->installEventFilter(this);

    auto *sendButton = new QPushButton(QStringLiteral("发送"), this);
    sendButton->setMinimumSize(88, 34);
    sendButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#1abc9c; color:white; border:none; border-radius:5px; font-weight:bold; }"
        "QPushButton:hover { background:#16a085; }"));

    auto *leaveButton = new QPushButton(QStringLiteral("退出"), this);
    leaveButton->setMinimumSize(88, 34);

    auto *buttonColumn = new QVBoxLayout;
    buttonColumn->setSpacing(8);
    buttonColumn->addWidget(sendButton);
    buttonColumn->addWidget(leaveButton);
    buttonColumn->addStretch();

    auto *inputRow = new QHBoxLayout;
    inputRow->setSpacing(8);
    inputRow->addWidget(m_input, 1);
    inputRow->addLayout(buttonColumn);
    body->addLayout(inputRow);

    root->addLayout(body, 1);

    connect(sendButton, &QPushButton::clicked, this, &ChatPage::sendCurrentInput);
    connect(leaveButton, &QPushButton::clicked, this, &ChatPage::leaveRequested);
    connect(m_userList, &QListWidget::itemDoubleClicked, this, &ChatPage::onUserDoubleClicked);
    connect(m_clearPrivateButton, &QPushButton::clicked, this, &ChatPage::onClearPrivateClicked);
}

void ChatPage::setSelfName(const QString &name)
{
    m_selfName = name;
}

void ChatPage::setUserList(const QStringList &users)
{
    m_userList->clear();
    for (const QString &name : users) {
        const bool isSelf = (name == m_selfName);
        auto *item = new QListWidgetItem(
            isSelf ? QStringLiteral("%1（我）").arg(name) : name, m_userList);
        item->setData(Qt::UserRole, name);
        if (isSelf)
            item->setForeground(QColor(QStringLiteral("#90a4ae")));
    }

    setOnlineCount(users.size());

    if (!m_privateTarget.isEmpty() && !users.contains(m_privateTarget)) {
        const QString offline = m_privateTarget;
        clearPrivateTarget();
        appendSystem(QStringLiteral("私聊对象 %1 已离线，已退出私聊模式").arg(offline),
                     ChatProtocol::timeString());
    }
}

void ChatPage::setOnlineCount(int count)
{
    m_userTitle->setText(QStringLiteral("在线用户（%1）").arg(count));
}

void ChatPage::appendSystem(const QString &text, const QString &time)
{
    const QString safeText = text.toHtmlEscaped();
    const QString stamp = (time.isEmpty() ? ChatProtocol::timeString() : time).toHtmlEscaped();
    appendHtml(QStringLiteral(
                   "<div style='margin:3px 0; color:#78909c;'>"
                   "<span style='color:#b0bec5;'>[%1]</span> %2</div>")
                   .arg(stamp, safeText));
}

void ChatPage::appendMessage(const QString &sender, const QString &text, const QString &time)
{
    const bool own = (sender == m_selfName);
    QString safeText = text.toHtmlEscaped();
    safeText.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));

    const QString color = own ? QStringLiteral("#1565c0") : QStringLiteral("#00695c");
    const QString display = sender.toHtmlEscaped();

    appendHtml(QStringLiteral(
                   "<div style='margin:3px 0;'>"
                   "<span style='color:#90a4ae;'>[%1]</span> "
                   "<span style='color:%2; font-weight:bold;'>%3</span>"
                   "<span style='color:#37474f;'>：%4</span></div>")
                   .arg(time.toHtmlEscaped(), color,
                        own ? QStringLiteral("%1（我）").arg(display) : display,
                        safeText));
}

void ChatPage::appendPrivate(const QString &sender, const QString &target,
                             const QString &text, const QString &time)
{
    QString safeText = text.toHtmlEscaped();
    safeText.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));

    QString from = sender.toHtmlEscaped();
    QString to = target.toHtmlEscaped();
    if (sender == m_selfName)
        from = QStringLiteral("%1（我）").arg(from);
    if (target == m_selfName)
        to = QStringLiteral("%1（我）").arg(to);

    appendHtml(QStringLiteral(
                   "<div style='margin:3px 0;'>"
                   "<span style='color:#90a4ae;'>[%1]</span> "
                   "<span style='color:#6a1b9a; font-weight:bold;'>[私聊]</span> "
                   "<span style='color:#6a1b9a;'>%2 → %3</span>"
                   "<span style='color:#37474f;'>：%4</span></div>")
                   .arg(time.toHtmlEscaped(), from, to, safeText));
}

void ChatPage::clearMessages()
{
    m_view->clear();
}

void ChatPage::clearPrivateTarget()
{
    m_privateTarget.clear();
    updatePrivateLabel();
}

void ChatPage::setInputFocus()
{
    m_input->setFocus();
}

bool ChatPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        const bool isEnter = (keyEvent->key() == Qt::Key_Return
                              || keyEvent->key() == Qt::Key_Enter);
        if (isEnter && !(keyEvent->modifiers() & Qt::ShiftModifier)) {
            sendCurrentInput();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ChatPage::sendCurrentInput()
{
    const QString text = ChatProtocol::cleanText(m_input->toPlainText()).trimmed();
    if (text.isEmpty())
        return;

    if (m_privateTarget.isEmpty())
        emit messageSubmitted(text);
    else
        emit privateSubmitted(m_privateTarget, text);

    m_input->clear();
    m_input->setFocus();
}

void ChatPage::onUserDoubleClicked(QListWidgetItem *item)
{
    if (!item)
        return;

    const QString name = item->data(Qt::UserRole).toString();
    if (name.isEmpty())
        return;

    if (name == m_selfName) {
        appendSystem(QStringLiteral("不能和自己私聊"), ChatProtocol::timeString());
        return;
    }

    m_privateTarget = name;
    updatePrivateLabel();
    appendSystem(QStringLiteral("已进入与 %1 的私聊模式").arg(name), ChatProtocol::timeString());
    m_input->setFocus();
}

void ChatPage::onClearPrivateClicked()
{
    clearPrivateTarget();
    appendSystem(QStringLiteral("已退出私聊模式，恢复群聊"), ChatProtocol::timeString());
}

void ChatPage::updatePrivateLabel()
{
    if (m_privateTarget.isEmpty()) {
        m_privateLabel->setText(QStringLiteral("当前模式：群聊（双击右侧用户可私聊）"));
        m_privateLabel->setStyleSheet(QStringLiteral("color:#546e7a;"));
        m_clearPrivateButton->setVisible(false);
    } else {
        m_privateLabel->setText(
            QStringLiteral("当前模式：私聊 → %1（再次点击“取消私聊”恢复群聊）").arg(m_privateTarget));
        m_privateLabel->setStyleSheet(QStringLiteral("color:#6a1b9a; font-weight:bold;"));
        m_clearPrivateButton->setVisible(true);
    }
}

void ChatPage::appendHtml(const QString &html)
{
    m_view->append(html);
    QScrollBar *bar = m_view->verticalScrollBar();
    bar->setValue(bar->maximum());
}
