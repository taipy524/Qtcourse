#include "chatprotocol.h"
#include "appconfig.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace ChatProtocol {

QByteArray encodeFrame(const QJsonObject &frame)
{
    return QJsonDocument(frame).toJson(QJsonDocument::Compact) + '\n';
}

bool decodeFrame(const QByteArray &line, QJsonObject *frame, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("JSON 解析失败：%1").arg(parseError.errorString());
        return false;
    }
    if (!document.isObject()) {
        if (error)
            *error = QStringLiteral("报文必须是 JSON 对象");
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("type")).toString().isEmpty()) {
        if (error)
            *error = QStringLiteral("报文缺少 type 字段");
        return false;
    }
    if (frame)
        *frame = object;
    return true;
}

QString typeOf(const QJsonObject &frame)
{
    return frame.value(QStringLiteral("type")).toString();
}

QString stringField(const QJsonObject &frame, const QString &key)
{
    return frame.value(key).toString();
}

int intField(const QJsonObject &frame, const QString &key, int fallback)
{
    const QJsonValue value = frame.value(key);
    if (!value.isDouble())
        return fallback;
    return value.toInt(fallback);
}

qint64 seqOf(const QJsonObject &frame)
{
    return static_cast<qint64>(frame.value(QStringLiteral("seq")).toDouble(0));
}

QStringList usersOf(const QJsonObject &frame)
{
    QStringList users;
    const QJsonArray array = frame.value(QStringLiteral("users")).toArray();
    for (const QJsonValue &value : array) {
        if (value.isString())
            users.append(value.toString());
    }
    return users;
}

QJsonObject makeLogin(const QString &name)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("login"));
    frame.insert(QStringLiteral("name"), name);
    frame.insert(QStringLiteral("version"), kVersion);
    return frame;
}

QJsonObject makeLoginOk(const QString &name, const QStringList &users, const QString &serverTime)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("login_ok"));
    frame.insert(QStringLiteral("name"), name);
    frame.insert(QStringLiteral("users"), QJsonArray::fromStringList(users));
    frame.insert(QStringLiteral("serverTime"), serverTime);
    return frame;
}

QJsonObject makeUserList(const QStringList &users)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("userlist"));
    frame.insert(QStringLiteral("users"), QJsonArray::fromStringList(users));
    return frame;
}

QJsonObject makeMessageRequest(const QString &text)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("message"));
    frame.insert(QStringLiteral("text"), text);
    return frame;
}

QJsonObject makePrivateRequest(const QString &target, const QString &text)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("private"));
    frame.insert(QStringLiteral("target"), target);
    frame.insert(QStringLiteral("text"), text);
    return frame;
}

QJsonObject makeBroadcastMessage(const QString &sender, const QString &text,
                                 const QString &time, qint64 seq)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("message"));
    frame.insert(QStringLiteral("sender"), sender);
    frame.insert(QStringLiteral("text"), text);
    frame.insert(QStringLiteral("time"), time);
    frame.insert(QStringLiteral("seq"), static_cast<double>(seq));
    return frame;
}

QJsonObject makePrivateMessage(const QString &sender, const QString &target,
                               const QString &text, const QString &time, qint64 seq)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("private"));
    frame.insert(QStringLiteral("sender"), sender);
    frame.insert(QStringLiteral("target"), target);
    frame.insert(QStringLiteral("text"), text);
    frame.insert(QStringLiteral("time"), time);
    frame.insert(QStringLiteral("seq"), static_cast<double>(seq));
    return frame;
}

QJsonObject makeSystem(const QString &text, const QString &time, qint64 seq)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("system"));
    frame.insert(QStringLiteral("text"), text);
    frame.insert(QStringLiteral("time"), time);
    frame.insert(QStringLiteral("seq"), static_cast<double>(seq));
    return frame;
}

QJsonObject makeError(const QString &code, const QString &text)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("error"));
    frame.insert(QStringLiteral("code"), code);
    frame.insert(QStringLiteral("text"), text);
    return frame;
}

QJsonObject makePing(qint64 timestamp)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("ping"));
    frame.insert(QStringLiteral("t"), static_cast<double>(timestamp));
    return frame;
}

QJsonObject makePong(qint64 timestamp)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("pong"));
    frame.insert(QStringLiteral("t"), static_cast<double>(timestamp));
    return frame;
}

QJsonObject makeLeave()
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("leave"));
    return frame;
}

QJsonObject makeShutdown(const QString &text)
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("shutdown"));
    frame.insert(QStringLiteral("text"), text);
    return frame;
}

QString normalizedName(const QString &raw)
{
    return raw.trimmed();
}

bool isValidName(const QString &name, QString *error)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        if (error)
            *error = QStringLiteral("昵称不能为空");
        return false;
    }
    if (trimmed.size() > ChatDefaults::kMaxNameLength) {
        if (error)
            *error = QStringLiteral("昵称不能超过 %1 个字符").arg(ChatDefaults::kMaxNameLength);
        return false;
    }
    for (const QChar ch : trimmed) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-'))
            continue;
        if (error)
            *error = QStringLiteral("昵称只能包含中英文、数字、下划线或短横线");
        return false;
    }
    return true;
}

QString cleanText(const QString &text)
{
    QString result;
    result.reserve(text.size());
    for (const QChar ch : text) {
        const ushort code = ch.unicode();
        if (code == 0x7F)
            continue;
        if (code < 0x20 && ch != QLatin1Char('\n') && ch != QLatin1Char('\t'))
            continue;
        result.append(ch);
    }
    return result;
}

bool isValidText(const QString &text, QString *error)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        if (error)
            *error = QStringLiteral("消息内容不能为空");
        return false;
    }
    if (trimmed.size() > ChatDefaults::kMaxTextLength) {
        if (error)
            *error = QStringLiteral("消息不能超过 %1 个字符").arg(ChatDefaults::kMaxTextLength);
        return false;
    }
    for (const QChar ch : trimmed) {
        const ushort code = ch.unicode();
        if (code < 0x20 && ch != QLatin1Char('\n') && ch != QLatin1Char('\t')) {
            if (error)
                *error = QStringLiteral("消息包含不可见控制字符");
            return false;
        }
    }
    return true;
}

QString timeString()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}

void FrameReader::reset()
{
    m_buffer.clear();
}

void FrameReader::append(const QByteArray &bytes, QList<QByteArray> *lines, bool *overflow)
{
    if (!lines || bytes.isEmpty())
        return;

    m_buffer.append(bytes);

    int newline = -1;
    while ((newline = m_buffer.indexOf('\n')) >= 0) {
        QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.size() > ChatDefaults::kMaxFrameBytes) {
            if (overflow)
                *overflow = true;
            continue;
        }
        if (!line.trimmed().isEmpty())
            lines->append(line);
    }

    if (m_buffer.size() > ChatDefaults::kMaxFrameBytes) {
        m_buffer.clear();
        if (overflow)
            *overflow = true;
    }
}

} // namespace ChatProtocol
