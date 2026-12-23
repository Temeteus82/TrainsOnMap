#pragma once

#include "DigitrafficFormat.h"
#include "TrackService.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QGeoCoordinate>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QVariantMap>
#include <QVector>
#include <QtQmlIntegration>

/// Live running status for a train, from the bulk /live-trains poll. Combined
/// with each train's position age + speed to pick a marker status ring.
struct TrainStatus {
    int delayMinutes = 0;   ///< delay at the most recently passed stop
    bool cancelled = false;
    bool running = false;   ///< runningCurrently
    bool known = false;     ///< false until /live-trains has reported this train

    // Needed to detect which rows a status refresh actually changed (CPP-W9).
    friend bool operator==(const TrainStatus &a, const TrainStatus &b)
    {
        return a.delayMinutes == b.delayMinutes && a.cancelled == b.cancelled
            && a.running == b.running && a.known == b.known;
    }
};

/// A train is "late" from this many minutes behind schedule: the amber ring
/// starts here, and the punctuality line counts anything below it as on time.
/// One constant so the two can't disagree about a train exactly on it (CPP2-I4).
inline constexpr int kLateMinutes = 5;

/// A single decoded train position from the Digitraffic train-locations feed.
struct TrainPosition {
    int trainNumber = 0;
    QString departureDate;       ///< "YYYY-MM-DD"; identifies the run for timetable lookups
    QGeoCoordinate coordinate;   ///< WGS84 (lat, lon)
    double speed = 0.0;          ///< km/h
    QDateTime timestamp;         ///< UTC report time
    int accuracy = -1;           ///< GPS uncertainty radius in metres; -1 if unreported
};

/// A train's scheduled path, from /live-trains' timeTableRows: the ordered
/// station short codes (used to resolve the route polyline + nearest stop) plus
/// the booked commercialTrack per stopping station (used for platform snapping).
struct TrainRoute {
    QStringList codes;
    /// RailGraph::routeKey(codes), built once with the route so the matcher
    /// doesn't re-join the codes on every fix (CPP2-I7). May be empty.
    QString key;
    QHash<QString, QString> commercialTrack;
};

/// Digitraffic identifies a train run by the pair (departureDate, trainNumber),
/// NOT by trainNumber alone — numbers are reused every day, and the same number
/// can run under two departure dates at once (e.g. an overnight service still in
/// motion past midnight alongside today's instance). Every per-train map is keyed
/// on this composite so the two runs never collide.
struct TrainKey {
    QString departureDate;
    int trainNumber = 0;

    bool operator==(const TrainKey &other) const noexcept
    {
        return trainNumber == other.trainNumber && departureDate == other.departureDate;
    }
};

inline size_t qHash(const TrainKey &key, size_t seed = 0) noexcept
{
    return qHashMulti(seed, key.departureDate, key.trainNumber);
}

inline TrainKey keyOf(const TrainPosition &pos)
{
    return { pos.departureDate, pos.trainNumber };
}

/// Parse one train-locations object (same JSON shape over REST and MQTT).
inline TrainPosition parseTrainLocation(const QJsonObject &o)
{
    TrainPosition tp;
    tp.trainNumber = o.value(QStringLiteral("trainNumber")).toInt();
    tp.departureDate = o.value(QStringLiteral("departureDate")).toString();
    const QJsonArray c = o.value(QStringLiteral("location")).toObject()
                             .value(QStringLiteral("coordinates")).toArray();
    if (c.size() >= 2 && c.at(0).isDouble() && c.at(1).isDouble()) {
        // GeoJSON order is [longitude, latitude]; QGeoCoordinate takes (lat, lon).
        // A null/string/bool element converts to 0.0 and (0,0) is *valid* — a
        // marker 7000 km off the network that poisons the neighbour scan — so
        // type-check and bbox-reject here; on failure the coordinate stays
        // invalid and both call sites already gate on isValid().
        const double lat = c.at(1).toDouble();
        const double lon = c.at(0).toDouble();
        if (digitraffic::inFinlandBox(lat, lon))
            tp.coordinate = QGeoCoordinate(lat, lon);
    }
    tp.speed = o.value(QStringLiteral("speed")).toDouble();
    tp.timestamp = QDateTime::fromString(o.value(QStringLiteral("timestamp")).toString(),
                                         Qt::ISODateWithMs);
    // accuracy is the GPS uncertainty radius (m); absent on some fixes → -1.
    tp.accuracy = o.value(QStringLiteral("accuracy")).toInt(-1);
    return tp;
}

/// List model of live trains, consumed by a QML MapItemView.
///
/// Supports both a bulk replace (REST snapshot) and per-train upserts (MQTT
/// stream). Instances are owned by DigitrafficClient and exposed via its
/// `model` property; QML cannot construct one directly.
class TrainListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Obtain via DigitrafficClient.model")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    /// Explicit underlying type: the values cross the QML/meta-object boundary as
    /// ints, and pinning it keeps adding a role from changing the enum's size.
    enum Role : int {
        TrainNumberRole = Qt::UserRole + 1,
        DepartureDateRole, ///< "YYYY-MM-DD", needed for the timetable endpoint
        CoordinateRole,   ///< QGeoCoordinate, bind directly to MapQuickItem.coordinate
        SpeedRole,        ///< km/h
        BearingRole,      ///< degrees, derived from successive positions
        TimestampRole,
        CategoryRole,     ///< "Commuter" / "Long-distance" / "Cargo" / … (broad class)
        TrainTypeRole,    ///< "IC" / "S" / "PYO" / "HL" / "T" / … (drives marker colour)
        CommuterLineRole, ///< "R" / "Z" / "U" / … commuter line letter, "" if none
        RingStateRole,    ///< "green"/"amber"/"red"/"stale"/"none" — marker status ring
        DelayMinutesRole, ///< live delay at the last passed stop (pairs a number with the ring colour)
        AccuracyRole,     ///< GPS uncertainty radius in metres; -1 if unreported
        TrackOffsetRole,  ///< metres from the nearest rail (map-matched); -1 if not matched yet
        NearestNeighborRole, ///< metres to the nearest other live train; -1 if none. Drives
                             ///< label declutter near a busy terminus (e.g. Helsinki).
    };

    explicit TrainListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_rows.size(); }

    /// Merge a REST snapshot: upsert every fetched train, then prune trains
    /// missing from it once they've aged past a grace window. Merges rather than
    /// replaces so concurrent MQTT updates aren't clobbered and markers don't
    /// flicker.
    void updateTrains(const QVector<TrainPosition> &trains);

    /// Insert or update a single train in place (MQTT stream); only the changed
    /// row is touched, so existing markers don't flicker.
    void upsertTrain(const TrainPosition &train);

    /// Supply (date,number) -> type, -> category and -> commuter-line maps (e.g.
    /// from /live-trains). Markers are coloured by type/category and labelled by
    /// line/type; existing rows repaint on change.
    void setTrainMetadata(const QHash<TrainKey, QString> &types,
                          const QHash<TrainKey, QString> &categories,
                          const QHash<TrainKey, QString> &commuterLines);

    /// Supply (date,number) -> live running status (delay / cancelled / running),
    /// e.g. from /live-trains. Drives the marker status ring; existing rows
    /// repaint on change.
    void setTrainStatuses(const QHash<TrainKey, TrainStatus> &statuses);

    /// Re-evaluate every row's status ring and emit for the ones that changed.
    ///
    /// The ring is partly a function of *wall-clock time* — a position older than
    /// kStalePositionSecs reads as stale — but QML binds the role once and only
    /// re-reads on a dataChanged naming it. So a train that stops reporting keeps
    /// its old colour until something else pokes the row (review CPP-I2). The
    /// metadata/status setters and updateTrains() call this as part of their own
    /// pass; DigitrafficClient also calls it when a poll *fails*, which is exactly
    /// when no other path would.
    void refreshRingStates();

    /// Set the rail-network map-matcher used to snap/flag incoming GPS fixes.
    /// Optional: with none set, positions are stored raw. Not owned.
    void setMatcher(const TrackService *matcher) { m_matcher = matcher; }

    /// Supply station short-code -> WGS84 coordinate (from /metadata/stations).
    /// Used to pin a stopped, off-network train to the station it's booked at.
    void setStationCoords(const QHash<QString, QGeoCoordinate> &coords) { m_stationCoords = coords; }

    /// Supply (date,number) -> scheduled route (station codes + per-stop platform)
    /// from /live-trains' timeTableRows. Drives Tier-2 route-constrained matching
    /// and platform snapping, plus the Tier-1 nearest-station fallback.
    void setTrainRoutes(const QHash<TrainKey, TrainRoute> &routes) { m_routeByKey = routes; }

    /// Diagnostics for the route-matched position of one train (for the debug
    /// overlay / detail panel): { rawLat, rawLon, snapLat, snapLon, offset,
    /// tunniste, onRoute, accuracy }. Empty map if the train isn't present.
    Q_INVOKABLE QVariantMap matchInfoFor(int trainNumber, const QString &departureDate) const;

signals:
    void countChanged();

private:
    struct Row {
        TrainPosition pos;
        double bearing = 0.0;
        double trackOffsetMeters = -1.0;  ///< raw fix's distance to nearest rail; -1 if unmatched
        double nearestNeighborMeters = -1.0;  ///< distance to nearest other live train; -1 if none
        QGeoCoordinate rawCoordinate;     ///< unsnapped fix (for the debug overlay)
        QString matchedTunniste;          ///< track OID the fix matched, "" if none
        double chainage = -1.0;           ///< 1-D route position carried across fixes
        bool onRoute = false;             ///< last fix matched the scheduled route
        int outlierStreak = 0;            ///< consecutive rejected teleport fixes

        // Denormalised from the side tables at write time (setTrainMetadata /
        // setTrainStatuses / insert), so data() is a plain member read instead
        // of ~7 TrainKey hashes per delegate repaint (CPP-W11), and so a
        // refresh knows which rows actually changed (CPP-W9).
        QString category;                 ///< "Commuter" / "Long-distance" / ...
        QString trainType;                ///< "IC" / "S" / "HL" / ...
        QString commuterLine;             ///< commuter line letter, "" if none
        TrainStatus status;               ///< live running status
        QString ringState;                ///< last emitted marker ring; see restampRing()
    };

    /// The single upsert funnel for every position update, REST or MQTT. Drops
    /// a stale update (older timestamp than the row it would overwrite), else
    /// inserts or updates the row in place.
    void applyOne(const TrainPosition &train);

    /// Rebuild trainNumber -> row index after rows are removed.
    void reindex();

    /// Emit dataChanged for `roles` over each contiguous run of rows flagged in
    /// `changed` — the delta-only replacement for the whole-model bursts the
    /// metadata/status setters used to fire (CPP-W9).
    void emitChangedRuns(const QVector<bool> &changed, const QList<int> &roles);

    /// Recompute nearestNeighborMeters for every row (O(n^2) over the live
    /// fleet). Only called once per REST snapshot in updateTrains() — cheap at
    /// that cadence, and MQTT single-train upserts don't move a parked train
    /// (the case this matters for, e.g. a terminus) enough to need it live.
    void recomputeNearestNeighbors();

    /// Bearing from `prev` (the row's last coordinate) to `coordinate`, or
    /// `fallback` (the row's current bearing) when either is invalid or the
    /// train moved under a metre.
    static double bearingFor(const QGeoCoordinate &prev, const QGeoCoordinate &coordinate,
                             double fallback);

    /// Short code of the nearest scheduled station to `fix` within the snap radius
    /// (for platform snapping and the off-network station pin), or "" when the
    /// train has no known route, no station coords are loaded, or none is close
    /// enough.
    QString nearestRouteStationCode(const TrainKey &key, const QGeoCoordinate &fix) const;

    QVector<Row> m_rows;
    QHash<TrainKey, int> m_indexByKey;        ///< (date,number) -> row index
    QHash<TrainKey, QString> m_categoryByNumber; ///< (date,number) -> category
    QHash<TrainKey, QString> m_typeByNumber;     ///< (date,number) -> train type
    QHash<TrainKey, QString> m_lineByNumber;     ///< (date,number) -> commuter line letter
    QHash<TrainKey, TrainStatus> m_statusByNumber; ///< (date,number) -> live running status
    QHash<QString, QGeoCoordinate> m_stationCoords; ///< station short code -> coord
    QHash<TrainKey, TrainRoute> m_routeByKey;       ///< (date,number) -> scheduled route

    QPointer<const TrackService> m_matcher;   ///< snaps/flags GPS fixes; not owned

    /// Resolve the status-ring state for a row from its position + cached status.
    QString ringStateFor(const Row &row) const;

    /// Recompute `row.ringState`; true when it changed and the row needs emitting.
    bool restampRing(Row &row);

    /// Drop rows whose last fix is older than kAbandonedSecs, at most once a
    /// minute. Snapshot-driven pruning lives in updateTrains() and so runs only on
    /// the REST path; if REST stays down while MQTT keeps working — independent
    /// transports with independent failure modes — nothing ever removes a row, and
    /// the midnight departureDate rollover mints a fresh key set daily (CPP-I5).
    void pruneAbandonedRows();

    QDateTime m_lastAbandonSweep;   ///< rate-limits pruneAbandonedRows()
};
