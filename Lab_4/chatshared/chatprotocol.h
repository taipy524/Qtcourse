#ifndef CHATPROTOCOL_H
#define CHATPROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// 聊天室 JSON 协议（一行一帧，UTF-8，最大 64 KB）
//
// 客户端 -> 服务器：
//   {"type":"login","name":"wliu","version":1}
//   {"type":"message","text":"你好"}
//   {"type":"private","target":"wliu1","text":"你好"}
//   {"type":"ping","t":1690000000000}
//   {"type":"leave"}
//
// 服务器 -> 客户端：
//   {"type":"login_ok","name":"wliu","users":["wliu","wliu1"],"serverTime":"12:00:00"}
//   {"type":"userlist","users":[...]}
//   {"type":"system","text":"wliu 加入聊天室","time":"12:00:00","seq":1}
//   {"type":"message","sender":"wliu","text":"你好","time":"12:00:01","seq":2}
//   {"type":"private","sender":"wliu","target":"wliu1","text":"悄悄话",
//    "time":"12:00:02","seq":3}
//   {"type":"error","code":"name_taken","text":"昵称已被占用"}
//   {"type":"pong","t":1690000000000}
//   {"type":"shutdown","text":"服务器正在停止"}
//
// 约定：广播与私聊报文中的 seq 由服务器统一分配且严格递增，客户端据此判断
// 是否出现重复或遗漏；自己的发言也只通过服务器回显显示一次。
// ---------------------------------------------------------------------------
namespace ChatProtocol {

static const int kVersion = 1;

QByteArray encodeFrame(const QJsonObject &frame);
bool decodeFrame(const QByteArray &line, QJsonObject *frame, QString *error = nullptr);

QString typeOf(const QJsonObject &frame);
QString stringField(const QJsonObject &frame, const QString &key);
int intField(const QJsonObject &frame, const QString &key, int fallback = 0);
qint64 seqOf(const QJsonObject &frame);
QStringList usersOf(const QJsonObject &frame);

QJsonObject makeLogin(const QString &name);
QJsonObject makeLoginOk(const QString &name, const QStringList &users, const QString &serverTime);
QJsonObject makeUserList(const QStringList &users);

QJsonObject makeMessageRequest(const QString &text);
QJsonObject makePrivateRequest(const QString &target, const QString &text);

QJsonObject makeBroadcastMessage(const QString &sender, const QString &text,
                                 const QString &time, qint64 seq);
QJsonObject makePrivateMessage(const QString &sender, const QString &target,
                               const QString &text, const QString &time, qint64 seq);
QJsonObject makeSystem(const QString &text, const QString &time, qint64 seq);
QJsonObject makeError(const QString &code, const QString &text);
QJsonObject makePing(qint64 timestamp);
QJsonObject makePong(qint64 timestamp);
QJsonObject makeLeave();
QJsonObject makeShutdown(const QString &text);

QString normalizedName(const QString &raw);
bool isValidName(const QString &name, QString *error = nullptr);
bool isValidText(const QString &text, QString *error = nullptr);
QString cleanText(const QString &text);
QString timeString();

// TCP 是字节流，需要自己处理粘包、半包与超长帧。
class FrameReader
{
public:
    void reset();
    void append(const QByteArray &bytes, QList<QByteArray> *lines, bool *overflow = nullptr);
    int bufferedBytes() const { return m_buffer.size(); }

private:
    QByteArray m_buffer;
};

} // namespace ChatProtocol

Q_DECLARE_METATYPE(QJsonObject)

#endif // CHATPROTOCOL_H
