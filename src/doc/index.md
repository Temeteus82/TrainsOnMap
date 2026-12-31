# TrainsOnMap — C++ Source Reference

Reference documentation for the C++ sources under `src/`. TrainsOnMap is a Qt 6
desktop application that plots live Finnish train positions (Digitraffic feed) and
the national rail-track geometry on a Qt Quick map. The UI is pure QML; the C++
layer below provides the data services, models, and routing/geometry core that QML
binds to.

## Entry point

| File | Description |
|------|-------------|
| [main](main.md) | Startup sequence: creates `QGuiApplication`, sets identity/icon, loads the `TrainsOnMap` QML module, runs the event loop. |

## Networking / data ingest

| Class / File | Description |
|--------------|-------------|
| [DigitrafficClient](DigitrafficClient.md) | REST poller — bootstraps and 60 s-resyncs the full fleet from `train-locations/latest`, plus metadata/status/routes from `/live-trains`. Owns the `TrainListModel` and `StationListModel`. |
| [DigitrafficMqttClient](DigitrafficMqttClient.md) | Live MQTT-over-WebSocket stream of position deltas; upserts into the shared `TrainListModel` and re-emits per-train timetable messages. |
| [MqttCodec](MqttCodec.md) | Header-only `mqttwire` namespace — minimal MQTT 3.1.1 wire encoders/decoders (CONNECT/SUBSCRIBE/PUBLISH parsing). |
| [TrainDetailsService](TrainDetailsService.md) | On-demand detail backend — fetches a run's timetable + carriage composition, streams live updates, drives the detail panel. |
| [DigitrafficFormat](DigitrafficFormat.md) | Header-only `digitraffic` namespace — timestamp, station-name and delay-cause formatting, JSON parsing and input checks shared by the Digitraffic clients. |
| [NetworkDiagnostics](NetworkDiagnostics.md) | Header-only `netdiag` namespace — TLS-error logging for the four `QNetworkAccessManager` owners. Logs only; never ignores a certificate error. |

## Models (QML-bound)

| Class | Description |
|-------|-------------|
| [TrainListModel](TrainListModel.md) | `QAbstractListModel` of live trains; merges REST + MQTT, derives bearing, map-matches fixes, computes the status ring. |
| [TimetableModel](TimetableModel.md) | `QRangeModel` over `TimetableStop` gadgets — one stop per row, with derived journey progress. |
| [TimetableFilterModel](TimetableFilterModel.md) | `QSortFilterProxyModel` hiding non-stopping timing points so the timetable `ListView` virtualises. |
| [CompositionModel](CompositionModel.md) | `QRangeModel` over `CompositionVehicle` gadgets — the carriage-order strip. |

## Delay forecast

| Class / File | Description |
|--------------|-------------|
| [DelayPredictor](DelayPredictor.md) | Per-stop delay forecast: a learned Bayesian network (BIFXML) evaluated with aGrUM's `LazyPropagation`; plus `DelayBuckets.h`, the input/output discretisation shared with the trainer. Stubbed out without aGrUM. |

## Track geometry & routing core

| Class / File | Description |
|--------------|-------------|
| [TrackService](TrackService.md) | GUI-facing owner of the baked rail network; provides the Tier-1/Tier-2 map-matching (`matchToNetwork` / `matchOnRoute`, plus the `TrackMatch` / `RouteMatchRequest` value types). |
| [RailGraph](RailGraph.md) | Pure, Qt-Core-only Tier-2 core — geometry + topology + station crosswalk; Dijkstra routing, chainage-windowed projection, platform snapping. Unit-tested. |
| [Projection](Projection.md) | Header-only `tm35fin` namespace — EPSG:3067 → WGS84 datum conversion and the shared tangent-plane segment-matching helpers. |

## Without a page yet

These are documented only by the comments in their headers.

| Class | Description |
|-------|-------------|
| [StationBoardService](../StationBoardService.h) | Fetches the clicked station's arrivals and departures; refreshes every 45 s while open. |
| [StationBoardModel](../StationBoardModel.h) | `QRangeModel` of station board rows. |
| [StationListModel](../StationListModel.h) | `QRangeModel` of passenger stations for the map's station dots. |
| [TrainFilterModel](../TrainFilterModel.h) | `QSortFilterProxyModel` behind the sidebar's train list: category toggles and text search. |
| [FmiWeatherClient](../FmiWeatherClient.h) | FMI air temperatures for the optional weather overlay. |
| [WeatherStationModel](../WeatherStationModel.h) | `QRangeModel` of weather stations. |
| [FleetMetadata](../FleetMetadata.h) | Read-only view of `DigitrafficClient`'s station and delay-cause names, shared by two services. |

## Architecture at a glance

```
                 REST snapshot              MQTT deltas
              DigitrafficClient ───┐   ┌── DigitrafficMqttClient
                                   ▼   ▼
                            TrainListModel ──► map markers (MapItemView)
                                   │  ▲
                       map-match   │  │ matcher (TrackService)
                                   ▼  │
                             TrackService    (rails: MapLibre layer, rails.wgs84.geojson)
                                   │
                                RailGraph (routing/projection core)
                                   ▲ tm35fin (Projection.h)

   marker click ──► TrainDetailsService ──► TimetableModel ─►(TimetableFilterModel)─► panel
                          │            └──► CompositionModel ──────────────────────► carriage strip
                          └── live updates ◄── DigitrafficMqttClient.trainMessage
```

> AI assistance has been used to create this output.
