#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration>

#include "TrainListModel.h"

class QWebSocket;

/// Streams live train positions from the Digitraffic MQTT broker over a
/// WebSocket and upserts them into a TrainListModel.
///
/// Broker (https://www.digitraffic.fi/rautatieliikenne/):
///   wss://rata.digitraffic.fi:443/mqtt   (subprotocol "mqtt", no credentials)
///   topic: train-locations/<departureDate>/<trainNumber>   (subscribe with #)
///
/// Implements just enough MQTT 3.1.1 (see MqttCodec.h) — no external broker
/// library, so it builds against the LGPL Qt WebSockets module alone.
class DigitrafficMqttClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(TrainListModel *model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit DigitrafficMqttClient(QObject *parent = nullptr);
    ~DigitrafficMqttClient() override;

    TrainListModel *model() const { return m_model; }
    void setModel(TrainListModel *model);

    bool isActive() const { return m_active; }
    void setActive(bool active);

    bool isConnected() const { return m_connected; }
    QString status() const { return m_status; }

public slots:
    /// Subscribe to live updates for one train (topic trains/<date>/<number>/#),
    /// replacing any previous per-train subscription. Used by the detail panel.
    void subscribeTrain(const QString &departureDate, int trainNumber);
    /// Drop the current per-train subscription.
    void unsubscribeTrain();

signals:
    void modelChanged();
    void activeChanged();
    void connectedChanged();
    void statusChanged();

    /// Emitted for each PUBLISH on a trains/# topic (full running-train JSON).
    void trainMessage(const QByteArray &payload);

private:
    void openConnection();
    void closeConnection();
    void onSocketConnected();
    void onSocketDisconnected();
    void onBinaryMessage(const QByteArray &message);
    void dispatchPacket(quint8 type, quint8 flags, const QByteArray &body);
    void handleLocationPayload(const QByteArray &payload);
    void sendTrainSubscription();   ///< (re)subscribe to m_trainTopic if set & connected
    /// Abort a connection that stopped answering and schedule the reconnect.
    void dropConnection(const char *reason);
    void send(const QByteArray &packet);
    /// Next MQTT packet identifier. 0 is not a valid id in MQTT 3.1.1, so wrap
    /// back to 1 instead of through 0 after 65535 SUBSCRIBE/UNSUBSCRIBEs.
    quint16 nextPacketId()
    {
        const quint16 id = m_packetId++;
        if (m_packetId == 0)
            m_packetId = 1;
        return id;
    }
    void setConnected(bool connected);
    void setStatus(const QString &status);

    // tst_mqttclient points the client at a local broker and shortens its timers.
    friend class TestMqttClient;

    QWebSocket *m_socket = nullptr;
    QUrl m_brokerUrl;
    qint64 m_livenessMs;       ///< silence after which the link counts as half-open (CPP2-I5)
    QPointer<TrainListModel> m_model;   ///< not owned
    QTimer m_pingTimer;        ///< MQTT keep-alive
    QTimer m_reconnectTimer;   ///< retry after a drop while active
    QTimer m_handshakeTimer;   ///< open() to CONNACK deadline (CPP2-I5)
    QElapsedTimer m_lastRx;    ///< time since the broker last sent anything (CPP2-I5)
    int m_reconnectDelayMs;    ///< doubles per failed attempt, reset once live (CPP2-I6)
    quint16 m_locationsSubId = 0;   ///< packet id of the train-locations SUBSCRIBE (CPP2-I1)
    QByteArray m_rxBuffer;     ///< MQTT packets may span / share WebSocket frames
    QString m_trainTopic;      ///< current per-train subscription, e.g. trains/<date>/<n>/#
    quint16 m_packetId = 1;
    bool m_active = false;
    bool m_connected = false;
    QString m_status;
};
