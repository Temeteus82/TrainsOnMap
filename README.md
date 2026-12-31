# TrainsOnMap

A Qt6 desktop app that shows **live Finnish train positions** and **railway track
geometry** on an interactive map, using the open
[Digitraffic railway API](https://www.digitraffic.fi/rautatieliikenne/) from Fintraffic.

Live trains appear out of the box. The app supports light/dark/auto theming and a
keyboard-accessible UI, with a clean split between a C++ networking/model backend
and a QML map front-end, plus clearly marked extension points.

## Features

- **Muted vector basemap with light/dark theming** — CARTO *Positron* /
  *Dark Matter* vector tiles rendered by the MapLibre plugin
  (maplibre-native-qt), so the coloured trains and rails stay the focus. The
  styles ship with the app (`resources/styles`), so the map and rails come up
  even offline. No API key or account is needed.
  An **Appearance** toggle (Auto / Light / Dark) reskins the whole app — basemap,
  overlays, and markers — through the `Theme` singleton; *Auto* follows the
  desktop colour scheme.
- **Live train markers** streamed over **MQTT** (push, real-time), seeded by one
  REST snapshot at startup; **coloured by train type** like juliadata.fi
  (S/Pendolino = green, IC = red, PYO/night = navy, commuter = green,
  cargo = navy, other = grey) and rotated to heading. Type/number/km-h labels sit
  on a contrast pill and appear once zoomed in (dots only at country scale); the
  selected train gets a highlight ring. A status dot shows the live connection.
- **Accessible, themeable UI** — role-based colour tokens and a shared type scale
  (`Theme` / `TypeScale` singletons); keyboard-focusable controls with visible
  focus rings; colour-blind-safe train state (colour **and** ring **and** text);
  a reduced-motion opt-out; and crisp, theme-recolourable icons (`AppIcon`).
- **Click a train** to open a timetable panel: stops, scheduled vs. estimated
  arrival/departure times, live delay (with its **cause category**, e.g.
  "Onnettomuus", resolved from `/metadata/cause-category-codes`), and track,
  with station codes resolved to names from the metadata API. While open, the
  panel **updates live** from the MQTT `trains/#` topic (scoped to the selected
  train). Selecting a train also draws a short fading **breadcrumb trail** of
  its recent matched positions.
- **Track geometry** for the whole network, drawn by MapLibre as one GeoJSON
  source and line layer from a **pre-baked national snapshot embedded in the
  binary** (`scripts/bake_rails.py` → `:/data/rails.wgs84.geojson`; the EPSG:3067
  `rails.geojson.qz` blob feeds the map-matching `RailGraph`) — no infra-api
  fetch at launch. A sidebar **legend + toggle** can hide sidings/yards
  (running lines always show); a **train-type filter** (Commuter / Long-distance /
  Cargo) can hide whole marker categories.
- **Per-stop delay forecast** (optional build, see [Delay forecast](#delay-forecast-optional-agrum)) —
  each upcoming booked stop in the timetable panel gets a small on-time /
  3–10 min / 10+ min bar with the same split as text, e.g. "70% on time · 8%
  10+ min". It comes from a Bayesian network learned offline from Digitraffic
  history (`scripts/train_delay_model.py`, pyAgrum) and evaluated in the app
  with the [aGrUM](https://agrum.gitlab.io) C++ library. Inputs: the delay at
  the last point the train has passed, minutes ahead, train category/type,
  time of day, weekday/weekend, season, and the reported delay cause.
- **Searchable train list** — the keyboard and screen-reader way to select a train,
  showing the same categories as the map.
- **Station board** — click a station dot for its arrivals and departures, refreshed
  every 45 s while open.
- **Weather overlay** (optional) — air temperatures from FMI open data.
- Clean split between a **C++ networking/model backend** and a **QML map UI**.

## Architecture

```text
main.cpp                    Bootstraps the QML engine, loads TrainsOnMap/Main.qml
│
├─ DigitrafficClient   (C++) REST train-locations/latest snapshot + live-trains
│   │                        metadata every 60 s → TrainListModel; station names and
│   │                        delay causes once at startup
│   ├─ TrainListModel  (C++) QAbstractListModel of live trains (roles: coordinate,
│   │                        trainNumber, speed, bearing, ringState, …); merges the
│   │                        snapshot, per-train upsert for the MQTT stream
│   └─ StationListModel (C++) Passenger stations for the clickable map dots
│
├─ DigitrafficMqttClient (C++) MQTT 3.1.1 over WebSocket (MqttCodec.h); subscribes
│                            to train-locations/# (upserts into TrainListModel) and,
│                            per selection, trains/<date>/<n>/# (emits trainMessage)
│
├─ TrackService        (C++) Loads the baked rails.geojson.qz blob into a RailGraph
│                            once at startup for map matching (spatial grid) and
│                            Tier-2 route matching (Dijkstra over reconstructed topology)
│
├─ TrainDetailsService (C++) On click, fetches /trains/{date}/{number}, resolves
│   │                        station codes via /metadata/stations → TimetableModel;
│   │                        then applies live trainMessage updates for that train
│   ├─ TimetableModel  (C++) QRangeModel of merged stops (arr/dep, delay, track);
│   │                        TimetableFilterModel hides points passed without stopping
│   ├─ CompositionModel (C++) QRangeModel of the train's carriages
│   └─ DelayPredictor  (C++) Per-stop delay forecast (aGrUM; a stub without it)
│
├─ StationBoardService (C++) Arrivals/departures of the clicked station
│   └─ StationBoardModel (C++) QRangeModel of board rows
│
├─ FmiWeatherClient    (C++) FMI air temperatures, fetched only while the overlay is on
│   └─ WeatherStationModel (C++) QRangeModel of weather stations
│
├─ TrainFilterModel    (C++) QSortFilterProxyModel over TrainListModel: category
│                            toggles + free-text search, sorted by train number.
│                            Backs the train list (the keyboard/AT path to selection)
│
└─ qml/
    ├─ Main.qml             Map + MapItemView layers + InfoPanel + TrainDetailPanel
    ├─ TrainMarker.qml      Clickable MapQuickItem delegate for one train
    ├─ InfoPanel.qml        Floating status/controls card (incl. Appearance toggle)
    ├─ TrainListPanel.qml   Searchable, keyboard-operable list of the live fleet
    ├─ TrainDetailPanel.qml Slide-in timetable for the selected train
    ├─ StationBoardPanel.qml Departure board for a clicked station
    ├─ Card.qml             Shared panel surface: radius, border, padding, shadow
    ├─ IconButton.qml       Shared icon-only button with tooltip and focus ring
    ├─ CollapseButton.qml   IconButton with a chevron, for the collapsible cards
    ├─ ThinScrollBar.qml    Shared themed scrollbar
    ├─ ToggleRow.qml        Shared labelled switch, focusable with a focus ring
    ├─ Theme.qml            Singleton: light/dark/auto palette (incl. the train
    │                       marker palette + its dark branch) + map basemap style
    ├─ TypeScale.qml        Singleton: modular type scale (caption/body/subhead/title)
    └─ AppIcon.qml          Canvas line-art icons (train / close / refresh / chevron),
                            theme-tinted
```

C++ types are registered to QML via `QML_ELEMENT` under the `TrainsOnMap` module,
so `DigitrafficClient` and `TrackService` are instantiated declaratively in QML.

## Data sources & endpoints

| Data | Endpoint | Notes |
|------|----------|-------|
| Train positions (seed) | `GET https://rata.digitraffic.fi/api/v1/train-locations/latest/` | JSON array; `location` is a GeoJSON Point `[lon, lat]`, plus `speed`, `trainNumber`, `departureDate`, `timestamp`. Fetched at startup, then every 60 s to resync and prune. |
| Train positions (live) | `wss://rata.digitraffic.fi:443/mqtt`, topic `train-locations/#` | MQTT 3.1.1 over WebSocket (subprotocol `mqtt`, no credentials). Each PUBLISH payload is the same JSON shape as one REST element. |
| Train type/category | `GET https://rata.digitraffic.fi/api/v1/live-trains` | `trainNumber` → `trainType` (`IC` / `S` / `PYO` / …) and `trainCategory` for marker colour, plus delays and routes. Polled every 60 s for changes (`?version=`), with a full snapshot every 5 min. |
| Timetable (initial) | `GET https://rata.digitraffic.fi/api/v1/trains/{departureDate}/{trainNumber}` | Single-element array; `timeTableRows` are ARRIVAL/DEPARTURE entries with `scheduledTime`, `liveEstimateTime`, `actualTime`, `differenceInMinutes`, `commercialStop`, `commercialTrack`. |
| Timetable (live) | `wss://rata.digitraffic.fi:443/mqtt`, topic `trains/<date>/<number>/#` | Subscribed only while a train is selected; each PUBLISH is the full running-train object, re-applied to the open panel. |
| Station names | `GET https://rata.digitraffic.fi/api/v1/metadata/stations` | Maps `stationShortCode` → `stationName`; fetched once and cached. |
| Delay causes | `GET https://rata.digitraffic.fi/api/v1/metadata/cause-category-codes` and `…/detailed-cause-category-codes` | Cause code → Finnish name; fetched once and cached. |
| Carriages | `GET https://rata.digitraffic.fi/api/v1/compositions/{departureDate}/{trainNumber}` | Fetched when a train is selected; a 404 means no stock data. |
| Station board | `GET https://rata.digitraffic.fi/api/v1/live-trains/station/{code}` | Fetched when a station is clicked, then every 45 s while the board is open. |
| Weather | `GET https://opendata.fmi.fi/wfs` | FMI open data, not Digitraffic. Every 10 min, only while the overlay is on. |
| Track geometry (baked) | `GET https://rata.digitraffic.fi/infra-api/latest/raiteet.geojson?bbox=…` — **build time only** | GeoJSON FeatureCollection of LineString/MultiLineString in **EPSG:3067**. The full network is 10+ MB, so `scripts/bake_rails.py` tiles the national extent in EPSG:3067, merges/de-dupes features by `tunniste`, and commits the compressed `rails.geojson.qz` blob the app embeds. **Not fetched at runtime** — loaded once at startup. |

Every Digitraffic request — and the MQTT WebSocket handshake — sends a `Digitraffic-User`
header identifying this client, as
[Digitraffic asks](https://www.digitraffic.fi/ohjeet/). It comes from one shared
constant, `digitraffic::kUserAgent` in [`src/DigitrafficFormat.h`](src/DigitrafficFormat.h);
change it there to your own app id.

Digitraffic also asks for gzip, but **don't set `Accept-Encoding` by hand** — Qt 6
advertises it and inflates the response transparently, and a manual header turns
that off, so every reply then parses as raw gzip and fails silently. (That was a
real bug here: marker metadata never applied. See `CHANGES.md`.)

### Coordinate reference system

The infra-api returns track geometry in **EPSG:3067 (ETRS-TM35FIN)** — projected
metres, *not* WGS84 — and interprets the `bbox` parameter in that same CRS. The
bbox tiling and forward projection now happen offline in `scripts/bake_rails.py`,
and the baked blob keeps its coordinates in EPSG:3067. So at runtime the app only:

- inverse-projects every baked coordinate back to WGS84 for map matching, once at
  startup while parsing the blob ([`RailGraph::loadFromJson`](src/RailGraph.cpp)).

The map itself draws `rails.wgs84.geojson`, a WGS84 copy from the same bake.

The transform lives in [`src/Projection.h`](src/Projection.h) (Snyder Transverse
Mercator, sub-metre accurate; ETRS89 ≈ WGS84 here). Train positions, by contrast,
already come as WGS84 GeoJSON Points and need no transform, and live map-matching
works in a local metric frame (no full EPSG:3067 round-trip per fix).

## Prerequisites

- **Qt 6.12 (LTS) or newer** with the `Quick`, `Qml`, `QuickControls2`, `Network`,
  `Positioning`, `Location`, `WebSockets`, and `Concurrent` modules (Qt Location
  provides the `Map` the MapLibre plugin renders into; the *Auto* theme follows the desktop colour scheme,
  and the reduced-motion setting persists via `QtCore`'s `Settings`).
- **[maplibre-native-qt](https://github.com/maplibre/maplibre-native-qt) 4.x**
  (the vector basemap), built and installed (`cmake --install … --prefix <dir>`)
  against the same Qt kit. Add `<dir>` to `CMAKE_PREFIX_PATH`, or pass
  `-DQMapLibre_DIR=<dir>/lib/cmake/QMapLibre` with presets that pin the Qt path.
  The app renders with whichever backend MapLibre was built for (OpenGL, Vulkan
  or Metal). **OpenGL is the default on Windows, Vulkan on Linux**, Metal on
  macOS: build MapLibre with upstream's `Windows-OpenGL` / `Linux-Vulkan` /
  `macOS` preset. On Linux the `Linux-Vulkan` preset works as-is, distro
  `vulkan-headers` included (`QT_ROOT_DIR=/usr cmake --preset Linux-Vulkan` for
  a system Qt); `Linux-OpenGL` is the fallback for machines without a Vulkan
  driver (VMs, RDP sessions).

  Windows uses OpenGL because MapLibre's Vulkan backend lags on Windows PCs
  where the CPU can map all of VRAM (AMD Smart Access Memory / Resizable BAR).
  `BufferResource::update` compares each per-frame buffer update against the
  buffer's mapped contents with `memcmp`, and those buffers sit in VRAM, so
  every compare reads uncached over PCIe. On an RX 6900 XT (2026-12-04) that
  kept Qt's render thread at ~95% of a core and made zooming and selecting
  trains lag. Removing the compare in a local MapLibre build brought it down to
  ~7% and made Vulkan smooth. It is reported as
  [maplibre-native#5201](https://github.com/maplibre/maplibre-native/issues/5201);
  OpenGL stays the default until a fix ships. Vulkan is
  smooth on Linux (Mesa RADV) on the same card. `Windows-Vulkan` needs the
  [Vulkan SDK](https://vulkan.lunarg.com/sdk/home#windows) and MapLibre
  configured with
  `-DVulkan_INCLUDE_DIR=<mlq>/vendor/maplibre-native/vendor/Vulkan-Headers/include`.
  Without that, it crashes on the first render
  ([details](docs/upstream-issue-maplibre-vulkan-headers.md)).
- **CMake ≥ 3.22**, **Ninja**, and a C++17 compiler (MSVC 2022 or the bundled
  llvm-mingw / MinGW on Windows; GCC or Clang on Linux/macOS).

> Qt Location is an optional component in the Qt installer — make sure
> **Qt Positioning** and **Qt Location** are ticked for your kit.
>
> The live feed uses MQTT over a *secure* WebSocket and needs no `QtMqtt` module
> (it's a small built-in client in [`src/MqttCodec.h`](src/MqttCodec.h) +
> `DigitrafficMqttClient`). If the `wss://` connection fails with a TLS error,
> ensure a Qt TLS backend is available (Schannel on Windows, or OpenSSL DLLs on
> the `PATH`); the app still shows the REST seed snapshot regardless.

## Build & run

The toolchain per platform is pinned in [`CMakePresets.json`](CMakePresets.json)
— **Clang** on Linux/macOS, and **MSVC 2022** or **LLVM/Clang** on Windows — and
each preset builds into its own folder under `build/` with the executable in a
`bin/` subfolder.
Point Qt at your kit by exporting `CMAKE_PREFIX_PATH` once (a system Qt is found
automatically and needs no export).

On Windows the **`windows-llvm`** preset (Qt's bundled llvm-mingw Clang + `lld`,
Release) is the recommended default; `windows-msvc` (VS 2022) is also supported.
The `windows-llvm` and `windows-msvc` presets build **Release**; the Linux/macOS
presets build **Debug** (override with `-DCMAKE_BUILD_TYPE=…` if needed).
`windows-llvm-qt612` is `windows-llvm` with the Qt path pinned to
`D:/Qt/6.12.1/llvm-mingw_64`; edit it if your kit lives somewhere else.

### Tests only

The tests need neither MapLibre nor the Gui, Quick and Location modules, so they
can be built on their own. This is what CI runs
([`.github/workflows/ci.yml`](.github/workflows/ci.yml)) on every push to `main`
and every pull request:

```bash
cmake -S . -B build/tests -G Ninja -DTRAINSONMAP_BUILD_APP=OFF
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

### Delay forecast (optional, aGrUM)

Off by default (`TRAINSONMAP_WITH_AGRUM=OFF`): the app then builds exactly as
before and shows no forecasts. aGrUM (LGPLv3 or MIT; used here under MIT) needs
C++20 and is not in any package manager, so build its BN module once into a
prefix. Only the `trainsonmap_bayes` library is compiled as C++20 and sees aGrUM's
headers; the rest of the project stays C++17.

```bash
git clone --depth 1 --branch 3.4.0 https://gitlab.com/agrumery/aGrUM.git ~/opt/src/aGrUM
cmake -S ~/opt/src/aGrUM -B ~/opt/src/aGrUM/build-static -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DBUILD_SHARED_LIBS=OFF -DBUILD_BASE=ON -DBUILD_BN=ON -DUSE_OPENMP=OFF -DGUM_THREADS=stl \
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_PREFIX=$HOME/opt/agrum
# On macOS also pass -DCMAKE_OSX_DEPLOYMENT_TARGET=14.4, to match the app.
cmake --build ~/opt/src/aGrUM/build-static && cmake --install ~/opt/src/aGrUM/build-static
```

Then add `-DTRAINSONMAP_WITH_AGRUM=ON` (and `-DAGRUM_PREFIX=…` if it isn't
`~/opt/agrum`) when configuring. Use the same compiler as the app.

The network itself is the committed `resources/models/delay.bifxml`, with its
training window and held-out metrics in `delay.meta.json`. To retrain it (pyAgrum
in a venv outside the repo; the downloaded days are cached in `build/delay-cache/`):

```bash
python3 -m venv ~/opt/venv-pyagrum && ~/opt/venv-pyagrum/bin/pip install pyagrum pandas
~/opt/venv-pyagrum/bin/python -I scripts/train_delay_model.py --days 365
```

The script writes the model only if it beats two baselines on held-out days:
"delay persists", meaning P(target | current delay) alone, and the plain
marginal. For a trial run, `--out DIR` writes both files to `DIR` and leaves the
committed model alone.

To bring the model up to date later, run `--update`. It reads the committed
window from `delay.meta.json`, slides it (same length) to end yesterday, fetches
only the new days, and replaces the model only if the new one beats it on the new
held-out days, which the old model never trained on. Exit codes: 0 written or
already up to date, 2 does not beat the baselines, 3 does not beat the committed
model. `--grow` works the same way but keeps the window's first day, so the new
days are added and no old ones are dropped (training gets slower as the window
grows). Both download any day missing from `build/delay-cache/`, not only the new
ones. Commit the two files yourself after reading the diff of `delay.meta.json`. Set
`TRAINSONMAP_DELAY_MODEL=/path/to/other.bifxml` to try a different network
without rebuilding. Verified on macOS (Homebrew Clang) and on Windows with
llvm-mingw (Clang 22, 2026-11-29; build aGrUM with the same toolchain on `PATH`
and `CC=clang`, `CXX=clang++`). On MinGW aGrUM compiles itself with
`GUM_NO_INLINE` without exporting it; the project's CMake adds it for you.

### Linux (Clang)

```bash
export CMAKE_PREFIX_PATH="$HOME/Qt/6.12.0/gcc_64"   # ABI-compatible with Clang
cmake --preset linux-clang
cmake --build --preset linux-clang
./build/linux-clang/bin/TrainsOnMap
```

### macOS (Clang)

The **`macos-clang-qt612`** preset is pinned to the Qt 6.12.1 (LTS) kit and needs
no `CMAKE_PREFIX_PATH` export. Edit the pinned path in
[`CMakePresets.json`](CMakePresets.json) if your kit lives somewhere else.

```bash
cmake --preset macos-clang-qt612 -DQMapLibre_DIR=$HOME/Qt/QMapLibre-6.12.0/lib/cmake/QMapLibre
cmake --build --preset macos-clang-qt612
open ./build/macos-clang-qt612/bin/TrainsOnMap.app
```

maplibre-native-qt is built for Metal with its own `macOS` preset, on Apple
Silicon arm64-only, and verified rendering at upstream `c3485f3`
([details](docs/vector-basemap-exploration.md#macos--verified-2026-10-30)):

```bash
git clone --recurse-submodules --shallow-submodules --depth 1 \
    https://github.com/maplibre/maplibre-native-qt.git && cd maplibre-native-qt
QT_ROOT_DIR=$HOME/Qt/6.12.1/macos cmake --preset macOS -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DBUILD_TESTING=OFF \
    -DCMAKE_INSTALL_PREFIX=$HOME/Qt/QMapLibre-6.12.0
cmake --build ../build/qt6-macOS --parallel && cmake --install ../build/qt6-macOS
```

The plain **`macos-clang`** preset works with any Qt kit (official or a Homebrew
one) via `CMAKE_PREFIX_PATH`:

```bash
export CMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"   # or /opt/homebrew for a Homebrew Qt
cmake --preset macos-clang
cmake --build --preset macos-clang
open ./build/macos-clang/bin/TrainsOnMap.app
```

> The official Qt installer doesn't tick **Positioning**, **Location**,
> **WebSockets**, or **SerialPort** by default for the macOS kit. The first
> three are required directly; `SerialPort` is pulled in because macdeployqt
> bundles the Qt Positioning `nmea` plugin, which links against it — without it,
> the build still succeeds but the deployed `.app` is missing
> `QtSerialPort.framework` and the plugin's rpath can't resolve. Add all four
> via the Qt Maintenance Tool (or re-run the online installer and tick them) if
> configure fails on `Could NOT find Qt6Positioning` or similar.

> The build produces a relocatable **`TrainsOnMap.app`** and runs **macdeployqt**
> automatically, copying the Qt frameworks and the needed plugins (the QML imports,
> the QtLocation geoservices / QtPositioning plugins, and the TLS backend for the
> `wss://` MQTT feed) into the bundle, so it runs without a Qt install. The icon
> (`resources/icon/appicon.icns`, regenerated from the SVG master with
> [`scripts/make_icns.sh`](scripts/make_icns.sh)) and `Info.plist` metadata are set
> from `CMakeLists.txt`.
>
> To package a distributable disk image, build the **`dmg`** target — it wraps the
> deployed bundle into `TrainsOnMap-<version>.dmg` with the drag-to-`/Applications`
> layout:
>
> ```bash
> cmake --build --preset macos-clang --target dmg
> # -> build/macos-clang/bin/TrainsOnMap-<version>.dmg
> ```
>
> After macdeployqt, [`scripts/seal_bundle_rpaths.sh`](scripts/seal_bundle_rpaths.sh)
> strips any **absolute rpath** left on the bundled binaries and re-signs them.
> macdeployqt rewrites dependency references into the bundle but leaves the
> linker's rpath for the build machine's Qt (e.g. `/opt/homebrew/lib`) in place.
> Several Qt frameworks still name their siblings as bare
> `@rpath/QtCore.framework/…`, and dyld consults the *main executable's* rpaths to
> resolve those — so that leftover entry is a live route out of the bundle, and a
> second copy of QtCore/QtGui is loaded from the build machine's Qt:
>
> ```
> objc[…]: Class QT_ROOT_LEVEL_POOL__… is implemented in both
>   …/TrainsOnMap.app/Contents/Frameworks/QtCore.framework/…/QtCore and
>   /opt/homebrew/Cellar/qtbase/6.11.1/lib/QtCore.framework/…/QtCore.
>   This may cause spurious casting failures and mysterious crashes.
> ```
>
> This only reproduces on a machine that still has that Qt installed, which is
> what makes it easy to ship. The step must run **after** macdeployqt, which uses
> those same rpaths while resolving what to copy.
>
> macdeployqt ad-hoc signs the bundle, and the sealing step re-signs what it
> rewrites. For distribution to other Macs, sign with a Developer ID and notarize
> (`-codesign=<id>` on the macdeployqt call, then `xcrun notarytool`) — re-sign
> with the real identity *after* the sealing step; a Homebrew Qt may also need
> `-codesign` to satisfy strict Gatekeeper checks.

### Windows (MSVC 2022, PowerShell)

```powershell
$env:CMAKE_PREFIX_PATH = "C:/Qt/6.12.1/msvc2022_64"
cmake --preset windows-msvc
cmake --build --preset windows-msvc        # Release
./build/windows-msvc/bin/Release/TrainsOnMap.exe
```

### Windows (LLVM/Clang, PowerShell)

Uses Qt's bundled **llvm-mingw** toolchain (Clang + `lld`). Put its `bin` on
`PATH` and point `CMAKE_PREFIX_PATH` at the ABI-matching `llvm-mingw_64` kit —
**not** the `msvc2022_64` kit.

```powershell
$env:PATH = "C:/Qt/Tools/llvm-mingw2217_64/bin;$env:PATH"
$env:CMAKE_PREFIX_PATH = "C:/Qt/6.12.1/llvm-mingw_64"
cmake --preset windows-llvm
cmake --build --preset windows-llvm        # Release
./build/windows-llvm/bin/TrainsOnMap.exe
```

> MapLibre must be built with the same llvm-mingw toolchain: MinGW and MSVC
> DLLs do not mix. Upstream's `Windows-OpenGL` preset works unmodified with
> `QT_ROOT_DIR` set to the `llvm-mingw_64` kit, `CC=clang`, `CXX=clang++`, and the
> toolchain `bin` on `PATH`. Verified 2026-11-16 with Qt 6.12.0 and Clang 22.1.7: it
> builds without warnings and all three upstream test suites pass. The optional
> `Windows-Vulkan` preset builds the same way, plus the `Vulkan_INCLUDE_DIR`
> setting from Prerequisites above. If the
> toolchain folder in `PATH` is missing (Qt's installer renames it per LLVM
> version), CMake silently picks any other `clang++` it finds, such as a
> standalone LLVM targeting the MSVC ABI. The build then fails at the first
> static library with *The system cannot find the path specified*.

> The build runs **windeployqt** automatically, copying the Qt DLLs and the
> needed plugins (the `windows` platform plugin, the TLS backend for the `wss://`
> MQTT feed, and the QML / QtLocation geoservices / QtPositioning plugins) next
> to the `.exe`, so it runs without a Qt install on `PATH`. (Plugins land in
> subfolders; the core `Qt6*.dll` sit beside the `.exe` because the Windows loader
> resolves implicitly-linked DLLs from the application directory.)
>
> **Release builds are GUI apps** — no console window on launch. **Debug** builds
> keep a console attached for `qDebug` / log output (`WIN32_EXECUTABLE` is enabled
> only for non-Debug configurations).

### Qt Creator

Open `CMakeLists.txt` (or the presets) as a project, pick a Qt 6.12+ kit with the
matching compiler, and Run.

## Configuration knobs

- **Live stream:** `DigitrafficMqttClient { active: true }` in `Main.qml` — set
  `false` to disable MQTT and rely on the 60 s REST resync.
- **Appearance & basemap:** the **Auto / Light / Dark** toggle in the sidebar sets
  `Theme.mode`, which resolves `Theme.isDark`. The map style and every overlay
  colour follow it: overlay colours are palette tokens in `Theme.qml`, and the
  basemap is `resources/styles/{positron,dark-matter}.json` (local copies of
  CARTO's styles, loaded as `asset://styles/…` from next to the executable). Both
  styles are registered at startup, and a theme flip switches the map's
  `activeMapType`. The rails are a MapLibre layer declared in `Main.qml`; a paint
  binding there must forward `paintUpdated` to `updateNotify()` or runtime
  changes never reach the map. Background:
  [`docs/vector-basemap-exploration.md`](docs/vector-basemap-exploration.md).
- **Reduced motion:** `Theme.reducedMotion` (persisted via `QtCore.Settings`,
  category `Appearance`) — when `true`, non-essential animation (LIVE pulse,
  marker glide, panel slide and fade) is skipped.
- **Text sizes:** four roles in `TypeScale.qml` (`caption`/`body`/`subhead`/`title`),
  shared by the panels and the map labels.
- **Train colours:** the type/category→colour map is in `Theme.qml`
  (`trainColorFor()`), with a light and a dark branch; tweak the hex values or add train types there.
- **Marker labels:** `labelsVisible` on the `TrainMarker` delegate in `Main.qml`
  drops to dots-only below zoom 8, **and** whenever another train sits within
  ~30 px on screen (`nearestNeighborMeters` vs. `map.labelRadiusEqMeters`) — the
  latter declutters a busy terminus like Helsinki even when zoomed in enough
  for labels elsewhere. Marker text renders via `Text.NativeRendering` (crisper
  than the GPU distance-field default at this small a size).
- **Start region:** `center` and `zoomLevel` in the map's `Component.onCompleted`
  in `Main.qml`.
- **Rail geometry:** shipped pre-baked and offline (no network fetch):
  `resources/rails.geojson.qz` for map matching, `resources/rails.wgs84.geojson`
  for drawing. Re-generate both with `python3 scripts/bake_rails.py` when the rail
  topology changes.

## Ideas for next steps

The UI/accessibility audits are closed: every finding in
[round 2](docs/ui-audit-round2.md) and [round 3](docs/ui-audit-round3.md) is
resolved. Both documents carry the measured contrast ratios and the WCAG
references. The two Criticals from round 2 shaped the app the most:

- **U2-C1 / U2-O1** — the train list. Selecting a train is what this app is
  *for*, and on the map it is pointer-only: an unlabelled `MapQuickItem` is
  nothing at all to a screen reader (WCAG 2.1.1 / 4.1.2, Level A). The sidebar
  now carries a searchable, keyboard-operable list of the live fleet — Tab to
  the search box, arrows through the rows, Enter to open — with each row exposed
  as a button named like the marker reads ("IC 967, 120 km/h, 5 minutes late").
  Search matches number, type or line letter, so what you read off a marker is
  what you can type.
- **U2-C4 / U2-W8** — the marker palette got a dark-mode branch, and every
  hardcoded colour moved into `Theme`. Cargo navy measured **1.04:1** on the
  then-current dark basemap — invisible at the zoom levels where the capsule is
  a bare dot.
  The dark values are hand-tuned rather than luminance-lifted, because lifting
  each hue independently collapses `S` onto `HL` and `T` onto `PYO`; the light
  branch keeps juliadata.fi parity untouched.

**Still open:** the unchecked items in `CHANGES.md`, mostly checks to do by hand
in the running app (keyboard, screen reader, gestures on markers). Station dots
on the map are still pointer-only.

**Features:** nothing is queued. Favourite/pinned trains
and "nearest trains to me" were both considered and declined; a `/trains/{date}`
summary cache is deferred only because `/live-trains` already covers the same
need. Recently shipped: a **station departure board** (click a station dot),
**punctuality stats** (on-time % per category, aggregated from `/live-trains`),
an optional **weather overlay** (FMI open-data observations), and a round of UI
polish — OS-scalable panel text, density-aware marker-label declutter near busy
termini, keyboard map panning, and fade transitions on the side panels.

`CHANGES.md`'s **Known issues / follow-ups** has the rationale for the declined
and deferred items; `docs/track-accuracy-tier2-plan.md` step 5 still wants a
human pass over parallel-track/junction/platform matching on the live map.
