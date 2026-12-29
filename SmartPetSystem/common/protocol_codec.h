#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace smartpet {

struct DecodedMessage
{
    bool ok = false;
    bool timeSynced = true;
    QJsonObject root;
    QJsonObject payload;
    QString errorCode;
    QString error;
};

// Decodes one framed payload (without the trailing newline).
// fromDevice=true validates device -> Qt messages; false validates Qt -> device commands.
// gpsTrackerSession must be true only after the connection has completed a hello with
// role="gps_tracker"; it permits the explicit unsynchronized envelope
// timestamp=null + time_synced=false for GPS heartbeat/gps frames before first UTC sync.
DecodedMessage decodeFrame(const QByteArray &frame, bool fromDevice, bool gpsTrackerSession = false);
DecodedMessage decodeObject(const QJsonObject &object, bool fromDevice, bool gpsTrackerSession = false);
QByteArray encodeJsonLine(const QJsonObject &object);

} // namespace smartpet
