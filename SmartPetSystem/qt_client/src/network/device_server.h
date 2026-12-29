#pragma once

#include "message_framer.h"

#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

namespace smartpet {

class DeviceServer : public QObject
{
    Q_OBJECT
public:
    explicit DeviceServer(QObject *parent = nullptr);
    ~DeviceServer() override;

    bool listen(const QString &host, quint16 port, QString *error = nullptr);
    void stop();
    bool isListening() const;
    quint16 port() const;
    QString host() const { return m_host; }
    int connectionCount() const { return m_sessions.size(); }
    QString peerFor(quint64 connId) const;

    bool sendJson(quint64 connId, const QJsonObject &message);
    bool sendRaw(quint64 connId, const QByteArray &data);
    void closeConnection(quint64 connId);

signals:
    void connectionOpened(quint64 connId, const QString &peer);
    void connectionClosed(quint64 connId);
    void messageReceived(quint64 connId, const QString &peer, const QJsonObject &root, const QByteArray &rawFrame);
    void frameRejected(quint64 connId, const QString &peer, const QByteArray &rawFrame,
                       const QString &errorCode, const QString &error);
    void listeningChanged(bool listening, const QString &endpoint);

private slots:
    void onNewConnection();

private:
    struct Session
    {
        quint64 id = 0;
        QTcpSocket *socket = nullptr;
        MessageFramer framer;
        QString peer;
        bool gpsTrackerSession = false;
    };

    void onReadyRead(quint64 connId);
    void onDisconnected(quint64 connId);
    Session *session(quint64 connId) const;

    QTcpServer *m_server = nullptr;
    QHash<quint64, Session *> m_sessions;
    quint64 m_nextId = 1;
    QString m_host;
    quint16 m_port = 0;
};

} // namespace smartpet
