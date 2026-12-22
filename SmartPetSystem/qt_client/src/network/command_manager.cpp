#include "command_manager.h"

#include "protocol.h"
#include "time_utils.h"

#include <QJsonDocument>
#include <QTimer>

namespace smartpet {

static QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

CommandManager::CommandManager(DeviceService *deviceService, DeviceRepository *repository, QObject *parent)
    : QObject(parent)
    , m_deviceService(deviceService)
    , m_repository(repository)
{
    connect(m_deviceService, &DeviceService::ackReceived, this, &CommandManager::onAckReceived);
    connect(m_deviceService, &DeviceService::deviceTransportLost, this, &CommandManager::onTransportLost);
}

QString CommandManager::newRequestId() const
{
    return makeRequestId();
}

SubmitOutcome CommandManager::submit(const QString &deviceId, const QString &command, const QJsonObject &params,
                                     const QString &triggerType, const QString &reasonCode,
                                     int feedingRecordId, const QString &requestId)
{
    SubmitOutcome outcome;
    outcome.requestId = requestId.isEmpty() ? newRequestId() : requestId;
    if (m_pending.contains(outcome.requestId)) {
        outcome.errorCode = QStringLiteral("DUPLICATE_REQUEST");
        outcome.errorMessage = QStringLiteral("请求序号仍在等待应答，不能重复发送");
        return outcome;
    }

    const QString now = nowUtcIso();
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    ControlLogEntry entry;
    entry.deviceId = deviceId;
    entry.requestId = outcome.requestId;
    entry.command = command;
    entry.triggerType = triggerType;
    entry.paramsJson = compactJson(params);
    entry.reasonCode = reasonCode;
    entry.status = QStringLiteral("pending");
    entry.source = state.source.isEmpty() ? simulationSource() : state.source;
    entry.createdAt = now;
    outcome.controlLogId = m_repository->insertControlLog(&entry, nullptr);
    outcome.accepted = false;

    QString sendError;
    if (!m_deviceService->sendCommand(deviceId, outcome.requestId, command, params, &sendError)) {
        outcome.errorCode = sendError.contains(QStringLiteral("离线")) || sendError.contains(QStringLiteral("拒绝"))
            ? QStringLiteral("OFFLINE") : QStringLiteral("SEND_FAILED");
        outcome.errorMessage = sendError;
        m_repository->updateControlLog(outcome.controlLogId, QStringLiteral("rejected"), QStringLiteral("{}"),
                                       outcome.errorCode, outcome.errorMessage, nowUtcIso(), QString(), nullptr);
        m_deviceService->logSystem(QStringLiteral("command"), QStringLiteral("warn"),
                                   QStringLiteral("命令 %1 未发送：%2").arg(command, sendError), deviceId);
        return outcome;
    }

    m_repository->updateControlLog(outcome.controlLogId, QStringLiteral("executing"), QStringLiteral("{}"),
                                   QString(), QString(), QString(), QString(), nullptr);

    auto *pending = new Pending;
    pending->requestId = outcome.requestId;
    pending->deviceId = deviceId;
    pending->command = command;
    pending->triggerType = triggerType;
    pending->params = params;
    pending->controlLogId = outcome.controlLogId;
    pending->feedingRecordId = feedingRecordId;

    const int timeoutMs = (command == QStringLiteral("feed") || command == QStringLiteral("refill"))
        ? m_feedingTimeoutMs : m_controlTimeoutMs;
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    pending->timer = timer;
    const QString requestIdCopy = outcome.requestId;
    connect(timer, &QTimer::timeout, this, [this, requestIdCopy]() { onTimeout(requestIdCopy); });
    m_pending.insert(pending->requestId, pending);
    timer->start(timeoutMs);

    outcome.accepted = true;
    emit commandPending(pending->requestId, deviceId, command);
    return outcome;
}

void CommandManager::onTimeout(const QString &requestId)
{
    Pending *pending = m_pending.value(requestId, nullptr);
    if (!pending)
        return;
    const QString message = QStringLiteral("在 %1 ms 内未收到匹配的设备应答，执行结果未知").arg(pending->timer->interval());
    m_deviceService->logSystem(QStringLiteral("command"), QStringLiteral("warn"),
                               QStringLiteral("命令 %1（%2）应答超时").arg(pending->command, pending->requestId),
                               pending->deviceId);
    finish(pending, false, QStringLiteral("timeout"), QStringLiteral("ACK_TIMEOUT"), message, QJsonObject());
}

void CommandManager::onAckReceived(const QString &deviceId, const QString &requestId,
                                   const QJsonObject &payload, const QString &source)
{
    Q_UNUSED(source);
    AckData ack;
    QString error;
    if (!validateAckPayload(payload, &ack, &error)) {
        m_deviceService->logSystem(QStringLiteral("protocol"), QStringLiteral("error"),
                                   QStringLiteral("忽略无效 ack（%1）[%2] %3")
                                       .arg(requestId.isEmpty() ? QStringLiteral("无 request_id") : requestId, error, error),
                                   deviceId);
        return;
    }
    Pending *pending = m_pending.value(requestId, nullptr);
    if (!pending) {
        m_deviceService->logSystem(QStringLiteral("protocol"), QStringLiteral("warn"),
                                   QStringLiteral("未匹配、重复或迟到的应答 request_id=%1，已忽略（不改变命令结果）").arg(requestId),
                                   deviceId);
        return;
    }
    if (pending->deviceId != deviceId || pending->command != ack.command) {
        m_deviceService->logSystem(QStringLiteral("protocol"), QStringLiteral("error"),
                                   QStringLiteral("应答与待处理命令不匹配：期望 %1/%2，收到 %3/%4，已忽略")
                                       .arg(pending->deviceId, pending->command, deviceId, ack.command),
                                   deviceId);
        return;
    }

    // Apply the authoritative device snapshot BEFORE notifying business services.
    m_deviceService->applySnapshot(deviceId, ack.state, source,
                                   QStringLiteral("ACK_%1").arg(ack.command.toUpper()),
                                   QStringList{ack.command}, false);
    const QString status = ack.success ? QStringLiteral("completed")
                                       : (ack.status == QStringLiteral("rejected") ? QStringLiteral("rejected")
                                                                                   : QStringLiteral("failed"));
    finish(pending, ack.success, status, ack.errorCode, ack.errorMessage, ack.result);
}

void CommandManager::onTransportLost(const QString &deviceId)
{
    QStringList requestIds;
    for (auto it = m_pending.constBegin(); it != m_pending.constEnd(); ++it) {
        if (it.value()->deviceId == deviceId)
            requestIds << it.key();
    }
    for (const QString &requestId : requestIds) {
        Pending *pending = m_pending.value(requestId, nullptr);
        if (!pending)
            continue;
        finish(pending, false, QStringLiteral("failed"), QStringLiteral("CONNECTION_LOST"),
               QStringLiteral("TCP 连接断开，设备执行结果未知"), QJsonObject());
    }
}

void CommandManager::finish(Pending *pending, bool success, const QString &status, const QString &errorCode,
                            const QString &errorMessage, const QJsonObject &result)
{
    if (!pending)
        return;
    if (pending->timer) {
        pending->timer->stop();
        pending->timer->deleteLater();
    }
    m_pending.remove(pending->requestId);

    CommandResult commandResult;
    commandResult.requestId = pending->requestId;
    commandResult.deviceId = pending->deviceId;
    commandResult.command = pending->command;
    commandResult.status = status;
    commandResult.success = success;
    commandResult.errorCode = errorCode;
    commandResult.errorMessage = errorMessage;
    commandResult.result = result;
    commandResult.controlLogId = pending->controlLogId;
    commandResult.feedingRecordId = pending->feedingRecordId;

    const QString completedAt = nowUtcIso();
    m_repository->updateControlLog(pending->controlLogId, status, compactJson(result),
                                   errorCode, errorMessage, completedAt, QString(), nullptr);
    if (success) {
        m_deviceService->logSystem(QStringLiteral("ack"), QStringLiteral("info"),
                                   QStringLiteral("命令 %1 执行成功（request_id=%2）")
                                       .arg(pending->command, pending->requestId), pending->deviceId);
    } else {
        m_deviceService->logSystem(QStringLiteral("ack"), QStringLiteral("warn"),
                                   QStringLiteral("命令 %1 未成功：%2 status=%3 %4（request_id=%5）")
                                       .arg(pending->command, errorCode, status, errorMessage, pending->requestId),
                                   pending->deviceId);
    }

    delete pending;
    emit commandFinished(commandResult);
}

} // namespace smartpet
