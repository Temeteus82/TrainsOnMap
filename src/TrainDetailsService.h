#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

#include "CompositionModel.h"
#include "DelayPredictor.h"
#include "DigitrafficClient.h"
#include "DigitrafficMqttClient.h"
#include "FleetMetadata.h"
#include "RailGraph.h"
#include "TimetableModel.h"

class QNetworkAccessManager;
class QNetworkReply;
class QJsonObject;

/// Fetches a single train's timetable on demand and resolves station codes to
/// names (shared from DigitrafficClient's one-shot /metadata/stations fetch via
/// the `fleet` property; codes fall back to themselves until it's wired/loaded).
/// Drives the timetable detail panel.
///
/// Endpoint (https://www.digitraffic.fi/rautatieliikenne/):
///   GET /api/v1/trains/{departureDate}/{trainNumber}  -> [ { ...timeTableRows } ]
class TrainDetailsService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(TimetableModel *model READ model CONSTANT)
    Q_PROPERTY(CompositionModel *composition READ composition CONSTANT)
    Q_PROPERTY(bool hasComposition READ hasComposition NOTIFY compositionChanged)
    Q_PROPERTY(QString compositionSummary READ compositionSummary NOTIFY compositionChanged) ///< "6 cars · 178 m · max 200 km/h"
    Q_PROPERTY(QString compositionLeg READ compositionLeg NOTIFY compositionChanged)         ///< "Helsinki → Joensuu"
    Q_PROPERTY(int compositionSectionCount READ compositionSectionCount NOTIFY compositionChanged) ///< >1 when the consist changes en route
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString title READ title NOTIFY selectionChanged)        ///< e.g. "IC 55027"
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY selectionChanged)  ///< e.g. "Long-distance · VR"
    Q_PROPERTY(int trainNumber READ trainNumber NOTIFY selectionChanged)
    Q_PROPERTY(QString departureDate READ departureDate NOTIFY selectionChanged)
    Q_PROPERTY(bool cancelled READ cancelled NOTIFY selectionChanged)
    /// Ordered station short codes of the selected train (matches the route key
    /// used by TrackService.routePolyline for the debug overlay).
    Q_PROPERTY(QStringList routeStations READ routeStations NOTIFY routeStationsChanged)
    Q_PROPERTY(DigitrafficMqttClient *stream READ stream WRITE setStream NOTIFY streamChanged)
    /// Source of the station code -> name map (its one-shot /metadata/stations
    /// fetch), so the endpoint isn't fetched twice at startup.
    Q_PROPERTY(DigitrafficClient *fleet READ fleet WRITE setFleet NOTIFY fleetChanged)
    /// True when a delay model is loaded (aGrUM build + embedded network), i.e.
    /// upcoming stops can carry a `delayForecast`.
    Q_PROPERTY(bool forecastAvailable READ forecastAvailable CONSTANT)

public:
    /// `net` is the manager every request is issued through. Defaulted to
    /// nullptr — and then owned — so QML's `TrainDetailsService {}` still works;
    /// tests pass their own to drive replies in a chosen order (C1).
    explicit TrainDetailsService(QObject *parent = nullptr,
                                 QNetworkAccessManager *net = nullptr);

    TimetableModel *model() const { return m_model; }
    CompositionModel *composition() const { return m_composition; }
    bool hasComposition() const { return m_hasComposition; }
    QString compositionSummary() const { return m_compositionSummary; }
    QString compositionLeg() const { return m_compositionLeg; }
    int compositionSectionCount() const { return m_compositionSectionCount; }
    DigitrafficMqttClient *stream() const { return m_stream; }
    void setStream(DigitrafficMqttClient *stream);
    DigitrafficClient *fleet() const { return m_fleet; }
    void setFleet(DigitrafficClient *fleet);
    bool hasSelection() const { return m_hasSelection; }
    bool isLoading() const { return m_loading; }
    QString status() const { return m_status; }
    QString title() const { return m_title; }
    QString subtitle() const { return m_subtitle; }
    int trainNumber() const { return m_trainNumber; }
    QString departureDate() const { return m_departureDate; }
    bool cancelled() const { return m_cancelled; }
    bool forecastAvailable() const { return m_predictor.isAvailable(); }

    /// Fills `delayForecast` on every upcoming booked, non-cancelled stop from
    /// what the timetable says so far: the delay at the last point with an
    /// actual time, the latest reported cause, and each target's own scheduled
    /// time. Clears it everywhere else. Static and public so it can be tested
    /// against a fixture network without a network round trip.
    static void applyForecasts(QVector<TimetableStop> &stops, const DelayPredictor &predictor,
                               const QString &trainCategory, const QString &trainType);
    QStringList routeStations() const
    {
        // Build the overlay key through the same canonicaliser DigitrafficClient
        // uses for the precompute key — skip empties AND collapse consecutive
        // duplicates — so the two '|'-joined keys can't diverge and silently miss
        // (R8, the robust form of #10: an empty code adjacent to a repeated one
        // previously left a duplicate here that the precompute key didn't have).
        QStringList raw;
        raw.reserve(m_stops.size());
        for (const TimetableStop &s : m_stops)
            raw.push_back(s.stationShortCode);
        return RailGraph::canonicalRouteCodes(raw);
    }

public slots:
    /// Show the timetable for a given run. departureDate is "YYYY-MM-DD".
    void show(int trainNumber, const QString &departureDate);
    /// Hide the detail panel and clear the model.
    void clear();

signals:
    void selectionChanged();
    void loadingChanged();
    void statusChanged();
    void streamChanged();
    void fleetChanged();
    void routeStationsChanged();
    void compositionChanged();

private:
    void onStationNames();   ///< pull the fleet's name map; re-resolve loaded stops
    void onCauseCategoryNames();   ///< pull the fleet's cause-category map; re-resolve loaded stops
    void handleTrain(QNetworkReply *reply);
    void applyTrainObject(const QJsonObject &train, bool live);  ///< header + stops
    void fetchComposition(int trainNumber, const QString &departureDate, quint64 request);
    void handleComposition(QNetworkReply *reply);
    void clearComposition();             ///< reset carriage state + notify
    int currentSectionIndex() const;     ///< the consist section for the leg the train is on
    void updateCompositionSection();     ///< show that section if it isn't the one shown
    QString compositionLegText() const;  ///< "Helsinki → Joensuu" from the stored leg codes
    void onStreamTrainMessage(const QByteArray &payload);        ///< live MQTT update
    void rebuildStops();                 ///< re-resolve names + push to model
    void setLoading(bool loading);
    void setStatus(const QString &status);

    QNetworkAccessManager *m_net = nullptr;
    TimetableModel *m_model = nullptr;
    CompositionModel *m_composition = nullptr;
    QPointer<DigitrafficMqttClient> m_stream;
    QPointer<DigitrafficClient> m_fleet;

    DelayPredictor m_predictor;               ///< unavailable without aGrUM or a model
    QString m_trainCategory;                  ///< of the selected run, for the forecast
    QString m_trainType;
    FleetMetadata m_meta;                     ///< reads `fleet`'s shared name/cause maps
    QVector<TimetableStop> m_stops;           ///< last fetched stops (codes resolved lazily)

    bool m_hasSelection = false;
    bool m_loading = false;
    QString m_status;
    QString m_title;
    QString m_subtitle;
    int m_trainNumber = 0;
    QString m_departureDate;
    bool m_cancelled = false;
    /// Bumped by show() and clear(); a reply is current only if it carries the
    /// latest value. Matching by (trainNumber, departureDate) let a re-tap of the
    /// same train, or show/clear/show, land the first reply early (CPP2-I9).
    quint64 m_request = 0;

    // ---- Carriage composition (fetched once per selection) ------------------
    /// One leg of the run with a fixed consist; a split or join starts a new one.
    struct CompositionSection {
        QString begin;                        ///< station short codes of the leg
        QString end;
        QVector<CompositionVehicle> vehicles;
        QString summary;                      ///< "6 cars · 160 m · max 220 km/h"
    };
    QVector<CompositionSection> m_sections;   ///< every section of the selected run
    int m_sectionIndex = -1;                  ///< the one currently in the model; -1 = none
    bool m_hasComposition = false;
    QString m_compositionSummary;   ///< "6 cars · 178 m · max 200 km/h"
    QString m_compositionLeg;       ///< the shown section's leg, resolved to names
    QString m_compositionBegin;     ///< the leg's station codes, kept so it can be
    QString m_compositionEnd;       ///<   re-resolved when names load late (R3-L2)
    int m_compositionSectionCount = 0;
};
