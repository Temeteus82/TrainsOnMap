# DigitrafficClient

## 1. Class Overview

TrainsOnMap shows live Finnish train positions on a map. There are two data
paths for those positions: a REST snapshot that bootstraps and periodically
re-syncs the full fleet, and an MQTT stream that carries live deltas in between.
`DigitrafficClient` is the **REST** path.

It polls the Digitraffic `train-locations/latest` endpoint, decodes the
positions, and feeds them into a `TrainListModel` (which it owns and exposes via
its `model` property). On the same cycle it refreshes per-train *metadata* from
`/live-trains` — train type/category/line (for marker colour and labels), running
status (for the marker status ring) and scheduled routes (for Tier-2 matching) —
and, once at startup, loads the stations and the delay-cause names. Station
coordinates let a parked off-network train be pinned to the station it's booked at.

REST is the bootstrap-and-prune authority; it runs slowly (a 60 s resync) because
MQTT keeps positions fresh between cycles.

## 2. Project Structure and Dependencies

- **Declared in QML** (`Main.qml`) as `DigitrafficClient { id: trainClient;
  active: true; matcher: trackService }`. Its `model` is shared with
  `DigitrafficMqttClient` and bound to a train `MapItemView`.
- **Owns:** a `QNetworkAccessManager` (unless one is passed to the constructor, as
  the tests do), a `TrainListModel` and a `StationListModel` (children), and a
  `QTimer` resync clock.
- **Holds (not owned):** a `TrackService *matcher`.
- **Qt modules:** Qt6::Core (`QObject`, `QTimer`, `QDateTime`, `QHash`),
  Qt6::Network (`QNetworkAccessManager`/`QNetworkReply`/`QNetworkRequest`),
  Qt6::Qml (`QML_ELEMENT`).
- **Project-internal dependencies:** `TrainListModel` (the model it fills, plus
  the `TrainPosition`/`TrainKey`/`TrainStatus`/`TrainMeta`/`TrainRoute` value types and the
  `parseTrainLocation` helper), `TrackService` (the matcher), `RailGraph`
  (`canonicalRouteCodes`).

## 3. Class Hierarchy and Role

`DigitrafficClient : public QObject`. From `QObject` it gets the meta-object
system (signals/slots, properties) and parent-based ownership. Its role is the
REST polling controller: it owns the position model and orchestrates the
Digitraffic REST calls (positions, live-trains metadata, station and cause names),
mapping their JSON onto the model and the matcher.

## 4. Q_PROPERTY Declarations

| Property | Type | READ | WRITE | NOTIFY | Description |
|----------|------|------|-------|--------|-------------|
| `model` | `TrainListModel *` | `model` | — | — (`CONSTANT`) | The live-train list model, owned by the client. Read-only. |
| `stations` | `StationListModel *` | `stations` | — | — (`CONSTANT`) | Passenger stations for the map's clickable dots. Read-only. |
| `active` | `bool` | `isActive` | `setActive` | `activeChanged` | When set true, fetches immediately and starts the resync timer; false stops polling. |
| `status` | `QString` | `status` | — | `statusChanged` | Human-readable status (e.g. "Fetching train positions…", "123 trains • updated 14:05:09"). Read-only. |
| `loading` | `bool` | `isLoading` | — | `loadingChanged` | True while a `refresh()` round trip (positions and categories) is in flight. Read-only. |
| `punctuality` | `QString` | `punctuality` | — | `punctualityChanged` | Share of trains under 5 min late per category, from the `/live-trains` data. Empty until it first lands. Read-only. |
| `matcher` | `TrackService *` | `matcher` | `setMatcher` | `matcherChanged` | Optional rail-network matcher; when set, the model snaps and flags incoming GPS fixes against the track geometry. |

## 5. Enumerations

None.

## 6. Public Member Variables

None public.

## 7. Signals

#### void activeChanged()

Emitted when the `active` property flips.

#### void statusChanged()

Emitted when the `status` string changes.

#### void loadingChanged()

Emitted when `loading` flips, once per round trip.

#### void punctualityChanged()

Emitted when the `punctuality` summary changes.

#### void matcherChanged()

Emitted when the `matcher` is (re)assigned.

#### void stationNamesChanged()

Emitted when the station names have loaded.

#### void causeCategoryNamesChanged()

Emitted when either delay-cause name table has loaded.

## 8. Public Slots and Q_INVOKABLE Methods

#### void refresh()

Fetches the latest positions once, immediately (issues the `train-locations/latest`
GET and sets the status to "Fetching…"). Also calls `refreshCategories()` so
marker colours/statuses/routes are seeded alongside the position snapshot. Bound
to the resync timer and to the InfoPanel's Refresh button.

#### void refreshCategories()

Refreshes marker metadata (category/type/line), running status and scheduled
routes from `/live-trains`. Most cycles it pulls only version-deltas
(`?version=<max seen>`); a full snapshot is re-pulled at least every ~5 minutes to
bound memory and let the route cache evict departed trains. Called by `refresh()`.

## 9. Public Methods

#### TrainListModel *model() const

The model getter (also the `model` property).

#### bool isActive() const / void setActive(bool active)

Getter/setter for `active`. `setActive(true)` calls `refresh()` then starts the
timer; `setActive(false)` stops it.

#### QString status() const

The status getter.

#### TrackService *matcher() const / void setMatcher(TrackService *matcher)

Getter/setter for the optional matcher. The setter also forwards the matcher to
the model (`TrainListModel::setMatcher`) so both the REST and shared MQTT paths
snap through it.

#### stationNames() / causeCategoryNames() / detailedCauseCategoryNames() const

Code → display name maps, fetched once per launch and shared with
`TrainDetailsService` and `StationBoardService` through `FleetMetadata`. Empty until
the matching fetch lands.

## 10. Protected Virtual Methods / Event Handlers

None overridden. Private helpers do the JSON work: `handleReply` (positions),
`handleCategories` (metadata/status/routes, with a `full` flag), `fetchMetadata`
(the shared one-shot fetch for stations and the two delay-cause tables, retried
until it lands) with one `apply…` function per endpoint, and `setStatus`.
`applyStations` feeds the model's station coordinates and the `stationNames()` map
shared with `TrainDetailsService`; `stationNamesChanged` fires when it lands.

## 11. Ownership and Lifecycle

Parent-owned `QObject` (owned by the QML engine when declared in `Main.qml`). The
`QNetworkAccessManager` (when not passed in) and the two models are constructed
with `this` as parent, so Qt destroys them with the client. The `QTimer m_timer` is a value
member. Each `QNetworkReply` is `deleteLater()`-d in its finished handler. The
matcher is **not owned**: `m_matcher` is a `QPointer` to a sibling object declared
in QML.

## 12. Thread Safety

**GUI-thread only.** All network I/O uses the GUI-thread event loop (Qt Network's
asynchronous model); the reply handlers run on the GUI thread and touch the model
directly. There is no internal synchronisation and none is needed for the intended
single-threaded use.

## 13. QML Exposure

Registered with `QML_ELEMENT` (module `TrainsOnMap` 1.0), so QML can write
`DigitrafficClient {}`. From QML the app binds `active`, `matcher`, reads
`model`/`stations`/`status`/`loading`/`punctuality`, and calls `refresh()`.

## 14. Inter-Class Interactions

- **`TrainListModel`** (owned): receives `updateTrains` (REST snapshot merge),
  `setTrainMetadata`, `setTrainRoutes`, `setStationCoords`,
  and `setMatcher`.
- **`DigitrafficMqttClient`** shares this client's `model` (set in QML via
  `model: trainClient.model`), so REST and MQTT funnel into the same rows.
- **`TrackService`** (the matcher): receives `precomputeRoutes()` with the whole
  fleet's route sequences each metadata cycle.
- **`RailGraph::canonicalRouteCodes`** is used to canonicalise each route's
  station codes so the precompute key matches the overlay key.

## 15. External Communication

**Outbound HTTPS (REST), GUI-thread async.** Five Digitraffic endpoints
(`https://rata.digitraffic.fi`):

- `GET /api/v1/train-locations/latest/` — the full position snapshot, parsed as a
  JSON array of train-location objects.
- `GET /api/v1/live-trains[?version=N]` — per-train metadata, running status and
  scheduled `timeTableRows`; polled as version-deltas with periodic full resyncs.
- `GET /api/v1/metadata/stations` — station short-code → coordinate (for the
  model) and → name (exposed via `stationNames()` and consumed by
  `TrainDetailsService`), fetched once at startup.
- `GET /api/v1/metadata/cause-category-codes` and
  `GET /api/v1/metadata/detailed-cause-category-codes` — delay-cause code → Finnish
  name, fetched once at startup.

A failed metadata fetch is retried on the resync timer, with the gap doubling up to
8 cycles, and `status` names what is missing until it lands.

Every request sends a `Digitraffic-User` identification header
(`digitraffic::kUserAgent`, with the version from `PROJECT_VERSION`). The transfer
timeout is 15 s so a stalled request aborts rather than leaving the status stuck.
`Accept-Encoding` is deliberately **not** set by hand so Qt 6 can transparently
inflate gzip. Network/parse errors set an error status but otherwise leave the
last good data in place (markers keep their colours, parked-train snapping just
stays disabled). All `finished` callbacks fire on the GUI thread.
