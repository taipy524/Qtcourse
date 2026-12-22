#pragma once

#include "message_framer.h"

#include <QObject>
#include <QTcpSocket>
#include <QTimer>

namespace smartpet {

class SimulatorEngine;

// TCP client transport for the simulator. It only moves framed JSON between the
// engine and a real TCP socket; all device behavior lives in SimulatorEngine.
class SimulatorConnection : public QObject
{
    Q_OBJECT
public:
    explicit SimulatorConnection(SimulatorEngine *engine, QObject *parent = nullptr);

    void setEndpoint(const QString &host, quint16 port);
    QString host() const { return m_host; }
    quint16 port() const { return m_port; }

    void setOnline(bool online);
    bool wantsOnline() const { return m_wantOnline; }
    bool isConnected() const;
    void sendRawLine(const QByteArray &line);
    QString statusText() const { return m_statusText; }

signals:
    void logLine(const QString &direction, const QString &text, bool isError);
    void stateChanged(bool connected, const QString &statusText);

private slots:
    void onConnected();
    void onDisconnected();
    void onError(QAbstractSocket::SocketError socketError);
    void onReadyRead();
    void tryReconnect();

private:
    void attemptConnect();
    void scheduleReconnect();
    void sendJson(const QJsonObject &message);
    void setStatusText(const QString &text);

    SimulatorEngine *m_engine = nullptr;
    QTcpSocket *m_socket = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    MessageFramer m_framer;
    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 45678;
    bool m_wantOnline = false;
    int m_retryDelayMs = 500;
    QString m_statusText = QStringLiteral("未上线");
};

} // namespace smartpet
