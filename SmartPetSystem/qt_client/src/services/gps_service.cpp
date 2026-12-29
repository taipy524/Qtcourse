#include "gps_service.h"

#include "device_service.h"
#include "gps_repository.h"
#include "time_utils.h"

#include <QJsonArray>

#include <cmath>

namespace smartpet {

GpsService::GpsService(GpsRepository *repository, DeviceService *deviceService, QObject *parent)
    : QObject(parent)
    , m_repository(repository)
    , m_deviceService(deviceService)
{
    connect(m_deviceService, &DeviceService::devicesChanged, this, &GpsService::syncDevices);
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, &GpsService::syncDevice);
    connect(m_deviceService, &DeviceService::deviceWentOnline, this, &GpsService::onDeviceOnline);
    connect(m_deviceService, &DeviceService::deviceWentOffline, this, &GpsService::onDeviceOffline);
    connect(m_deviceService, &DeviceService::gpsMessageReceived, this, &GpsService::onGpsMessage);
    connect(m_deviceService, &DeviceService::gpsMessageRejected, this, &GpsService::onGpsRejected);
}

void GpsService::reload()
{
    syncDevices();
}

bool GpsService::hasDevice(const QString &deviceId) const
{
    return !deviceId.isEmpty() && m_states.contains(deviceId);
}

QStringList GpsService::deviceIds() const
{
    QStringList ids = m_states.keys();
    ids.sort();
    return ids;
}

GpsDeviceState GpsService::state(const QString &deviceId) const
{
    if (m_states.contains(deviceId))
        return m_states.value(deviceId);
    GpsDeviceState empty;
    empty.deviceId = deviceId;
    return empty;
}

void GpsService::setCurrentDeviceId(const QString &deviceId)
{
    if (!m_states.contains(deviceId))
        return;
    if (m_currentDeviceId == deviceId)
        return;
    m_currentDeviceId = deviceId;
    emit currentDeviceChanged(m_currentDeviceId);
    emit gpsStateChanged(m_currentDeviceId);
}

bool GpsService::ensureState(const QString &deviceId)
{
    if (deviceId.isEmpty() || m_states.contains(deviceId))
        return false;
    GpsDeviceState state;
    state.deviceId = deviceId;
    if (m_deviceService && m_deviceService->hasDevice(deviceId)) {
        const DeviceService::DeviceState ds = m_deviceService->state(deviceId);
        state.deviceName = ds.deviceName;
        state.source = ds.source;
        state.online = m_deviceService->isOnline(deviceId);
        state.transportConnected = m_deviceService->isTransportConnected(deviceId);
        state.updatedAt = ds.updatedAt;
    }
    restoreLatestValid(deviceId, &state);
    m_states.insert(deviceId, state);
    return true;
}

void GpsService::restoreLatestValid(const QString &deviceId, GpsDeviceState *state) const
{
    if (!state || !m_repository)
        return;
    GpsSample latest;
    QString error;
    if (m_repository->latestValid(deviceId, &latest, &error) && latest.valid) {
        state->hasLastValid = true;
        state->lastValidLatitude = latest.latitude;
        state->lastValidLongitude = latest.longitude;
        state->lastValidReceivedAt = latest.receivedAt;
        state->lastValidDeviceTimestamp = latest.deviceTimestamp;
        state->source = latest.source;
    }
}

void GpsService::syncDevices()
{
    if (!m_deviceService)
        return;
    const QStringList ids = m_deviceService->gpsDeviceIds();
    QStringList added;
    for (const QString &deviceId : ids) {
        if (ensureState(deviceId))
            added.append(deviceId);
    }
    for (const QString &deviceId : ids)
        syncDevice(deviceId);
    updateCurrentDevice();
    for (const QString &deviceId : added)
        emit gpsStateChanged(deviceId);
}

void GpsService::syncDevice(const QString &deviceId)
{
    if (!m_deviceService || !m_deviceService->isGpsDevice(deviceId))
        return;
    ensureState(deviceId);
    GpsDeviceState &st = m_states[deviceId];
    const DeviceService::DeviceState ds = m_deviceService->state(deviceId);
    bool changed = false;

    if (st.deviceName != ds.deviceName) { st.deviceName = ds.deviceName; changed = true; }
    if (st.source != ds.source && !ds.source.isEmpty()) { st.source = ds.source; changed = true; }
    if (!ds.updatedAt.isEmpty() && st.updatedAt != ds.updatedAt) { st.updatedAt = ds.updatedAt; changed = true; }
    const bool transport = m_deviceService->isTransportConnected(deviceId);
    const bool online = m_deviceService->isOnline(deviceId);
    if (st.transportConnected != transport) { st.transportConnected = transport; changed = true; }
    if (st.online != online) {
        st.online = online;
        changed = true;
    }
    if (!online && st.valid) {
        // Offline positions remain in lastValid* history, never as current realtime coordinates.
        st.valid = false;
        st.latitude = 0.0;
        st.longitude = 0.0;
        changed = true;
    }
    if (changed)
        emit gpsStateChanged(deviceId);
    updateCurrentDevice();
}

void GpsService::updateCurrentDevice()
{
    if (!m_currentDeviceId.isEmpty() && m_states.contains(m_currentDeviceId))
        return;
    QString selected;
    const QStringList ids = deviceIds();
    for (const QString &id : ids) {
        if (m_states.value(id).online) {
            selected = id;
            break;
        }
    }
    if (selected.isEmpty() && !ids.isEmpty())
        selected = ids.first();
    if (m_currentDeviceId != selected) {
        m_currentDeviceId = selected;
        emit currentDeviceChanged(m_currentDeviceId);
        if (!m_currentDeviceId.isEmpty())
            emit gpsStateChanged(m_currentDeviceId);
    }
}

void GpsService::onDeviceOnline(const QString &deviceId)
{
    if (!m_deviceService || !m_deviceService->isGpsDevice(deviceId))
        return;
    ensureState(deviceId);
    GpsDeviceState &st = m_states[deviceId];
    if (st.online && st.transportConnected && st.fixStatus == QStringLiteral("searching") && !st.valid) {
        // Repeated online notification with no new state: keep it idempotent.
        updateCurrentDevice();
        return;
    }
    st.online = true;
    st.transportConnected = true;
    // A fresh session must receive a new gps message before becoming valid again.
    st.valid = false;
    st.latitude = 0.0;
    st.longitude = 0.0;
    st.fixStatus = QStringLiteral("searching");
    st.lastError.clear();
    emit gpsStateChanged(deviceId);
    updateCurrentDevice();
}

void GpsService::onDeviceOffline(const QString &deviceId, const QString &reason)
{
    if (!m_deviceService || !m_deviceService->isGpsDevice(deviceId))
        return;
    ensureState(deviceId);
    GpsDeviceState &st = m_states[deviceId];
    const bool changed = st.online || st.valid;
    st.online = false;
    st.transportConnected = m_deviceService->isTransportConnected(deviceId);
    st.valid = false;
    st.latitude = 0.0;
    st.longitude = 0.0;
    if (!reason.isEmpty())
        st.lastError = reason;
    if (changed)
        emit gpsStateChanged(deviceId);
}

void GpsService::onGpsMessage(const QString &deviceId, const GpsData &data, const QString &source,
                              const QString &receivedAt, const QString &rawTimestamp)
{
    if (!m_deviceService || !m_deviceService->isGpsDevice(deviceId))
        return;
    ensureState(deviceId);
    GpsDeviceState &st = m_states[deviceId];
    st.online = m_deviceService->isOnline(deviceId);
    st.transportConnected = m_deviceService->isTransportConnected(deviceId);
    st.fixStatus = data.status;
    st.lastMessageAt = receivedAt;
    st.updatedAt = receivedAt;
    st.source = source;
    st.lastError.clear();

    if (data.valid) {
        // Keep realtime-valid only while DeviceService considers the GPS device online.
        st.valid = st.online;
        st.latitude = st.online ? data.latitude : 0.0;
        st.longitude = st.online ? data.longitude : 0.0;
        st.hasLastValid = true;
        st.lastValidLatitude = data.latitude;
        st.lastValidLongitude = data.longitude;
        st.lastValidReceivedAt = receivedAt;
        st.lastValidDeviceTimestamp = rawTimestamp;

        GpsSample sample;
        sample.deviceId = deviceId;
        sample.valid = true;
        sample.latitude = data.latitude;
        sample.longitude = data.longitude;
        sample.deviceTimestamp = rawTimestamp;
        sample.receivedAt = receivedAt;
        sample.source = source;
        QString error;
        const int id = m_repository ? m_repository->addValidSample(sample, &error) : 0;
        if (id > 0) {
            sample.id = id;
        } else {
            const QString message = error.isEmpty() ? QStringLiteral("GPS 历史保存失败") : error;
            st.lastError = message;
            emit gpsErrorOccurred(deviceId, message);
        }
        emit gpsStateChanged(deviceId);
        if (id > 0) {
            emit gpsSampleStored(deviceId, sample);
            emit gpsHistoryChanged(deviceId);
        }
    } else {
        // Invalid fix: update status only; never overwrite last valid coordinates or history.
        st.valid = false;
        st.latitude = 0.0;
        st.longitude = 0.0;
        emit gpsStateChanged(deviceId);
    }
    updateCurrentDevice();
}

void GpsService::onGpsRejected(const QString &deviceId, const QString &error, const QString &source)
{
    Q_UNUSED(source);
    if (m_states.contains(deviceId)) {
        m_states[deviceId].lastError = QStringLiteral("GPS 协议错误: %1").arg(error);
        m_states[deviceId].updatedAt = nowUtcIso();
        emit gpsStateChanged(deviceId);
    }
}

QVector<GpsSample> GpsService::history(const QString &deviceId, const QString &fromUtc,
                                       const QString &toUtc, int limit, QString *error) const
{
    if (!m_repository)
        return QVector<GpsSample>();
    return m_repository->queryTrack(deviceId, fromUtc, toUtc, limit, error);
}

bool GpsService::latestValid(const QString &deviceId, GpsSample *out, QString *error) const
{
    return m_repository && m_repository->latestValid(deviceId, out, error);
}

QJsonArray GpsService::trackArrayJson(const QVector<GpsSample> &track)
{
    QJsonArray array;
    for (const GpsSample &sample : track) {
        if (!sample.valid || !std::isfinite(sample.latitude) || !std::isfinite(sample.longitude))
            continue;
        QJsonObject point;
        point.insert(QStringLiteral("received_at"), sample.receivedAt);
        point.insert(QStringLiteral("latitude"), sample.latitude);
        point.insert(QStringLiteral("longitude"), sample.longitude);
        point.insert(QStringLiteral("source"), sample.source);
        array.append(point);
    }
    return array;
}

QJsonObject GpsService::mapSnapshotJson(const QString &deviceId) const
{
    const GpsDeviceState st = state(deviceId);
    QJsonObject obj;
    obj.insert(QStringLiteral("device_id"), st.deviceId.isEmpty() ? deviceId : st.deviceId);
    obj.insert(QStringLiteral("device_name"), st.deviceName);
    obj.insert(QStringLiteral("online"), st.online);
    obj.insert(QStringLiteral("transport_connected"), st.transportConnected);
    obj.insert(QStringLiteral("fix_status"), st.fixStatus);
    obj.insert(QStringLiteral("fix_status_text"),
               st.online ? gpsStatusDisplayName(st.fixStatus) : QStringLiteral("设备离线"));
    const bool currentValid = st.online && st.valid;
    obj.insert(QStringLiteral("valid"), currentValid);
    if (currentValid) {
        obj.insert(QStringLiteral("latitude"), st.latitude);
        obj.insert(QStringLiteral("longitude"), st.longitude);
    }
    obj.insert(QStringLiteral("has_last_valid"), st.hasLastValid);
    if (st.hasLastValid) {
        obj.insert(QStringLiteral("last_valid_latitude"), st.lastValidLatitude);
        obj.insert(QStringLiteral("last_valid_longitude"), st.lastValidLongitude);
        obj.insert(QStringLiteral("last_valid_at"), st.lastValidReceivedAt);
        obj.insert(QStringLiteral("last_valid_device_timestamp"), st.lastValidDeviceTimestamp);
    }
    obj.insert(QStringLiteral("received_at"), st.lastMessageAt);
    obj.insert(QStringLiteral("source"), st.source);
    obj.insert(QStringLiteral("last_error"), st.lastError);
    return obj;
}

QJsonObject GpsService::mapStateMessage(const QString &deviceId, const QVector<GpsSample> &track) const
{
    QJsonObject obj = mapSnapshotJson(deviceId);
    obj.insert(QStringLiteral("type"), QStringLiteral("gpsState"));
    obj.insert(QStringLiteral("track"), trackArrayJson(track));
    return obj;
}

QJsonObject GpsService::mapUpdateMessage(const QString &deviceId) const
{
    QJsonObject obj = mapSnapshotJson(deviceId);
    obj.insert(QStringLiteral("type"), QStringLiteral("gpsUpdate"));
    return obj;
}

QJsonObject GpsService::mapTrackMessage(const QString &deviceId, const QVector<GpsSample> &track) const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("track"));
    obj.insert(QStringLiteral("device_id"), deviceId);
    obj.insert(QStringLiteral("track"), trackArrayJson(track));
    return obj;
}

} // namespace smartpet
