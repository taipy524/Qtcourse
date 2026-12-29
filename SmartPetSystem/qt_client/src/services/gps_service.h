#pragma once

#include "domain.h"
#include "protocol.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>

namespace smartpet {

class DeviceService;
class GpsRepository;

class GpsService : public QObject
{
    Q_OBJECT
public:
    GpsService(GpsRepository *repository, DeviceService *deviceService, QObject *parent = nullptr);

    // Loads persisted GPS devices/latest valid positions from SQLite without marking them online.
    void reload();

    bool hasDevice(const QString &deviceId) const;
    QStringList deviceIds() const;
    GpsDeviceState state(const QString &deviceId) const;
    QString currentDeviceId() const { return m_currentDeviceId; }
    void setCurrentDeviceId(const QString &deviceId);

    QVector<GpsSample> history(const QString &deviceId, const QString &fromUtc, const QString &toUtc,
                               int limit = 5000, QString *error = nullptr) const;
    bool latestValid(const QString &deviceId, GpsSample *out, QString *error = nullptr) const;

    // JSON helpers shared by the WebView2 map bridge and tests.
    QJsonObject mapSnapshotJson(const QString &deviceId) const;
    QJsonObject mapStateMessage(const QString &deviceId, const QVector<GpsSample> &track) const;
    QJsonObject mapUpdateMessage(const QString &deviceId) const;
    QJsonObject mapTrackMessage(const QString &deviceId, const QVector<GpsSample> &track) const;
    static QJsonArray trackArrayJson(const QVector<GpsSample> &track);

signals:
    void gpsStateChanged(const QString &deviceId);
    void gpsSampleStored(const QString &deviceId, const smartpet::GpsSample &sample);
    void gpsHistoryChanged(const QString &deviceId);
    void gpsErrorOccurred(const QString &deviceId, const QString &error);
    void currentDeviceChanged(const QString &deviceId);

private slots:
    void syncDevices();
    void syncDevice(const QString &deviceId);
    void onDeviceOnline(const QString &deviceId);
    void onDeviceOffline(const QString &deviceId, const QString &reason);
    void onGpsMessage(const QString &deviceId, const smartpet::GpsData &data, const QString &source,
                      const QString &receivedAt, const QString &rawTimestamp);
    void onGpsRejected(const QString &deviceId, const QString &error, const QString &source);

private:
    bool ensureState(const QString &deviceId);
    void restoreLatestValid(const QString &deviceId, GpsDeviceState *state) const;
    void updateCurrentDevice();

    GpsRepository *m_repository = nullptr;
    DeviceService *m_deviceService = nullptr;
    QHash<QString, GpsDeviceState> m_states;
    QString m_currentDeviceId;
};

} // namespace smartpet
