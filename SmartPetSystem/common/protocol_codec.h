#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace smartpet {

struct DecodedMessage
{
    bool ok = false;
    QJsonObject root;
    QJsonObject payload;
    QString errorCode;
    QString error;
};

// Decodes one framed payload (without the trailing newline).
// fromDevice=true validates device -> Qt messages; false validates Qt -> device commands.
DecodedMessage decodeFrame(const QByteArray &frame, bool fromDevice);
DecodedMessage decodeObject(const QJsonObject &object, bool fromDevice);
QByteArray encodeJsonLine(const QJsonObject &object);

} // namespace smartpet
