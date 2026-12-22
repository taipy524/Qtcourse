#pragma once

#include "device_repository.h"
#include "device_service.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>

namespace smartpet {

struct SubmitOutcome
{
    bool accepted = false;
    QString requestId;
    QString errorCode;
    QString errorMessage;
    int controlLogId = 0;
};

struct CommandResult
{
    QString requestId;
    QString deviceId;
    QString command;
    QString status; // completed | failed | rejected | timeout
    bool success = false;
    QString errorCode;
    QString errorMessage;
    QJsonObject result;
    int controlLogId = 0;
    int feedingRecordId = 0;
};

class CommandManager : public QObject
{
    Q_OBJECT
public:
    CommandManager(DeviceService *deviceService, DeviceRepository *repository, QObject *parent = nullptr);

    void setControlTimeoutMs(int timeoutMs) { m_controlTimeoutMs = qMax(50, timeoutMs); }
    void setFeedingTimeoutMs(int timeoutMs) { m_feedingTimeoutMs = qMax(50, timeoutMs); }
    int controlTimeoutMs() const { return m_controlTimeoutMs; }
    int feedingTimeoutMs() const { return m_feedingTimeoutMs; }

    QString newRequestId() const;
    SubmitOutcome submit(const QString &deviceId, const QString &command, const QJsonObject &params,
                         const QString &triggerType, const QString &reasonCode = QString(),
                         int feedingRecordId = 0, const QString &requestId = QString());
    bool hasPending(const QString &requestId) const { return m_pending.contains(requestId); }
    int pendingCount() const { return m_pending.size(); }

signals:
    void commandPending(const QString &requestId, const QString &deviceId, const QString &command);
    void commandFinished(const smartpet::CommandResult &result);

private slots:
    void onAckReceived(const QString &deviceId, const QString &requestId, const QJsonObject &payload, const QString &source);
    void onTransportLost(const QString &deviceId);

private:
    struct Pending
    {
        QString requestId;
        QString deviceId;
        QString command;
        QString triggerType;
        QJsonObject params;
        int controlLogId = 0;
        int feedingRecordId = 0;
        QTimer *timer = nullptr;
    };

    void onTimeout(const QString &requestId);
    void finish(Pending *pending, bool success, const QString &status, const QString &errorCode,
                const QString &errorMessage, const QJsonObject &result);

    DeviceService *m_deviceService = nullptr;
    DeviceRepository *m_repository = nullptr;
    QHash<QString, Pending *> m_pending;
    int m_controlTimeoutMs = 3000;
    int m_feedingTimeoutMs = 5000;
};

} // namespace smartpet
