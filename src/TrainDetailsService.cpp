#include "TrainDetailsService.h"

#include "DigitrafficClient.h"
#include "DigitrafficFormat.h"
#include "DigitrafficMqttClient.h"
#include "NetworkDiagnostics.h"

#include <QFile>
#include <QTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {
QString estimate(const QJsonObject &row, const QString &scheduled)
{
    const QString est = digitraffic::localTime(digitraffic::bestKnownTime(row));
    return est == scheduled ? QString() : est;   // only surface when it differs
}

// Build merged timing points from timeTableRows — every station the train
// passes, with ARRIVAL+DEPARTURE rows folded into one entry. Each point is
// tagged `stopping` (a booked stop) or not (passed through); the UI hides the
// non-stopping ones until the user asks to see all timing points.
QVector<TimetableStop> buildStops(const QJsonArray &rows)
{
    QVector<TimetableStop> stops;
    int current = -1;

    for (const QJsonValue &rv : rows) {
        const QJsonObject row = rv.toObject();

        const QString code = row.value(QStringLiteral("stationShortCode")).toString();
        if (current < 0 || stops[current].stationShortCode != code) {
            TimetableStop s;
            s.stationShortCode = code;
            stops.push_back(s);
            current = stops.size() - 1;
        }

        TimetableStop &s = stops[current];
        const QString sched = digitraffic::localTime(row.value(QStringLiteral("scheduledTime")).toString());
        const bool isArrival = row.value(QStringLiteral("type")).toString() == QLatin1String("ARRIVAL");

        const QDateTime schedUtc = digitraffic::parseIso(row.value(QStringLiteral("scheduledTime")).toString());
        if (isArrival) {
            s.scheduledArrivalUtc = schedUtc;
            s.scheduledArrival = sched;
            s.estimatedArrival = estimate(row, sched);
        } else {
            s.scheduledDepartureUtc = schedUtc;
            s.scheduledDeparture = sched;
            s.estimatedDeparture = estimate(row, sched);
        }

        // Departure delay is the more useful headline; fall back to arrival.
        const int diff = row.value(QStringLiteral("differenceInMinutes")).toInt();
        if (!isArrival || s.delayMinutes == 0)
            s.delayMinutes = diff;

        if (row.value(QStringLiteral("cancelled")).toBool())
            s.cancelled = true;

        // Delay cause (top-level + detailed category; a row rarely carries more
        // than one cause). Departure preferred over arrival, mirroring
        // delayMinutes above.
        const QJsonArray causes = row.value(QStringLiteral("causes")).toArray();
        if (!causes.isEmpty() && (!isArrival || s.causeCode.isEmpty())) {
            const QJsonObject cause = causes.first().toObject();
            const QString code = cause.value(QStringLiteral("categoryCode")).toString();
            if (!code.isEmpty()) {
                s.causeCode = code;
                s.causeDetailedCode = cause.value(QStringLiteral("detailedCategoryCode")).toString();
            }
        }

        const QString track = row.value(QStringLiteral("commercialTrack")).toString();
        if (!track.isEmpty())
            s.track = track;

        if (row.value(QStringLiteral("commercialStop")).toBool())
            s.sawCommercial = true;
        if (row.value(QStringLiteral("trainStopping")).toBool())
            s.sawTrainStopping = true;
        // A recorded actualTime means the train has been here — drives journey
        // progress (the `passed`/`isNext` flags computed in TimetableModel).
        if (!row.value(QStringLiteral("actualTime")).toString().isEmpty()) {
            s.sawActual = true;
            if (!isArrival)
                s.departed = true;
        }
    }

    // Decide which points are "stops". Prefer commercial passenger stops; if the
    // run has none (e.g. freight), fall back to any booked stopping point; if it
    // has neither, treat everything as a stop so the panel is never empty.
    bool anyCommercial = false;
    bool anyStopping = false;
    for (const TimetableStop &s : stops) {
        anyCommercial = anyCommercial || s.sawCommercial;
        anyStopping = anyStopping || s.sawTrainStopping;
    }
    for (TimetableStop &s : stops)
        s.stopping = anyCommercial ? s.sawCommercial
                                   : (anyStopping ? s.sawTrainStopping : true);

    return stops;
}

// Curated, passenger-facing amenities for a wagon (the API also carries smoking/
// video/luggage flags; these four are the ones worth a glance at boarding time).
QStringList wagonAmenities(const QJsonObject &w)
{
    QStringList a;
    if (w.value(QStringLiteral("catering")).toBool())   a << QStringLiteral("Catering");
    if (w.value(QStringLiteral("disabled")).toBool())   a << QStringLiteral("Accessible");
    if (w.value(QStringLiteral("playground")).toBool()) a << QStringLiteral("Family");
    if (w.value(QStringLiteral("pet")).toBool())        a << QStringLiteral("Pet");
    return a;
}

// Flatten one journeySection's locomotives + wagons into a single list ordered by
// physical position (API `location`) — the carriage order a passenger walks past.
QVector<CompositionVehicle> buildVehicles(const QJsonObject &section)
{
    QVector<CompositionVehicle> vehicles;

    for (const QJsonValue &lv : section.value(QStringLiteral("locomotives")).toArray()) {
        const QJsonObject l = lv.toObject();
        CompositionVehicle cv;
        cv.position = l.value(QStringLiteral("location")).toInt();
        cv.locomotive = true;
        cv.vehicleType = l.value(QStringLiteral("locomotiveType")).toString();
        cv.powerType = l.value(QStringLiteral("powerType")).toString();
        vehicles.push_back(cv);
    }

    for (const QJsonValue &wv : section.value(QStringLiteral("wagons")).toArray()) {
        const QJsonObject w = wv.toObject();
        CompositionVehicle cv;
        cv.position = w.value(QStringLiteral("location")).toInt();
        cv.locomotive = false;
        const int sales = w.value(QStringLiteral("salesNumber")).toInt();
        cv.label = sales > 0 ? QString::number(sales) : QString();
        cv.vehicleType = w.value(QStringLiteral("wagonType")).toString();
        cv.amenities = wagonAmenities(w);
        vehicles.push_back(cv);
    }

    std::sort(vehicles.begin(), vehicles.end(),
              [](const CompositionVehicle &a, const CompositionVehicle &b) {
                  return a.position < b.position;
              });
    return vehicles;
}
}

TrainDetailsService::TrainDetailsService(QObject *parent, QNetworkAccessManager *net)
    : QObject(parent)
    , m_net(net ? net : new QNetworkAccessManager(this))
    , m_model(new TimetableModel(this))
    , m_composition(new CompositionModel(this))
{
    m_net->setTransferTimeout(digitraffic::kRequestTimeout);
    netdiag::logSslErrors(m_net, "TrainDetailsService");

    // The learned network (scripts/train_delay_model.py), embedded only in aGrUM
    // builds that have one; otherwise the forecast simply stays off.
    // TRAINSONMAP_DELAY_MODEL points at another .bifxml instead — for trying a
    // freshly trained network without rebuilding.
    const QString model = qEnvironmentVariable("TRAINSONMAP_DELAY_MODEL",
                                               QStringLiteral(":/models/delay.bifxml"));
    if (DelayPredictor::isCompiledIn() && QFile::exists(model))
        m_predictor.loadFile(model);
}

void TrainDetailsService::applyForecasts(QVector<TimetableStop> &stops,
                                         const DelayPredictor &predictor,
                                         const QString &trainCategory,
                                         const QString &trainType)
{
    for (TimetableStop &s : stops)
        s.delayForecast.clear();
    if (!predictor.isAvailable() || stops.isEmpty())
        return;

    // "Now" is the last timing point (booked or passed through) with an actual
    // time; before departure there is none and the current delay is unknown.
    int current = -1;
    for (int i = 0; i < stops.size(); ++i)
        if (stops[i].sawActual)
            current = i;

    DelayEvidence base;
    base.trainCategory = trainCategory;
    base.trainType = trainType;
    QDateTime reference;   // scheduled time the train is "at", for ahead_min
    if (current >= 0) {
        const TimetableStop &c = stops[current];
        base.curDelayMinutes = c.delayMinutes;
        reference = c.departed && c.scheduledDepartureUtc.isValid() ? c.scheduledDepartureUtc
                  : (c.scheduledArrivalUtc.isValid() ? c.scheduledArrivalUtc : c.scheduledDepartureUtc);
        for (int i = current; i >= 0; --i) {
            if (!stops[i].causeCode.isEmpty()) {
                base.causeCode = stops[i].causeCode;
                break;
            }
        }
    } else {
        reference = stops.first().scheduledDepartureUtc;
    }

    for (int j = current + 1; j < stops.size(); ++j) {
        TimetableStop &t = stops[j];
        if (!t.stopping || t.cancelled)
            continue;
        DelayEvidence ev = base;
        ev.targetScheduled = t.scheduledArrivalUtc.isValid() ? t.scheduledArrivalUtc
                                                             : t.scheduledDepartureUtc;
        if (reference.isValid() && ev.targetScheduled.isValid())
            ev.aheadMinutes = std::max<qint64>(0, reference.secsTo(ev.targetScheduled) / 60);
        t.delayForecast = predictor.predict(ev);
    }
}

void TrainDetailsService::onStationNames()
{
    if (m_meta.stationsLoaded() && !m_stops.isEmpty())
        rebuildStops();   // a timetable arrived before the names did
    // Likewise the consist's leg, resolved when the composition landed (R3-L2).
    const QString leg = compositionLegText();
    if (leg != m_compositionLeg) {
        m_compositionLeg = leg;
        emit compositionChanged();
    }
}

QString TrainDetailsService::compositionLegText() const
{
    if (m_compositionBegin.isEmpty() && m_compositionEnd.isEmpty())
        return {};
    return QStringLiteral("%1 → %2").arg(m_meta.stationLabel(m_compositionBegin),
                                         m_meta.stationLabel(m_compositionEnd));
}

void TrainDetailsService::onCauseCategoryNames()
{
    if (m_meta.causesLoaded() && !m_stops.isEmpty())
        rebuildStops();   // a timetable arrived before the cause map did
}

void TrainDetailsService::show(int trainNumber, const QString &departureDate)
{
    // Remote-sourced, spliced into two URL paths and the MQTT topic filter
    // below — only a strict yyyy-MM-dd may pass (W8).
    if (!digitraffic::isDepartureDate(departureDate)) {
        setStatus(QStringLiteral("No departure date for train %1").arg(trainNumber));
        return;
    }

    m_trainNumber = trainNumber;
    m_departureDate = departureDate;
    m_hasSelection = true;
    m_title = QStringLiteral("Train %1").arg(trainNumber);
    m_subtitle.clear();
    m_cancelled = false;
    // Drop the old stops *before* announcing the new selection: QML re-pins and
    // redraws routeStations on selectionChanged, and would otherwise pick up the
    // previous train's route. If this timetable then fails, nothing would
    // correct it (CPP2-C2).
    const bool hadRoute = !m_stops.isEmpty();
    m_stops.clear();
    m_model->clear();
    emit selectionChanged();
    if (hadRoute)
        emit routeStationsChanged();

    setLoading(true);
    setStatus(QStringLiteral("Loading timetable…"));

    const QUrl url(QStringLiteral("https://rata.digitraffic.fi/api/v1/trains/%1/%2")
                       .arg(departureDate)
                       .arg(trainNumber));
    QNetworkRequest req{url};
    req.setRawHeader("Digitraffic-User", digitraffic::kUserAgent);
    QNetworkReply *reply = m_net->get(req);
    // Tag the reply with the request it was issued for, as fetchComposition
    // does below: two GETs on one manager can finish out of order, so a slow
    // timetable reply for a superseded selection must not overwrite the panel
    // now on screen — nor clear the spinner for the request still in flight
    // (C1). Per request, not per run, so a re-tap of the same train counts too
    // (CPP2-I9).
    const quint64 request = ++m_request;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, request] {
                if (request == m_request)
                    handleTrain(reply);
                else
                    reply->deleteLater();   // stale selection — drop it
            });

    // Carriage order is static per run — fetch it once alongside the timetable.
    clearComposition();
    fetchComposition(trainNumber, departureDate, request);

    // Also stream live updates for this train (delays/estimates) over MQTT.
    if (m_stream)
        m_stream->subscribeTrain(departureDate, trainNumber);
}

void TrainDetailsService::handleTrain(QNetworkReply *reply)
{
    reply->deleteLater();
    setLoading(false);

    if (reply->error() != QNetworkReply::NoError) {
        setStatus(QStringLiteral("Timetable error: %1").arg(reply->errorString()));
        return;
    }

    const auto trains = digitraffic::parseArray(reply->readAll(), "trains");
    if (!trains || trains->isEmpty()) {
        setStatus(QStringLiteral("No timetable for train %1").arg(m_trainNumber));
        return;
    }

    applyTrainObject(trains->first().toObject(), /*live=*/false);
}

void TrainDetailsService::applyTrainObject(const QJsonObject &train, bool live)
{
    // Header: prefer a commuter line label (e.g. "U"), else "<type> <number>".
    const QString line = train.value(QStringLiteral("commuterLineID")).toString();
    const QString type = train.value(QStringLiteral("trainType")).toString();
    const QString title = line.isEmpty() ? QStringLiteral("%1 %2").arg(type).arg(m_trainNumber)
                                         : QStringLiteral("%1 (%2)").arg(line).arg(m_trainNumber);
    const QString category = train.value(QStringLiteral("trainCategory")).toString();
    m_trainCategory = category;
    m_trainType = type;
    const QString op = train.value(QStringLiteral("operatorShortCode")).toString().toUpper();
    const QString subtitle = QStringLiteral("%1 · %2").arg(category, op);
    const bool cancelled = train.value(QStringLiteral("cancelled")).toBool();

    // Only announce a *selection* change when the header actually changed. A live
    // MQTT refresh re-applies the same header every few seconds, and QML treats
    // selectionChanged as "a different train is now shown": Main.qml resets the
    // breadcrumb trail on it, so emitting unconditionally meant the trail could
    // never fill for the one train the user is watching (C2).
    if (title != m_title || subtitle != m_subtitle || cancelled != m_cancelled) {
        m_title = title;
        m_subtitle = subtitle;
        m_cancelled = cancelled;
        emit selectionChanged();
    }

    const QJsonArray rows = train.value(QStringLiteral("timeTableRows")).toArray();
    // Likewise for the route: it is fixed for the run, but routeStationsChanged
    // re-pins it and rebuilds the whole overlay polyline (boxing every vertex
    // into a QVariantList), so compare the canonicalised codes before emitting.
    const QStringList previousRoute = routeStations();
    m_stops = buildStops(rows);
    if (routeStations() != previousRoute)
        emit routeStationsChanged();

    int stopCount = 0;
    for (const TimetableStop &s : m_stops)
        if (s.stopping)
            ++stopCount;

    rebuildStops();
    updateCompositionSection();   // the train may have just left a split/join station
    setStatus(live ? QStringLiteral("%1 stops · live %2")
                         .arg(stopCount)
                         // Locale's own short time, like every other one (R3-L4).
                         .arg(QLocale::system().toString(QTime::currentTime(),
                                                         QLocale::ShortFormat))
                   : QStringLiteral("%1 stops").arg(stopCount));
}

void TrainDetailsService::fetchComposition(int trainNumber, const QString &departureDate,
                                           quint64 request)
{
    const QUrl url(QStringLiteral("https://rata.digitraffic.fi/api/v1/compositions/%1/%2")
                       .arg(departureDate)
                       .arg(trainNumber));
    QNetworkRequest req{url};
    req.setRawHeader("Digitraffic-User", digitraffic::kUserAgent);
    QNetworkReply *reply = m_net->get(req);
    // Tag the reply with the request it was issued for: a slow composition reply
    // for a superseded selection must not overwrite the consist now on screen.
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, request] {
                if (request == m_request)
                    handleComposition(reply);
                else
                    reply->deleteLater();   // stale selection — drop it
            });
}

void TrainDetailsService::handleComposition(QNetworkReply *reply)
{
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        // A 404 just means this run has no stock data (common for commuter/freight);
        // leave the strip hidden rather than surfacing an error.
        clearComposition();
        return;
    }

    // The endpoint returns a single object; parseObject tolerates the array form.
    const auto comp = digitraffic::parseObject(reply->readAll(), "compositions");
    if (!comp) {
        clearComposition();
        return;
    }

    const QJsonArray sections = comp->value(QStringLiteral("journeySections")).toArray();
    if (sections.isEmpty()) {
        clearComposition();
        return;
    }

    // A run that splits or joins en route has one section per leg (S 9 is twelve
    // cars from Helsinki and six after Kouvola). Keep them all, and show the one
    // for the leg the train is on; updateCompositionSection() moves on as the
    // timetable records departures.
    m_sections.clear();
    m_sections.reserve(sections.size());
    for (const QJsonValue &sv : sections) {
        const QJsonObject section = sv.toObject();
        CompositionSection cs;
        cs.vehicles = buildVehicles(section);
        cs.begin = section.value(QStringLiteral("beginTimeTableRow")).toObject()
                       .value(QStringLiteral("stationShortCode")).toString();
        cs.end = section.value(QStringLiteral("endTimeTableRow")).toObject()
                     .value(QStringLiteral("stationShortCode")).toString();

        int wagons = 0;
        for (const CompositionVehicle &cv : cs.vehicles)
            if (!cv.locomotive)
                ++wagons;
        const int totalLen = section.value(QStringLiteral("totalLength")).toInt();
        const int maxSpeed = section.value(QStringLiteral("maximumSpeed")).toInt();
        QStringList parts;
        parts << (wagons == 1 ? QStringLiteral("1 car") : QStringLiteral("%1 cars").arg(wagons));
        if (totalLen > 0)
            parts << QStringLiteral("%1 m").arg(totalLen);
        if (maxSpeed > 0)
            parts << QStringLiteral("max %1 km/h").arg(maxSpeed);
        cs.summary = parts.join(QStringLiteral(" · "));
        m_sections.push_back(std::move(cs));
    }

    m_compositionSectionCount = m_sections.size();
    m_sectionIndex = -1;   // force the first apply
    updateCompositionSection();
}

int TrainDetailsService::currentSectionIndex() const
{
    // The last section whose first station the train has departed from; the
    // first section until then (and while no timetable has loaded).
    int current = 0;
    for (int i = 1; i < m_sections.size(); ++i) {
        const QString &begin = m_sections.at(i).begin;
        const bool left = std::any_of(m_stops.cbegin(), m_stops.cend(),
                                      [&begin](const TimetableStop &s) {
                                          return s.departed && s.stationShortCode == begin;
                                      });
        if (left)
            current = i;
    }
    return current;
}

void TrainDetailsService::updateCompositionSection()
{
    if (m_sections.isEmpty())
        return;
    const int index = currentSectionIndex();
    if (index == m_sectionIndex)
        return;
    m_sectionIndex = index;

    const CompositionSection &cs = m_sections.at(index);
    m_composition->setVehicles(cs.vehicles);
    m_compositionSummary = cs.summary;
    m_compositionBegin = cs.begin;
    m_compositionEnd = cs.end;
    m_compositionLeg = compositionLegText();
    m_hasComposition = !cs.vehicles.isEmpty();
    emit compositionChanged();
}

void TrainDetailsService::clearComposition()
{
    const bool had = m_hasComposition || !m_compositionSummary.isEmpty()
                     || !m_compositionLeg.isEmpty() || m_compositionSectionCount != 0;
    m_composition->clear();
    m_sections.clear();
    m_sectionIndex = -1;
    m_hasComposition = false;
    m_compositionSummary.clear();
    m_compositionLeg.clear();
    m_compositionBegin.clear();
    m_compositionEnd.clear();
    m_compositionSectionCount = 0;
    if (had)
        emit compositionChanged();
}

void TrainDetailsService::onStreamTrainMessage(const QByteArray &payload)
{
    if (!m_hasSelection || payload.isEmpty())
        return;
    // MQTT publishes a single object; parseObject tolerates an array just in case.
    const auto train = digitraffic::parseObject(payload, "trains stream");
    if (!train)
        return;
    if (train->value(QStringLiteral("trainNumber")).toInt() != m_trainNumber
        || train->value(QStringLiteral("departureDate")).toString() != m_departureDate)
        return;   // not the run currently shown

    // applyTrainObject overwrites the header and the whole stop list
    // unconditionally, and buildStops({}) is empty — so a *partial* live payload
    // that parses and matches the run would silently blank a correctly loaded
    // timetable, with no error and no way back short of reselecting the train
    // (W12). Require the rows before letting it replace anything; dropping it
    // leaves the last good state on screen, as the weather client already does
    // for its own partial-response case.
    if (train->value(QStringLiteral("timeTableRows")).toArray().isEmpty())
        return;
    applyTrainObject(*train, /*live=*/true);
}

void TrainDetailsService::rebuildStops()
{
    QVector<TimetableStop> resolved = m_stops;
    for (TimetableStop &s : resolved) {
        s.stationName = m_meta.stationLabel(s.stationShortCode);
        s.causeText = m_meta.causeText(s.causeCode, s.causeDetailedCode);
    }
    applyForecasts(resolved, m_predictor, m_trainCategory, m_trainType);
    m_model->setStops(std::move(resolved));
}

void TrainDetailsService::clear()
{
    if (!m_hasSelection)
        return;
    m_hasSelection = false;
    ++m_request;   // any in-flight reply is now stale
    m_trainNumber = 0;
    m_departureDate.clear();
    m_title.clear();
    m_subtitle.clear();
    m_cancelled = false;
    m_trainCategory.clear();
    m_trainType.clear();
    m_stops.clear();
    m_model->clear();
    clearComposition();
    // An in-flight timetable request is now stale and its reply will be dropped
    // (C1), so nothing else will lower this — do it here rather than leaving the
    // panel's BusyIndicator spinning until the next selection.
    setLoading(false);
    setStatus({});
    emit selectionChanged();
    emit routeStationsChanged();

    if (m_stream)
        m_stream->unsubscribeTrain();
}

void TrainDetailsService::setFleet(DigitrafficClient *fleet)
{
    if (m_fleet == fleet)
        return;
    if (m_fleet)
        disconnect(m_fleet, nullptr, this, nullptr);
    m_fleet = fleet;
    m_meta.setFleet(fleet);
    if (m_fleet) {
        connect(m_fleet, &DigitrafficClient::stationNamesChanged,
                this, &TrainDetailsService::onStationNames);
        onStationNames();   // the names may have loaded before we were wired up
        connect(m_fleet, &DigitrafficClient::causeCategoryNamesChanged,
                this, &TrainDetailsService::onCauseCategoryNames);
        onCauseCategoryNames();   // the cause map may have loaded before we were wired up
    }
    emit fleetChanged();
}

void TrainDetailsService::setStream(DigitrafficMqttClient *stream)
{
    if (m_stream == stream)
        return;
    if (m_stream)
        disconnect(m_stream, nullptr, this, nullptr);
    m_stream = stream;
    if (m_stream) {
        connect(m_stream, &DigitrafficMqttClient::trainMessage,
                this, &TrainDetailsService::onStreamTrainMessage);
    }
    emit streamChanged();
}

void TrainDetailsService::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void TrainDetailsService::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}
