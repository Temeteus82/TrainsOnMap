#include "DigitrafficMqttClient.h"
#include "MqttCodec.h"

#include <QHostAddress>
#include <QTest>
#include <QWebSocket>
#include <QWebSocketServer>

// Client-to-broker packet types MqttCodec has no enum value for.
constexpr quint8 kSubscribe = 8;
constexpr quint8 kPingReq = 12;

/// A broker on 127.0.0.1 that records what the client sends and answers only
/// when the test tells it to. One client connection at a time.
class FakeBroker : public QObject
{
    Q_OBJECT
public:
    FakeBroker()
    {
        m_server.setSupportedSubprotocols({QStringLiteral("mqtt")});
        QVERIFY(m_server.listen(QHostAddress::LocalHost));
        connect(&m_server, &QWebSocketServer::newConnection, this, [this] {
            peer = m_server.nextPendingConnection();
            ++connections;
            connect(peer, &QWebSocket::binaryMessageReceived, this,
                    [this](const QByteArray &p) { packets << p; });
            connect(peer, &QWebSocket::disconnected, this, [this] { ++disconnects; });
        });
    }

    QUrl url() const { return m_server.serverUrl(); }

    /// Packets of one MQTT type received so far (the client sends one per frame).
    QList<QByteArray> received(quint8 type) const
    {
        QList<QByteArray> out;
        for (const QByteArray &p : packets)
            if ((quint8(p.at(0)) >> 4) == type)
                out << p;
        return out;
    }

    static quint16 packetId(const QByteArray &packet)
    {
        int remaining = 0, lengthBytes = 0;
        mqttwire::decodeRemainingLength(packet, 1, remaining, lengthBytes);
        const int at = 1 + lengthBytes;
        return quint16((quint8(packet.at(at)) << 8) | quint8(packet.at(at + 1)));
    }

    void sendConnAck(quint8 rc = 0) { send({char(0x20), 0x02, 0x00, char(rc)}); }
    void sendSubAck(quint16 id, quint8 rc)
    {
        send({char(0x90), 0x03, char(id >> 8), char(id & 0xFF), char(rc)});
    }

    QWebSocket *peer = nullptr;
    QList<QByteArray> packets;
    int connections = 0;
    int disconnects = 0;

private:
    void send(std::initializer_list<char> bytes) { peer->sendBinaryMessage(QByteArray(bytes.begin(), int(bytes.size()))); }

    QWebSocketServer m_server{QStringLiteral("fake-broker"), QWebSocketServer::NonSecureMode};
};

/// Pins the client's broker-facing robustness (CPP2-I1/I5/I6): SUBACK return
/// codes, the CONNACK and liveness watchdogs, and the reconnect backoff.
/// Timers are shortened through friend access so nothing waits for real
/// keep-alive or backoff intervals.
class TestMqttClient : public QObject
{
    Q_OBJECT

private:
    static constexpr int kReconnectMinMs = 5000;    // mirrors DigitrafficMqttClient.cpp
    static constexpr int kReconnectMaxMs = 120000;

    static void start(DigitrafficMqttClient &client, FakeBroker &broker)
    {
        client.m_brokerUrl = broker.url();
        client.setActive(true);
        QTRY_COMPARE(broker.received(mqttwire::Connect).size(), 1);
    }

    /// CONNACK, then grant the train-locations SUBSCRIBE.
    static void goLive(DigitrafficMqttClient &client, FakeBroker &broker)
    {
        start(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper
        broker.sendConnAck();
        QTRY_COMPARE(broker.received(kSubscribe).size(), 1);
        const QByteArray sub = broker.received(kSubscribe).first();
        QVERIFY(sub.contains("train-locations/#"));
        broker.sendSubAck(FakeBroker::packetId(sub), 0x00);
        QTRY_COMPARE(client.status(), QStringLiteral("Live (MQTT)"));
    }

private slots:
    void grantedSubAckGoesLiveAndResetsBackoff()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        client.m_reconnectDelayMs = 40000;   // as if after a few failed attempts
        goLive(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper
        QVERIFY(client.isConnected());
        QCOMPARE(client.m_reconnectDelayMs, kReconnectMinMs);
    }

    void refusedSubAckReconnectsWithBackoff()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        client.m_reconnectDelayMs = 50;
        start(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper
        broker.sendConnAck();
        QTRY_COMPARE(broker.received(kSubscribe).size(), 1);
        QTest::ignoreMessage(QtWarningMsg,
                             "DigitrafficMqttClient: the broker refused train-locations/#");
        broker.sendSubAck(FakeBroker::packetId(broker.received(kSubscribe).first()), 0x80);

        QTRY_COMPARE(broker.disconnects, 1);
        QVERIFY(client.status() != QStringLiteral("Live (MQTT)"));
        QCOMPARE(client.m_reconnectDelayMs, 100);   // doubled for the next drop
        QTRY_COMPARE(broker.connections, 2);        // and it did come back
    }

    void refusedTrainSubAckKeepsTheSession()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        goLive(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper

        client.subscribeTrain(QStringLiteral("2026-12-18"), 1);
        QTRY_COMPARE(broker.received(kSubscribe).size(), 2);
        const QByteArray sub = broker.received(kSubscribe).last();
        QVERIFY(sub.contains("trains/2026-12-18/1/#"));
        QTest::ignoreMessage(QtWarningMsg,
                             "DigitrafficMqttClient: the broker refused the train subscription");
        broker.sendSubAck(FakeBroker::packetId(sub), 0x80);

        QTest::qWait(100);
        QCOMPARE(client.status(), QStringLiteral("Live (MQTT)"));
        QVERIFY(client.isConnected());
        QCOMPARE(broker.disconnects, 0);
    }

    void missingConnAckDrops()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        client.m_handshakeTimer.setInterval(100);
        client.m_reconnectDelayMs = 50;
        QTest::ignoreMessage(QtWarningMsg,
                             "DigitrafficMqttClient: dropping the connection: no CONNACK from the broker");
        start(client, broker);   // and never answer
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper

        QTRY_COMPARE(broker.disconnects, 1);
        QVERIFY(!client.isConnected());
        QTRY_COMPARE(broker.connections, 2);
        client.setActive(false);
    }

    void silentBrokerDrops()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        client.m_livenessMs = 100;
        client.m_pingTimer.setInterval(50);
        goLive(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper

        QTest::ignoreMessage(QtWarningMsg,
                             "DigitrafficMqttClient: dropping the connection: "
                             "no data from the broker within the keep-alive window");
        // The client keeps pinging; the broker never answers.
        QTRY_VERIFY(!broker.received(kPingReq).isEmpty());
        QTRY_COMPARE(broker.disconnects, 1);
        QVERIFY(!client.isConnected());
        QCOMPARE(client.status(), QStringLiteral("Reconnecting…"));
    }

    void backoffStopsAtTheCap()
    {
        FakeBroker broker;
        DigitrafficMqttClient client;
        client.m_handshakeTimer.setInterval(50);
        client.m_reconnectDelayMs = 100000;
        QTest::ignoreMessage(QtWarningMsg,
                             "DigitrafficMqttClient: dropping the connection: no CONNACK from the broker");
        start(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper

        QTRY_VERIFY(client.m_reconnectTimer.isActive());
        QCOMPARE(client.m_reconnectTimer.interval(), 100000);
        QCOMPARE(client.m_reconnectDelayMs, kReconnectMaxMs);
        client.setActive(false);
        QCOMPARE(client.m_reconnectDelayMs, kReconnectMinMs);
    }

    /// The payload is valid PINGRESPs, so only the WebSocket cap can object.
    void oversizedMessageDrops_data()
    {
        QTest::addColumn<int>("bytes");
        QTest::addColumn<bool>("singleFrame");
        QTest::addColumn<bool>("dropped");
        QTest::newRow("under the cap") << (2 << 20) << false << false;
        QTest::newRow("message over the cap") << (5 << 20) << false << true;
        QTest::newRow("frame over the cap") << (5 << 20) << true << true;
    }
    void oversizedMessageDrops()
    {
        QFETCH(int, bytes);
        QFETCH(bool, singleFrame);
        QFETCH(bool, dropped);
        FakeBroker broker;
        DigitrafficMqttClient client;
        goLive(client, broker);
        if (QTest::currentTestFailed())
            return;   // a failed check in a helper only returns from the helper
        client.m_reconnectDelayMs = 50;

        if (singleFrame)
            broker.peer->setOutgoingFrameSize(quint64(bytes));
        broker.peer->sendBinaryMessage(QByteArray("\xD0\x00", 2).repeated(bytes / 2));
        if (dropped) {
            QTRY_COMPARE(broker.connections, 2);   // dropped, and it came back
        } else {
            QTest::qWait(300);
            QCOMPARE(broker.disconnects, 0);
            QVERIFY(client.isConnected());
        }
    }

    void survivesItsModel()
    {
        DigitrafficMqttClient client;
        auto *model = new TrainListModel;
        client.setModel(model);
        delete model;
        QCOMPARE(client.model(), nullptr);
    }
};

QTEST_MAIN(TestMqttClient)
#include "tst_mqttclient.moc"
