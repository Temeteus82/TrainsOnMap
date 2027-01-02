# Changes

Work log for the live-train pipeline, organised by category. Tick items as they
land; keep open items under **Known issues / follow-ups**. Each push should
leave this file describing what that push contains.

Legend: ✨ feature · 🐛 bug fix · ♻️ change/refactor · ✅ verification · 📋 follow-up

---

## v0.2.1 release (2027-01-02)

### ♻️ Changes
- [x] `project(VERSION)` 0.2.0 → 0.2.1.

---

## Bundled MapLibre QML plugin on macOS (2027-01-02)

### 🐛 Bug fixes
- [x] The macOS app loaded MapLibre's QML plugin from the build machine's QMapLibre
      install instead of its own copy, because Qt's generated `qt.conf` ended up in
      the bundle. It is no longer generated there.

---

## Stale delay forecasts in the open timetable (2026-12-31)

### 🐛 Bug fixes
- [x] A live update that changed only a stop's delay forecast didn't repaint it, so
      the panel kept showing the old one. `TimetableModel` now compares the
      forecast too; `tst_timetablemodel` covers it.

---

## Documentation check (2026-12-31)

### ♻️ Changes
- [x] README, `src/doc/` and the status notes in `docs/` and
      `trainspotter-qt-docs/` compared with the code and corrected.

### 📋 Follow-ups
- [ ] Seven classes have no page in `src/doc/`; `index.md` lists them.

---

## UI polish (2026-12-30)

All three steps of docs/ui-polish-plan.md.

### ♻️ Changes
- [x] All panels share one `Card`: same radius, padding and soft shadow
      (`RectangularShadow`). Both right-hand panels are 340 px wide.
- [x] Shared `IconButton` and `ThinScrollBar` replace the per-panel copies; the
      scrollbar is hidden when there is nothing to scroll.
- [x] Checkboxes are sliding switches with a hover state, also on "Show all timing
      points". The theme segments have a hover state too.
- [x] Refresh is an icon button in the header; "Refreshing…" shows under the title.
- [x] The train count is the headline, with a LIVE / OFFLINE pill beside it. The
      track segment count moved to "Legend & settings".
- [x] The right-hand panels slide in slightly as they fade, unless "Reduce motion"
      is on.
- [x] The train list shows the marker's coloured badge (`IC 967`, `R`) instead of a
      dot; hollow when the map marker is (not running, or an old position).
- [x] The timetable has a route line: filled dots for passed stops, a ringed dot for
      the next, hollow for the rest, small dots for points passed without stopping.
- [x] A changed time shows the scheduled one struck through beside the new one, and
      the forecast bar has rounded ends.

### 🐛 Bug fixes
- [x] The carriage and forecast tooltips never appeared in deployed builds: the
      attached `ToolTip` needs the `QtQuick.Controls` module, which isn't deployed.
- [x] Tooltips, spinners and text selection follow the app's Light/Dark choice
      instead of the system's.

### 📋 Follow-ups
- [ ] After a train is opened from the list, Tab goes to the left card instead of
      the panel's Close button. v0.2.0 does the same.

---

## v0.2.0 release (2026-12-24)

First release since v0.1.0 (v0.1.1 was tagged but never published) and the
first with a macOS download.

### ♻️ Changes
- [x] `project(VERSION)` 0.1.1 → 0.2.0.

### 🐛 Bug fixes
- [x] The macOS app only opened on the build machine's macOS version or later,
      because no deployment target was set. It is now 14.4, the Qt 6.12 kit's own
      minimum. An existing build directory keeps its old cached value: configure
      it with `--fresh` or pass `-DCMAKE_OSX_DEPLOYMENT_TARGET=14.4` once.
- [x] The `dmg` target copied the app with `cmake -E copy_directory`, which
      follows symlinks. That broke the frameworks' signatures and grew the app
      from 288 to 678 MB. It now uses `ditto`; the image went from 297 to 130 MB.
- [x] Reconfiguring an already built tree broke the app's signature: QMapLibre
      copies its undeployed plugin into the bundle at configure time, and the
      deploy steps only ran on a relink. Every configure now relinks on macOS,
      and `dmg` stops if the app fails `codesign --verify`.
- [x] `dmg` left its staging folder behind, with a link to `/Applications` that
      Qt's import scanner followed on the next configure, taking about 30 s for
      each test target. The folder is now removed after packaging.

### ✅ Verification
- [x] Release build with Apple Clang and an aGrUM built for 14.4: 15/15 tests
      pass, every bundled binary needs macOS 14.4 or older, and
      `codesign --verify --deep --strict` passes on the app inside the mounted
      image, also after a reconfigure.
- [x] Run from the mounted image on macOS 27.3: basemap, rails and live trains
      draw, and the delay model loads.

### 📋 Follow-ups
- [ ] Not run on macOS 14, 15 or 26; only the build settings say it works there.
- [ ] The macOS app is ad-hoc signed and not notarized (needs a Developer ID).

---

## C++ review cleanups (2026-12-23)

The last open items of the [2026-09-25 C++ review](docs/cpp-review-2026-09-25.md).
No change in behaviour is intended.

### ♻️ Changes
- [x] `TrainFilterModel` calls `beginFilterChange()` before the filter changes, as
      Qt asks, not after.
- [x] Type, category, line and status per train live in one `TrainMeta` table
      instead of four parallel ones, in both the client and the model.
      `setTrainStatuses()` is folded into `setTrainMetadata()`.
- [x] Live updates no longer announce the departure date, which can't change. The
      `timestamp` role, which nothing read, is gone.
- [x] `parseTrainLocation` uses the shared `parseIso`; `applyOne` looks its row up
      once instead of three times; the three metadata fetches share one function.

### ✅ Verification
- [x] 14/14 test suites pass, and the app was checked on screen with live data.

---

## Startup status no longer claims a failure (2026-12-23)

### 🐛 Bug fixes
- [x] The sidebar said "station names unavailable, retrying" for up to a minute
      after a normal start, because the first train positions arrive before the
      station names. It now appears only after a fetch has failed, and clears as
      soon as a retry lands.

---

## WebSocket size cap and guarded service links (2026-12-23)

Two low-priority items from the [2026-09-25 C++ review](docs/cpp-review-2026-09-25.md).

### ♻️ Changes
- [x] Incoming MQTT WebSocket messages and frames are capped at 4 MiB. The 1 MiB
      packet cap only applied after Qt had buffered the whole message. Over the
      limit, the socket closes and the client reconnects with its usual backoff.
- [x] The unowned links between services and models are `QPointer`s, so they
      read as null if the target is destroyed first.

### ✅ Verification
- [x] New `tst_mqttclient` and `tst_traindetailsservice` cases cover both.

---

## QML review (2026-12-11)

See [docs/qml-review-2026-12-11.md](docs/qml-review-2026-12-11.md).

### 🐛 Bug fixes
- [x] Direction arrow no longer slides off the badge when the capsule
      resizes; its orbit follows the animated rotation (Q1-D1).
- [x] Train list: removing or filtering out the current row clears the
      selection instead of handing it to a neighbour (Q1-D5).
- [x] Long status/error text wraps inside the detail and station panels (Q1-D4).

### ♻️ Changes
- [x] Zoom-only declutter terms are computed once on the map, not per marker
      per frame (Q1-D2).
- [x] `Text.PlainText` on marker, weather-chip and panel delegate text (Q1-D3).
- [x] Train and station markers use TapHandler/HoverHandler, so gestures that
      start on a marker still pan/pinch the map (Q1-D6).

### ✅ Verification
- [x] Builds; 13/13 tests pass; no new qmllint warnings; 25 s live run logs no
      QML warnings. Not exercised by hand.

### 📋 Follow-ups
- [x] Q1-I1 (2026-12-12): opening the settings group pushed the train list off
      the window, even at the default size. The sidebar now reserves room for
      the list, and the window has a 660×480 minimum.
- [x] Q1-I2: hidden marker labels measured; too cheap to be worth changing.
- [x] Q1-L1–L6: typed panel properties, qualified delegate `model` access, no
      per-row clip in the timetable. The rest is style or false positives.
- [x] Q1-D7: the detail panel's close button and the sidebar's chevron sit at
      the right edge again.
- [ ] Try by hand: drag and pinch starting on a marker, zoom across level 8.

---

## Windows rendering backend

### ♻️ Changes
- [x] OpenGL is now the default MapLibre backend on Windows (README,
      `docs/vector-basemap-exploration.md`). With AMD's Windows Vulkan driver
      (RX 6900 XT, 32.0.21045.29003) the Vulkan build froze for up to a second
      in `QRhi::beginFrame`, which made panning and opening panels sluggish.
      The OpenGL build is smooth on the same PC; Linux stays on Vulkan.

### ✅ Verification
- [x] Root cause found (2026-12-04): not AMD's driver but MapLibre.
      `mbgl::vulkan::BufferResource::update` `memcmp`s every per-frame buffer
      update against the mapped buffer, and with Smart Access Memory (Resizable
      BAR) those buffers live in VRAM, so each compare reads uncached over
      PCIe. A WPR trace put 92% of the render thread in `memcmp`, called from
      the layer tweakers. A local MapLibre build without the compare took the
      render thread from ~95% to ~7% of a core, zooming and selecting trains
      became smooth, and MapLibre's three test suites pass on Vulkan. A plain
      Qt Quick window on the same Vulkan driver never stalled.

### 📋 Follow-ups
- [x] Report the `memcmp` read-back to maplibre-native (05.12.2026):
      [maplibre/maplibre-native#5201](https://github.com/maplibre/maplibre-native/issues/5201).
      A maintainer confirmed the compare has caused issues before and
      suggested an option to turn it off, possibly off by default on discrete
      GPUs. Our local fix stays local; we wait for an upstream fix.
- [ ] Switch Windows back to Vulkan once MapLibre ships a fix.

---

## Delay model retraining

### ✨ Features
- [x] `train_delay_model.py --out DIR` writes the model and its metadata to
      `DIR`, so trial runs leave the committed model alone.
- [x] `train_delay_model.py --update` slides the committed window up to
      yesterday, fetches only the new days, and writes the model only if it
      beats the committed one on the new held-out days by more than
      `MIN_GAIN` (1e-4 log-loss); exit 3 otherwise. `delay.meta.json` records
      the previous window and its score under `previous`.
- [x] `train_delay_model.py --grow` works like `--update` but keeps the
      window's first day, so new days are added and no old ones are dropped.

### 🐛 Bug fixes
- [x] `--update` reported only the days after the old window as "to fetch";
      it now counts every day missing from `build/delay-cache/`, which is what
      it actually downloads (the whole window when the cache is gone).

### ✅ Verification
- [x] 2-year vs 1-year window, both scored on 30.09–28.11.2026 (unseen by
      both): log-loss 0.6107 vs 0.6106, so a longer window buys nothing; the
      committed 1-year model stays.
- [x] `--update` on an up-to-date model exits 0; on a model whose metadata ends
      a month early it retrains, ties the committed network (0.6116 both) and
      exits 3 without writing; with `--force` it writes and fills `previous`.
- [x] `--grow` vs `--update` from a 12-day model (27.11–08.12.2026), pyAgrum
      3.5.1, 2026-12-16: `--grow` kept 27.11 and grew to 19 days (127,564
      training samples), `--update` slid to 04.12–15.12; both test splits moved
      forward and both beat the starting model (0.6177 vs 0.6311 and 0.6350 vs
      0.6444 log-loss). A second `--grow` exits 0 as up to date. The grown
      network passes `tst_delaypredictor`'s shipped-model check.

---

## Delay forecast per upcoming stop (aGrUM)

### ✨ Features
- [x] New optional CMake option `TRAINSONMAP_WITH_AGRUM` (default `OFF`). When
      on, the `trainsonmap_bayes` library (C++20, the only target that sees
      aGrUM's headers) evaluates a BIFXML Bayesian network with aGrUM 3.4's
      `LazyPropagation`. When off, a stub that is never available, so the rest
      of the code has no `#ifdef`s.
- [x] `DelayBuckets.h`: the variable contract (`cur_delay`, `target_delay`,
      `ahead_min`, `category`, `train_type`, `hour`, `daytype`, `season`,
      `cause`) and its bucketing, shared with the trainer.
- [x] `TrainDetailsService::applyForecasts` fills the new `delayForecast` role
      on upcoming, booked, non-cancelled stops (5 probabilities). Unknown inputs
      are left as missing evidence. Results are cached on the bucketed evidence,
      so the live MQTT rebuilds cost little.
- [x] Timetable panel: an on-time / 3–10 / 10+ min bar with the split as text,
      a tooltip and accessible description, and a "not official" note. New
      `Theme.forecast*` tokens, checked at 3:1 by `scripts/check_contrast.py`.
- [x] `TRAINSONMAP_DELAY_MODEL` env var loads another `.bifxml` without a rebuild.
- [x] The forecast text sits on its own line under the bar and wraps. Beside the
      bar it was elided at the panel's default width ("43% on ti…").
- [x] `scripts/train_delay_model.py` (pyAgrum 3.4): fetches and caches Digitraffic
      days, folds the rows into timing points the same way `buildStops()` does,
      samples (now, later booked stop) pairs, and learns the structure by greedy
      hill climbing with BIC and smoothed parameters. It writes the model only if
      it beats "delay persists" and the marginal on held-out days.
- [x] Committed model `resources/models/delay.bifxml`: 365 days to 2026-11-28,
      2.68 M samples, 18 arcs. `target_delay`'s parents are `cur_delay`,
      `ahead_min` and `train_type`; time of day, season and cause add nothing on
      top of those. On 464 k held-out samples (from 2026-09-30): log-loss
      **0.612** vs 0.673 (persistence) and 0.831 (marginal); Brier 0.322 vs 0.349
      and 0.421. Calibration is within about 1 point per bucket
      (`delay.meta.json`).

### ✅ Verification
- [x] `tst_delaybuckets` (always built) pins every bucket boundary, including
      Helsinki local time across the DST offset.
- [x] `tst_delaypredictor` (aGrUM builds) checks the posteriors against the
      closed form on `tests/data/delay_fixture.bifxml`, missing-evidence
      marginalisation, unknown-cause fallback, rejection of an off-contract
      network, which stops `applyForecasts` fills, and that the shipped model
      passes the contract check.
- [x] Checked in the app (macOS, live data): bars only on upcoming booked stops,
      delay badges stay in place, and the "not official" note shows.
- [x] 14/14 tests with aGrUM on, 13/13 with it off (macOS, Homebrew Clang).

### 📋 Follow-ups
- [ ] Weather (FMI temperature/snow) as model inputs.
- [x] The aGrUM build works on Windows llvm-mingw (2026-11-29, see the README).
- [ ] Decide whether CI builds with aGrUM.

---

## CI: the tests run on every push and pull request (R3-L8)

### ✨ Features
- [x] `.github/workflows/ci.yml`: Linux, Qt 6.12.0 from the official kit,
      configure with `-DTRAINSONMAP_BUILD_APP=OFF`, build, `ctest`.
- [x] New CMake option `TRAINSONMAP_BUILD_APP` (default `ON`). `OFF` skips the
      app target and with it QMapLibre and the Gui, Quick and Location
      modules, leaving the shared test library and the 12 test suites.

### 📋 Follow-ups
- [ ] The app itself is not built in CI; that needs maplibre-native-qt built
      from source (or cached) on the runner.

---

## Split trains: the consist follows the current leg

### 🐛 Fixes
- [x] A train that splits or joins en route showed its departure consist for
      the whole journey: S 9 stayed at 12 cars and "Helsinki → Kouvola" after
      leaving its Kajaani half (S 69) at Kouvola. The detail panel now shows
      the composition section for the leg the train is on, and moves to the
      next one when the timetable records the departure from the station where
      that section starts.

### ✅ Verification
- [x] `tst_traindetailsservice` has a two-section case (12 cars, then 6 after
      the departure from the split station). All 12 ctest suites pass on the
      `macos-clang-qt612` debug build.

### 📋 Follow-ups
- [ ] The panel does not say which cars leave at the split, or that they
      continue as another train (S 69). Digitraffic does not link the two
      runs; it would take matching car numbers across the day's compositions.

---

## Code review round 3 — everything but CI

Review in `docs/code-review-2026-11-13.md`; its status table has the per-finding
detail.

### 🐛 Fixes
- [x] **R3-1:** direction arrows no longer swing to north once a minute. A fix
      with the row's own timestamp (the REST resync re-delivering it) is dropped,
      and a sub-metre move keeps the previous bearing.
- [x] **R3-2:** swapping between the train panel and the station board keeps
      focus in the panel that opened.
- [x] **R3-3:** the map's selection highlight compares the departure date too.
- [x] **R3-4:** the breadcrumb trail only grows when the train has moved.
- [x] **R3-5:** reopening a train scrolls its timetable to the next stop again.
- [x] **R3-6:** an open station board refreshes every 45 s, in place.
- [x] **R3-7:** commuter rows in the train list show the number ("R 9123").
- [x] **MQTT (CPP2-I1, I5, I6, I10):** a refused subscription no longer reads as
      "Live"; a silent connection is dropped after 1.5 × keep-alive and a missing
      CONNACK after 15 s; reconnects back off from 5 s to 2 min; a malformed
      remaining-length field resets the stream.
- [x] **CPP2-I4:** the punctuality line uses the ring's boundary. Under 5 min is
      on time, and the label reads "On time (<5m)".
- [x] **CPP2-I8:** the station board prefers the actual time over the estimate,
      as the timetable panel does.
- [x] **R3-L1:** a dead-reckoned chainage that overshot the train re-acquires
      over the whole route once nothing ahead is within 300 m of the fix.
- [x] **R3-L2 to L6:** the consist's leg resolves when station names load late;
      the status names the metadata that is actually missing; the live status
      uses the locale's time format; the theme choice persists; the user-agent
      takes its version from `PROJECT_VERSION`.

### ♻️ Changes
- [x] **CPP2-I2:** the nearest-neighbour recompute emits only the rows that
      changed. **CPP2-I7:** the route key is built once per route.
      **CPP2-I3:** transport failures on the weather, category and metadata
      fetches log a warning.
- [x] **R3-L9:** the tests link one static library instead of each compiling
      its own sources. **R3-L7:** four stale comments corrected.

### ✅ Verification
- [x] Debug build (`macos-clang-qt612`): no compiler warnings, 12 ctest suites
      pass (new: `tst_mqttcodec`; new cases in `tst_railgraph`,
      `tst_stationboardservice`, `tst_trainlistmodel`), and the app runs for
      20 s with nothing on stderr.

### 📋 Follow-ups
- [ ] The QML fixes and the MQTT watchdog/backoff were not exercised by hand.
- [x] **R3-L8:** CI runs the tests on every push and pull request (see the CI
      section above).

---

## macOS: basemap styles move out of Contents/MacOS so the bundle signs

### 🐛 Fixes
- [x] The `.app` failed macdeployqt's codesign pass ("code object is not signed
      at all — In subcomponent: …/Contents/MacOS/styles/positron.json"), and
      `codesign --verify --strict` rejected the bundle. codesign treats
      everything in `Contents/MacOS` as code. The styles now go to
      `Contents/Resources/styles`, and `Contents/MacOS/styles` is a relative
      symlink to them, so `asset://styles/…` resolves unchanged and the QML is
      untouched. Linux and Windows still copy them next to the executable.

### ✅ Verification
- [x] Release build (`macos-clang-qt612`, Qt 6.12.0, QMapLibre 4.0.0 `c3485f3`,
      Metal) with `--clean-first` over a tree that still had the old real
      `styles` directory: zero compiler warnings, no signing errors,
      `codesign --verify --deep --strict` passes, all 11 ctest suites pass, and
      the app launches with nothing on stderr.

---

## UI audit round 3 — the four Criticals

Audit in `docs/ui-audit-round3.md`. It re-measures the UI against the CARTO
vector ground, which replaced the Esri ground that `Theme`'s map ratios were
tuned on.

### 🐛 Fixes
- [x] **U3-C4:** a persistent "© CARTO © OpenStreetMap contributors" chip at the
      map's bottom-right. The MapLibre plugin draws no attribution, and the
      sidebar's credit line is folded away by default. The chip steps left of an
      open right-hand panel.
- [x] **U3-C2:** the train list's "+N" delay label uses text-grade colours,
      following the row's `ringState`. Red is `delayLate`, amber is the new
      `ringLateText` (5.1:1 on the light card, where the ring token was 4.1:1),
      and anything else is muted. Amber and red now mean what they mean on the
      map.
- [x] **U3-C1:** stale trains are a hollow capsule (card fill, 2 px grey ring)
      instead of a grey fill at 0.55 opacity. The faded version blended down to
      1.8:1 (light) / 3.0:1 (dark) and showed "stale" by colour alone. Suspect
      positions keep their ring and lose their 0.72 dimming.
- [x] **U3-C3:** new `Theme.markerEdge` (light: 0.55 black, 4.7:1 on Positron)
      outlines every capsule and arrow. `W` and the commuter/orange fallback fills
      sat at 2.1–2.6:1 on the near-white ground; the juliadata.fi hues themselves
      are unchanged. This removes the last two colour literals outside `Theme`.

### ✅ Verification
- [x] MSVC build, run in both themes. Hollow stale rings, darker dot edges and
      the credit chip all checked on screen.

### ♻️ Warnings and Opportunities
- [x] **U3-W1:** the basemap's own rail layers (`rail`, `rail_dash`,
      `tunnel_rail`, `tunnel_rail_dash`) are removed from both styles. They drew
      a second, offset track beside the app's network from z13.
- [x] **U3-W2:** switching theme switches `activeMapType` between the two
      registered styles instead of rebuilding the `Map`. The `Loader`, the
      saved-view properties and `everBuilt` are gone, and with them the ~0.9 s
      stall the rebuild cost.
- [x] **U3-W3:** the selected-route overlay goes from 0.45 to 0.7 opacity
      (2.0 → 3.1:1 light).
- [x] **U3-W4:** `Theme.qml`'s map ratios are rewritten against the CARTO
      grounds. New `scripts/check_contrast.py` (ctest `contrast`) enforces the
      floors from the files themselves. On its first run it raised the dark
      `markerEdge` from 0.30 to 0.35 white.
- [x] **U3-W5:** every basemap label in both styles is lifted to ≥ 4.5:1
      against its own ground: 32 colours in Positron and 10 in Dark Matter.
- [x] **U3-W6:** closed as not a defect. The map renders at the window's
      `devicePixelRatio`, the same scale `pointSize` text follows.
- [x] **U3-O1:** a train drawn as a dot has a 24 px click target.
- [x] **U3-O2:** rail widths grow with zoom (2.2 → 5 px running, 1.3 → 2.5 px
      siding).
- [x] **U3-O3:** POI category icons: nine SVGs in `resources/poi/`, registered
      through `ImageParameter`.

### ✅ Verification (Warnings/Opportunities)
- [x] ctest: 11/11 pass, including the new `contrast`.
- [x] Running app: Dark → Light → Dark keeps the view and the rails layer;
      single-line rails close in; POI icons drawn; no QML warnings on stderr.

---

## Bake the rails as WGS84 GeoJSON (vector-basemap prerequisite)

### ✨ Second bake output
- [x] `scripts/bake_rails.py` also writes `resources/rails.wgs84.geojson`: the same
      tracks as RFC 7946 GeoJSON in WGS84 `[lon, lat]` (6 decimals), carrying only
      `paaraide`. This is what a MapLibre GeoJSON source needs; the embedded
      `rails.geojson.qz` stays EPSG:3067 because RailGraph matches in metres.
- [x] `--wgs84-only` re-derives it from the committed blob without touching the
      network, so both files stay one snapshot (`bakedAt` is copied across). The
      committed file was produced this way from the 2026-08-30 bake; the blob is
      unchanged.

### ✅ Verification
- [x] `--selftest` now also checks `[lon, lat]` order, `paaraide` carry-over, and
      one point against the app's own conversion in `src/Projection.h`.
- [x] Whole file against the blob: 4,962 features and 212,627 vertices, max 0.13 m from
      `tm35fin::toWgs84`, zero `paaraide` mismatches.

### 📋 Not done here
- [x] Embedded in the app since the MapLibre basemap landed; `CMakeLists.txt`
      lists it as a resource and the rails layer reads it.

---

## v0.1.1 patch release

### ♻️ Version bump
- [x] `project(VERSION)` 0.1.0 → 0.1.1. Since v0.1.0: the Qt 6.12 LTS QML fixes
      (below), pinned macOS Qt kits (#76), and the vector-basemap exploration
      doc (#74, #75).
- [x] README: the DMG example no longer hardcodes a version; the basemap knob
      links the vector-basemap exploration.

### ✅ Verification
- [x] Clean `linux-release` build; `ctest` 10/10; app launches with no QML warnings.

---

## Qt 6.12 LTS compatibility check (against 6.12.0-beta4, macOS)

### ✅ Builds, tests and runs on 6.12
- [x] Clean from-scratch build with the `macos-clang-qt612` preset: zero compiler
      warnings under `-Wall -Wextra`, and still zero with
      `QT_DISABLE_DEPRECATED_UP_TO=0x060C00`, so no C++ API deprecated as of 6.12 is used.
- [x] All 10 ctest suites pass. The app runs normally: basemap tiles, live MQTT
      trains, track segments.
- [x] `qmlimportscanner` resolves the same QML modules on 6.11.2 and 6.12.0.

### 🐛 Two QML nits 6.12 surfaced
- [x] `Main.qml` `onZoomLevelChanged` read a bare `zoomLevel`, which resolves to
      the injected signal parameter (`Map.zoomLevelChanged(zoomLevel)`). The 6.12 engine
      now warns at runtime ("Injection of parameters into signal handlers is
      deprecated"). Now reads `map.zoomLevel`.
- [x] The `routeOverlay` binding's bare `map.routeTick` dependency trips 6.12
      qmllint's new `confusing-expression-statement` check. It is now written as `void map.routeTick`,
      which was checked to still re-evaluate the binding.

### 📋 Not 6.12-specific, noted while comparing
- [ ] macdeployqt copies the whole `qml/QtQuick/` tree, so the bundle carries
      Qt3D, Multimedia plus FFmpeg, VirtualKeyboard, Timeline and (new on 6.12) QtPdf and the
      native Controls styles: about 257 MB on 6.11.2 and 286 MB on 6.12, against about 170 MB
      for what the app actually imports. Also true on 6.11.2 from a clean build.
- [ ] macdeployqt's `ERROR: no file at ...libpq/libiodbc/libmimerapi` lines come
      from the unused SQL driver plugins, on both 6.11.2 and 6.12. They are harmless.
- [x] Five pre-existing qmllint warnings (unqualified `model` in the weather and
      station delegates, `activate` on `QQuickItem` in `TrainListPanel.qml`) are
      the same on both versions. The `model` ones are fixed (Q1-L6); `activate`
      resolves at runtime and needs no change.

---

## Left column: collapsible cards, type scale down a point

### ♻️ The folded type scale read too large on screen, and wasn't really a scale
- [x] U2-W2 landed on base 12 because that puts `body` exactly on the §1.2 16 px
      desktop minimum. In the running app the overlay cards read a point heavy at
      that size, and still heavy at base 11.
- [x] Final values, hand-tuned against the app: caption 9 (unchanged — it is the
      floor), body 10, subhead 12, title 15, icons 11/14.
- [x] A `dense` role at 10 pt was added for the train-detail timetable when only
      that panel looked heavy, then deleted a revision later once `body` came
      down to 10 and made it redundant. Net: still four roles.
- [x] The real lesson is that the minor-third generator was the wrong tool, not
      the wrong base. A 1.2 ratio steps 9 → 11 → 13 → 16 and these cards want a
      size between two rungs — which is why every re-derivation read wrong and
      why a half-step role appeared. `TypeScale.qml` no longer claims to be
      generated; its docstring says the values are hand-tuned, that `body` is one
      point off `caption` on purpose (hierarchy comes from weight and colour, not
      size), and to change them by looking at the app rather than re-deriving a
      ratio.

### ✨ The two left cards collapse to their header
- [x] New `CollapseButton.qml`: a chevron disclosure carrying the same keyboard
      and assistive pattern as `ToggleRow` — Tab to reach, Space/Enter to
      operate, visible focus ring, and an `Accessible.name` that says what the
      press does ("Expand controls" / "Collapse train list"). `AppIcon` gains a
      `chevron`; the button rotates it 180° for the expanded state, gated on
      `Theme.reducedMotion` like every other animation in the app.
- [x] `InfoPanel`'s header moved *out* of the `Flickable` so the scrolling
      content can go `visible: false`. That is not cosmetic: clipping alone would
      leave nine focusable rows in the tab chain with nothing on screen, which is
      U2-W3 again by another route. Layouts skip invisible items, so the card
      falls back to header height with no separate collapsed-height branch.
- [x] `TrainListPanel` hides its search field and list the same way.
- [x] 🐛 That card would not shrink at first: `Main.qml` had
      `anchors.bottom: collapsed ? undefined : parent.bottom`, and **binding an
      anchor to `undefined` does not clear it** — the anchor stayed live and held
      the card at full height whatever the flag said. Replaced with an explicit
      `height` binding, the shape `InfoPanel` already uses for its own cap, which
      leaves no anchor-reset idiom to get wrong.
- [x] 📋 Related to **U2-W10** but does not close it: that finding wants
      Legend/Overlays/Appearance behind a disclosure *inside* the sidebar. Whole-
      card collapse is all-or-nothing, so reclaiming that space also costs the
      live status and train filters. Noted in the audit.

### ✅ Verification
- [x] Builds clean, `qmllint` clean, all **7** ctest targets pass. App runs and
      exits clean with no QML warnings — in particular no binding loop from the
      `InfoPanel` restructure.
- [x] Type sizes and both chevrons reviewed on screen over four passes.
- [ ] 📋 Collapsed state does not persist across launches. `Theme`'s `QSettings`
      plumbing would take it if the reset turns out to annoy.
- [x] **U2-W10 was visible in practice**: with `InfoPanel` expanded on a
      1080p window the train list was squeezed to roughly one row. Fixed by the
      collapsible settings group (U2-W10) and by reserving room for the list
      (Q1-I1).

---

## UI audit: one type scale, honest floor (U2-W2)

### ♻️ The `panel*` scale broke the floor `TypeScale` documents
- [x] `TypeScale` documented `caption` (11) as the floor — "nothing renders below
      it" — then defined a second scale at `panelScale: 0.75` and used it for
      almost everything, so the real floor was 8.25 pt and the real body 9.75 pt
      (~13 px, against the §1.2 desktop minimum of 16). It also turned four
      active roles into eight and gave one visual role two sizes: the FMI weather
      chip at `caption` 11 next to a train marker badge at `panelCaption` 8.25,
      both chips floating on the same map.
- [x] Folded back to one scale rather than de-overlapping two, because a usage
      count made it obvious: 60 of the 61 `TypeScale.*` references were `panel*`
      — the plain scale's only live consumer was the weather chip. Keeping both
      meant maintaining a four-role scale for one `Text`.
- [x] `panelScale` and its seven derived roles deleted, 60 call sites renamed to
      the plain roles. The sizes those roles carry were then settled on screen —
      see the section above for the final values and why the base moved three
      more times before it stopped.
- [x] No layout changes needed at any size tried — the marker capsule, both list
      delegates and the weather chip size to their content, and the fixed 32 px
      control rows and 40 px train-list row clear the text throughout.

### ✅ Verification
- [x] `qmllint` clean — no new warnings across `qml/`. Builds clean, all **7**
      ctest targets pass. Reviewed on screen (see above).

---

## UI audit: keyboard focus management (U2-W3, U2-W4)

### 🐛 Tab could move focus to an off-screen sidebar row
- [x] `InfoPanel` caps its height on a short window and flicks, but Tab walked
      the whole `ColumnLayout` regardless of what was scrolled into view and
      nothing touched `flick.contentY` — so on an 800 px window, tabbing to the
      Weather toggle or an Appearance segment put focus on a control that was
      not on screen, with its focus ring invisible. WCAG 2.2 2.4.11 Focus Not
      Obscured (Minimum), Level AA.
- [x] One `readonly property Item focusedItem: root.Window.activeFocusItem` on
      the `Flickable`, with an `onFocusedItemChanged` that scrolls the item into
      the viewport (4 px margin) after confirming via the parent chain that it
      is actually inside the panel. One hook instead of a handler on each of the
      nine focusable rows, so rows added later are covered too.
- [x] `TrainListPanel` needed nothing — a `ListView` keeps its current item in
      view on its own.

### 🐛 Escape did nothing, and opening a panel never moved focus into it
- [x] Zero `Key_Escape` handlers existed in `qml/`. The detail panel and station
      board close buttons were focusable but only after tabbing past everything
      ahead of them, and closing a panel left focus nowhere.
- [x] Both panels now carry `Shortcut { sequence: StandardKey.Cancel }` calling
      `clear()`, gated on the service's `hasSelection` — the `Loader`s latch
      `everShown` and keep a closed panel alive but hidden, so an ungated
      window-wide shortcut would have the two panels racing for one Escape.
- [x] Both `Loader`s hand focus to the panel when it becomes visible (Tab then
      reaches the close button, not the top of the window) and to the train list
      when it goes.

### ✅ Verification
- [x] `qmllint` clean on the four touched files — no new warnings. Builds clean,
      all **7** ctest targets pass.
- [ ] 📋 Keyboard pass not run on screen: Tab through a height-capped InfoPanel
      on a short window, and Escape out of both panels.

---

## C++ audit: halve the neighbour scan, retry startup metadata (CPP-W1, CPP-W2)

### ♻️ The nearest-neighbour scan computed every pair twice
- [x] `TrainListModel::recomputeNearestNeighbors()` ran its inner loop over the
      full range with `if (j == i) continue`, so each symmetric pair cost two
      `QGeoCoordinate::distanceTo()` haversines. On a 300–500 train fleet that is
      90k–250k transcendental-heavy computations on the GUI thread every 60 s
      snapshot, in one hitch.
- [x] Inner loop now starts at `i + 1` and feeds the single distance to both
      rows; a prologue resets every row to the `-1` sentinel first, so a pass
      cannot leave the previous pass'''s distance behind. Same results, half the
      work. Still O(n²) — the uniform-grid idea in `TrackService::Grid` would
      make it near-linear, but that is a bigger change than this one.

### 🐛 One failed startup fetch disabled station names for the whole session
- [x] `fetchStations()`, `fetchCauseCategories()` and
      `fetchDetailedCauseCategories()` were called only from the constructor,
      and every failure path was a bare `return`. A single failure — an app
      launched before Wi-Fi associates — permanently killed station code→name
      resolution in both services, the clickable passenger-station layer,
      parked-train station pinning and every delay-cause line, until restart.
- [x] Each endpoint now carries `loaded`/`inFlight` state and `retryMetadata()`
      re-issues whatever has not landed, driven off the existing 60 s resync in
      `refresh()`. Attempts thin out 1, 2, 4, 8 cycles and stay capped there, so
      a long outage is not hammered but recovery lands within ~8 min. The
      backoff is not spent on a cycle where every outstanding attempt is still
      in flight (startup issues all three, and `active: true` calls `refresh()`
      in the same breath).
- [x] The three fetches now go through `adjustPending()` like every other
      request, so `loading` no longer under-reports while they are in flight.
- [x] The degraded state is named rather than silent: the status line reads
      `… • station names unavailable, retrying` while any endpoint is missing,
      instead of leaving the user with bare short codes and no explanation.

### ✅ Verified
- [x] New `tst_trainlistmodel` target pins the neighbour contract: the lone-train
      `-1` sentinel, every row getting its own nearest (including the last row,
      which is only ever written as the `j` side of a pair), and a later pass
      clearing a stale distance. Confirmed non-vacuous — reintroducing the
      one-sided write fails `everyRowGetsItsNearest`.
- [x] Builds clean, all **7** ctest targets pass, app starts and runs.
- [x] **`DigitrafficClient` is still untested.** It builds its own
      `QNetworkAccessManager` in its constructor, so there is no seam to inject
      canned failing replies through — the same blocker recorded for CPP-C1.
      Verified by reading and a live run, not by a test.

---

## macOS deploy: strip AppleDouble sidecars before macdeployqt signs

### 🐛 The deployed .app could not be codesigned
- [x] Every macOS build ended with ~40 `ERROR` lines out of `macdeployqt` —
      `._QtQuickParticles: code object is not signed at all` per framework,
      `._libqtquickscene3dplugin.dylib: is not an object file` per plugin —
      and left a bundle that failed `codesign --verify --deep --strict` with
      "a sealed resource is missing or invalid". The build still exited 0, so
      this had been passing silently: the binary runs unsigned locally, but
      ad-hoc signing the bundle (and therefore the `dmg` target's output) was
      broken.
- [x] Cause was 180 stale AppleDouble sidecars (`._Foo`) sitting in
      `build/macos-clang/bin/TrainsOnMap.app`, all dated 10–12 Aug — left from
      copying the tree across a filesystem without native xattrs. Nothing in the
      current pipeline generates them (the Homebrew Qt kit has none, and a fresh
      rebuild produced none), but they survive incremental builds, and
      `codesign --deep` walks into them.
- [x] New `dot_clean -m` POST_BUILD step on `TrainsOnMap`, registered **before**
      the `macdeployqt` command so it runs first: macdeployqt signs each
      framework as it copies it, so cleaning afterwards would leave the broken
      signatures in place. `-m` deletes the sidecars rather than merging their
      stale attributes onto the freshly built binaries. Guarded by
      `find_program`, silently skipped if absent.

### ✅ Verified on a forced relink
- [x] Build exits 0 with **0 `ERROR` lines** (was ~40); step order in the log is
      `Linking … → dot_clean → macdeployqt`; 0 `._` files left in the bundle
      (was 180); `codesign --verify --deep --strict` now passes.
- [x] All 6 ctest targets still pass.

---

## UI audit round 2 — both Criticals + the four one-liners

Closes 8 more findings from `docs/ui-audit-round2.md` (now 11 of 20 done).

### ✨ U2-C1 / U2-O1 — a searchable, keyboard-operable train list
- [x] Selecting a train is the app's primary action and was reachable only by
      pointer — a WCAG 2.1.1 / 4.1.2 **Level A** failure, with the whole live
      fleet invisible to a screen reader as unlabelled `MapQuickItem` geometry.
      New `TrainListPanel.qml` in the left column: Tab reaches the search field,
      Down steps into the list, arrows move the row, Enter/Space opens it (the
      same `show()` a marker click calls) and recentres the map. Each row is an
      `Accessible.Button` named like the marker reads — "IC 967, 120 km/h,
      5 minutes late".
- [x] New `TrainFilterModel` (`QSortFilterProxyModel` over `TrainListModel`,
      following `TimetableFilterModel`'s shape): the sidebar's category toggles
      plus a free-text search over number / type / commuter line — the same three
      fields the map badge shows, so what the user reads off a marker is what
      they can type. Sorted by train number so the list doesn't reshuffle as the
      fleet turns over. Filtering in the proxy (not `visible: false` delegates)
      keeps the `ListView` virtualising over a several-hundred-train fleet.
- [x] Markers stay pointer-only **deliberately**: a tab order across a set that
      changes every few seconds reshuffles under the user's fingers, which is why
      the audit called the list the better answer.

### ✨ U2-C4 / U2-W8 — the marker palette gets a dark branch, in `Theme`
- [x] `TrainMarker.colorFor()` was a light-mode-only palette painted over a
      basemap that flips: cargo navy `#000077` measured **1.04:1** on CARTO Dark
      Matter — invisible, and below zoom 8 the capsule is a bare dot where the
      fill is the only signal. The palette moved to
      `Theme.trainColorFor(type, category, speed)` with a hand-tuned dark branch;
      every value clears 3:1 there.
- [x] Hand-tuned, **not** a per-colour luminance lift as the audit proposed:
      raising each hue independently to the 3:1 floor collapses `S` onto `HL`,
      `T` onto `PYO` and `VET` onto `VEV` — same-hue pairs the light palette
      separates by lightness — which would destroy the type-coding. Each pair is
      kept ≥ 1.4:1 from its sibling. The light branch keeps juliadata.fi parity.
- [x] **U2-W8 closed alongside**: the rings, weather-chip borders, amenity dots,
      suspect ring and stale grey all became named `Theme` tokens with both
      branches. `grep '"#......"' qml/` outside `Theme.qml` now returns nothing.
- [x] Sizing the change surfaced three light-mode failures the audit hadn't
      measured (it only checked marker fills): the amber delay ring at
      **1.87:1** on Positron, the weather chips at 2.6/2.5:1, and the amenity
      dots at 2.4–2.8:1 on the light card. All fixed; the stale grey (2.46:1)
      and the running-line rail colour (2.83:1) were nudged too.

### 🐛 The four one-liners (U2-W5, U2-W7, U2-O3, U2-O5)
- [x] **U2-W5** — `Theme.reducedMotion` gated six animations and persisted via
      `QSettings`, but nothing in the UI set it: turning motion off meant editing
      the registry. One `ToggleRow` in the Appearance group.
- [x] **U2-W7** — station-dot hit target was 22×22 against WCAG 2.2 2.5.8's
      24×24 (AA). `anchors.margins: -6` → `-7`.
- [x] **U2-O3** — the direction arrow's `x`/`y`/`rotation` animated at 600 ms
      against a 100–150 ms budget for a small element; now 300 ms. The 1000 ms
      `CoordinateAnimation` was deliberately left alone (it paces real-world
      motion to the data cadence, not a UI transition) with a comment saying so.
- [x] **U2-O5** — three files animated the scrollbar handle's opacity without
      checking `reducedMotion`, unlike every other animation. Fixed in all three
      rather than only the one that prompted it; the new panel uses the gated form.

### ✅ Verification
- [x] Clean `linux-release` build, no warnings; `ctest` **6/6** — the new
      `trainfilter` target joins railgraph / timetablemodel / timetablefilter /
      compositionmodel / digitrafficformat.
- [x] `tests/tst_trainfilter.cpp` (10 slots) runs the proxy against the **real**
      `TrainListModel`, not a stub: the proxy resolves its role numbers from the
      source's `roleNames()`, so a stub with a different role table would
      exercise the wrong code.
- [x] Discriminating power checked by mutation, per the house rule. Caching the
      role numbers *after* delegating to the base `setSourceModel` fails
      `cachesRolesBeforeBaseReset` — that is the exact fail-open ordering bug
      `TimetableFilterModel` shipped with once, so the test exists to stop it
      recurring in a second proxy. Swapping the rows-only filter change for a
      full model reset fails `refilterDoesNotResetTheModel` (row counts can't
      see the difference; a reset discards the ListView's delegates and scroll
      position, which is why this is a proxy at all).
- [x] Contrast figures computed with the WCAG 2 relative-luminance formula
      against the actual basemaps (`#f7f7f5` Positron / `#1b1b1b` Dark Matter),
      not eyeballed.
- [x] App launched against live data (persistent, not a smoke-timeout) with an
      empty log — no QML warnings.
- [ ] 📋 Not yet eyeballed by a human: the dark-mode marker palette on the live
      map, and a screen-reader pass over the list (the `Accessible` wiring is
      inspection-verified only).

---

## Kill the Windows.h min/max clash at the source + build the role tables once

The last two code items from the `qt-cpp-review` audit's open list. A third was
closed by disproving its premise rather than by changing code — see the ticked
`QHash`-by-value entry under **Known issues / follow-ups**.

### ♻️ `NOMINMAX` once, instead of parenthesising eight call sites
- [x] `Windows.h` defines `min`/`max` as macros, which eat any unparenthesised
      `std::min`/`std::max` in a TU that pulls it in. Eight bare calls were
      flagged (`TrackService.cpp`, `DigitrafficClient.cpp`, `TrainListModel.cpp`);
      `RailGraph.cpp` had already been written defensively as `(std::min)(…)`.
      Rather than edit each call and rely on remembering the idiom forever,
      `CMakeLists.txt` now defines `NOMINMAX` (plus `WIN32_LEAN_AND_MEAN`) for
      every target on `WIN32`. Covers the eight, and anything added later.
- [x] The existing `(std::min)` parens in `RailGraph.cpp` are left alone — now
      redundant, but harmless, and churning them would only widen the diff.

### ♻️ Build the role tables once
- [x] `TrainListModel::roleNames()` rebuilt a 14-entry `QHash` on every call and
      `TrackListModel::roleNames()` a 2-entry one. Both are now function-local
      `static const` tables, so the call is a COW refcount bump. Qt calls this
      once per view attachment, so this is tidiness rather than a measured win —
      it is on the list because it costs nothing and cannot alias (the table is
      immutable and never rebuilt), which is exactly what made the sibling
      `QHash`-by-value item *not* worth doing.

### ✅ Verification
- [x] Clean `windows-llvm` build, no warnings; `ctest` 5/5.
- [x] `NOMINMAX` confirmed to reach the compiler (49 compile rules in
      `build.ninja` carry `-DNOMINMAX`), and confirmed to *matter*, on the
      toolchain that actually has the bug. llvm-mingw's `windows.h` does not
      define the macros, so the clash does not reproduce there — under MSVC it
      does: `#include <windows.h>` + a bare `std::min(1, 2)` fails with
      `error C2589: '(': illegal token on right side of '::'`, and compiles clean
      with `/DNOMINMAX`. The audit item's "matters once `windows-llvm` is built"
      was half right: it is the `windows-msvc` preset that needed this.
- [x] The role tables are byte-identical to before — the diff adds only the
      `static const` wrapper and the `return`, no entry changed. Behaviour is
      inspection-verified rather than test-covered: neither hand-written model has
      a unit test (unlike the QRangeModel-backed ones), and a missing role would
      hard-error in QML at view attachment.

---

## Pin the role enums' underlying type

One item from the `qt-cpp-review` audit's still-open list.

### ♻️ `: int` on the two hand-written `Role` enums
- [x] `TrackListModel::Role` and `TrainListModel::Role` were unscoped enums with
      no explicit underlying type, so the compiler picks one that fits the current
      enumerators — meaning adding a role can silently change the enum's size.
      Both now say `enum Role : int`, matching the `int` that
      `QAbstractItemModel::data()` takes and that the values travel as across the
      QML/meta-object boundary. Comment added on each so it doesn't get dropped.
- [x] Swept `src/` rather than only the two the audit named: these are the only
      unscoped enums in any header. `MqttCodec.h`'s `PacketType` already had
      `: quint8`. The QRangeModel-backed models (`TimetableModel`,
      `CompositionModel`, …) have no role enum at all — their roles come from
      gadget `Q_PROPERTY`s.

### ✅ Verification
- [x] Clean `windows-llvm` build, no warnings; `ctest` 5/5.
- [x] Confirmed the change does what it claims, rather than assuming: a throwaway
      translation unit with `static_assert(std::is_same_v<std::underlying_type_t<
      Role>, int>)` for both enums plus
      `static_assert(NearestNeighborRole == Qt::UserRole + 14)` compiles clean, so
      the underlying type is pinned *and* no role value shifted.

---

## One spelling of `roleFor()` across the tests

The last item the `tst_timetablefilter` PR left open. Resolved by collapsing the
duplicates rather than sharing them: every test target here deliberately lists
only the sources it pins, and a common header would have been the first thing to
break that shape for a three-line helper.

### ♻️ The two older loops become the one-liner
- [x] `tst_timetablemodel.cpp` and `tst_compositionmodel.cpp` each iterated
      `roleNames()` to reverse-map a role name to its id; `tst_timetablefilter.cpp`
      already used `roleNames().key(name, -1)`, which is the same lookup and the
      same spelling production `TimetableFilterModel` uses. All three now read
      identically, so there is nothing left to drift.
- [x] Comment records *why* the reverse lookup is unambiguous — role names come
      from `Q_PROPERTY` names, which are unique per metaobject — since that is the
      only thing that makes `QHash::key()` safe here.
- [x] Dropped the now-unused `#include <QHash>` from `tst_compositionmodel.cpp`.
      `tst_timetablemodel.cpp` keeps its copy: it still names `QHash` directly in
      `exposesExpectedRoleNames`.

### ✅ Verification
- [x] Clean `windows-llvm` build, no warnings; `ctest` 5/5.
- [x] The collapse doesn't weaken what the helper caught: renaming
      `CompositionVehicle`'s `vehicleType` `Q_PROPERTY` still fails
      `tst_compositionmodel`, so the one-liner discriminates exactly as the loop
      did.

---

## `setSourceModel` cached the filter role too late

The one item the `tst_timetablefilter` PR left open, now confirmed as a real
defect rather than a theoretical one, and fixed.

### 🐛 The role was cached after the base class had already emitted
- [x] `TimetableFilterModel::setSourceModel` delegated to
      `QSortFilterProxyModel::setSourceModel` *first* and cached the `"stopping"`
      role number afterwards. The base emits `modelReset` from inside its own
      `endResetModel()`, and the proxy builds its row mapping lazily on the first
      query after that — so a client already attached to the proxy filters
      through `m_stoppingRole == -1`, takes the fail-open branch, and the
      unfiltered mapping it builds is *kept*. Every passing point stayed visible
      until something else invalidated the filter. In the app that client is the
      timetable `ListView`, because `sourceModel` is a QML binding.
- [x] Fix is the ordering: cache the role, then delegate. One line moved, plus a
      comment saying why the order is load-bearing so it doesn't get "tidied"
      back. `src/doc/TimetableFilterModel.md` updated to match — it documented
      the old sequence.

### ✅ Verification
- [x] Confirmed as a live defect *before* the fix, not assumed: the new
      `cachesStoppingRoleBeforeBaseReset` slot queries `rowCount()` from a
      `Qt::DirectConnection` `modelReset` handler and failed against the old code
      with `Actual (rowsDuringReset): 3` against `Expected: 2` — all three rows
      unfiltered, exactly the predicted fail-open.
- [x] Clean `windows-llvm` build, no warnings; `ctest` 5/5, `tst_timetablefilter`
      10/10. Reverting the ordering fails the new slot again.
- [x] No sibling callers to fix: `TimetableFilterModel` is the only
      `QSortFilterProxyModel` in `src/`, so the root cause is fixed once.

---

## `tst_timetablefilter` — the last untested model

`TimetableFilterModel` was the one model in `src/` with no test. It is also the
one whose value is invisible to row-count assertions, so the test is built around
what a regression would actually break.

### ✅ New `tests/tst_timetablefilter.cpp` (ctest `timetablefilter`)
- [x] Six slots over the real `TimetableModel` as source (not a stub — the
      proxy's cached `"stopping"` role is tied to the QRangeModel-derived role
      table, so a stub would test the wrong thing): passing points dropped when
      collapsed, `showAll` reveals them, roles pass through, `proxyRowForSource`
      maps the NEXT-stop row across the filter's row shift, re-filtering after a
      source reset (the live-MQTT `setStops` path), and the fail-open branch when
      the source has no `"stopping"` role at all.
- [x] The toggle is pinned by its **signal protocol**, not just its row count:
      `rowsInserted`/`rowsRemoved`/`modelReset` spies assert PSL enters and leaves
      at proxy row 1 with zero resets. A reset produces the identical row set, so
      row counts cannot see the difference — but it discards the ListView's
      instantiated delegates and scroll position, which is the entire reason this
      proxy exists instead of zero-height delegates.
- [x] Role coverage names the 12 `required property` roles the
      `TrainDetailPanel.qml` delegate declares (a missing one hard-errors at
      runtime). Comparing `proxy.roleNames()` to `source.roleNames()` was tried
      first and dropped: `QAbstractProxyModel` overrides `roleNames()` to forward
      to the source, so that assertion holds for *any* implementation.

### ✅ Verification
- [x] Clean `windows-llvm` build, no warnings; `ctest` 5/5.
- [x] Discriminating power checked by mutation, per the house rule: replacing
      `beginFilterChange`/`endFilterChange(Rows)` with a full model reset fails
      the test, as does gutting `filterAcceptsRow`, stubbing the cached
      `"stopping"` role to −1, or dropping a `Q_PROPERTY` from `TimetableStop`.
      One mutation did *not* fail — deleting the range guard in
      `proxyRowForSource` — because `index()` on an out-of-range row already
      returns an invalid index whose `row()` is −1. That guard is redundant
      rather than untested, and was left alone.

### 📋 Left open
- [x] `TimetableFilterModel::setSourceModel` caches the `"stopping"` role *after*
      delegating to the base, whose `endResetModel()` therefore fires while the
      role is still −1. **Confirmed real and fixed** — see "`setSourceModel`
      cached the filter role too late" above.
- [x] `roleFor()` now exists three times across `tests/` with two different
      bodies. Harmless (role names are unique per metaobject) but it is the drift
      pattern `tst_digitrafficformat` was written to stop. **Resolved by
      collapsing, not by sharing** — see "One spelling of `roleFor()` across the
      tests" above: every test target stays standalone, which is this repo's
      established shape, and the three copies are now the same one line.

---

## Shared Digitraffic formatting helpers + `qt-cpp-review` follow-ups

Seven items from the `qt-cpp-review` audit's Left-open list below. One of them
turned out not to be a real defect — see the correction.

### ♻️ One definition of the formatting both timetable panels use
- [x] New header-only `src/DigitrafficFormat.h` (`digitraffic` namespace, the
      same idiom as `MqttCodec.h` / `Projection.h`) holding `parseIso()`,
      `hhmm()` and `causeText()`. `StationBoardService` and
      `TrainDetailsService` each carried a private copy of the timestamp
      formatter, and the causeCode→causeText composition was duplicated
      verbatim between `rebuildBoard()` and `rebuildStops()`; both services now
      call the shared helpers and hold no formatting logic of their own.
      `StationBoardService`'s separate ad-hoc `sortTime` parse folds into
      `parseIso()` too. Documented in `src/doc/DigitrafficFormat.md`.

### ✅ The audit's `hhmm()` divergence was a false alarm — corrected
- [x] The audit recorded `TrainDetailsService::hhmm()` as missing
      `StationBoardService::hhmm()`'s `Qt::ISODate` fallback, so a timestamp
      without fractional seconds would silently blank in the detail panel while
      still rendering on the station board. **Not reproducible.** When
      *parsing*, `Qt::ISODateWithMs` treats the fractional part as optional and
      accepts exactly the same strings as `Qt::ISODate` — the two enums differ
      only in `toString()`. Verified two ways: deleting the fallback changed no
      test outcome (mutation test), and a direct probe over eight timestamp
      shapes had both enums accepting all eight. So the two copies had always
      agreed and the fallback was dead code; it is not carried into the shared
      helper. `tst_digitrafficformat` now pins the both-forms behaviour, so a
      future change in Qt's parser fails the build instead of silently blanking
      times in the panels.

### 🐛 A truncated FMI response replaced the weather overlay with partial data
- [x] `FmiWeatherClient::handleData()` never checked
      `QXmlStreamReader::hasError()` after its parse loop, so a truncated or
      malformed WFS response pushed whatever records happened to parse first
      into the model as if it were a complete national overlay. It now bails on
      a parse error — keeping the previous complete overlay, since the 10-minute
      poll retries anyway — and emits a `qWarning` naming the failing line and
      reason. That is the first diagnostic logging in `src/`; there was no
      `qWarning`/`qDebug` anywhere in the C++ layer before this.

### 🐛 MQTT packet identifiers wrapped through 0
- [x] `m_packetId` (`quint16`, incremented at three bare `m_packetId++` call
      sites) wrapped to 0 after 65535 SUBSCRIBE/UNSUBSCRIBEs, and 0 is not a
      valid packet identifier in MQTT 3.1.1. All three sites now go through a
      `nextPacketId()` helper that wraps back to 1. Reachable only after a very
      long session of train selections, but free to fix; the helper preserves
      the existing id sequence (first SUBSCRIBE still uses 1).

### ♻️ The timetable rebuild copied the stop vector three times
- [x] `TimetableModel::setStops()` now takes its vector **by value** and
      `std::move()`s it into the backing container, and
      `TrainDetailsService::rebuildStops()` moves its resolved vector in — one
      copy per rebuild instead of three. This path runs on every live MQTT
      update for the currently selected train. `src/doc/TimetableModel.md`
      updated for the new signature. Left `StationBoardModel::setRows()` on the
      const-ref signature deliberately: the board rebuilds once per fetch, not
      per live update, so the same change there would be churn without a reason.

### 🐛 A TLS failure was undiagnosable on all five network clients
- [x] None of the four `QNetworkAccessManager` owners nor
      `DigitrafficMqttClient`'s `QWebSocket` handled `sslErrors`, so a
      certificate problem surfaced only as a generic "request failed" /
      "Socket error" with no reason attached. New header-only
      `src/NetworkDiagnostics.h` (`netdiag` namespace) wires one logging handler
      per manager; the WebSocket's differently-shaped signal is inlined at its
      single call site so Qt WebSockets stays out of a header that four
      non-WebSocket translation units include. Guarded on `QT_CONFIG(ssl)` so an
      SSL-less Qt still compiles.

      Deliberately **no** `ignoreSslErrors()` anywhere: these are public,
      credential-free endpoints, but silently accepting a bad certificate would
      turn a diagnostics gap into a real vulnerability. The request still fails
      exactly as before — only the reason is now recoverable.

### ♻️ `TrainDetailsService` dereferenced `m_fleet` where its sibling guards
- [x] `onStationNames()` / `onCauseCategoryNames()` dereferenced `m_fleet`
      unconditionally while the near-identical `StationBoardService` methods
      guard with `if (m_fleet)`. Not reachable today (both are only invoked from
      inside `setFleet`'s own `if (m_fleet)` branch, or by a signal from a live
      fleet), so this is drift between two sibling classes rather than a live
      bug — but it is the kind of drift that becomes a crash the first time
      someone adds another caller. Guarded to match.

### ✅ Verification
- [x] Clean `macos-clang` rebuild (`--clean-first`), zero compiler warnings;
      `ctest` 4/4 — the new `digitrafficformat` target joins railgraph /
      timetablemodel / compositionmodel. The new test's discriminating power was
      itself checked by mutation, which is how the false alarm above surfaced.
- [x] The TLS handler was exercised end-to-end against a known bad-certificate
      host (`self-signed.badssl.com`) with a throwaway probe: it logged
      *"TLS error for https://self-signed.badssl.com/: The certificate is
      self-signed, and untrusted"* and the request still failed with
      `QNetworkReply::SslHandshakeFailedError` — confirming the handler both
      fires and does not suppress the failure. `QT_FEATURE_ssl` is 1 in this
      Qt 6.11.1 build, so the guarded code is compiled in rather than stubbed.
- [x] Not eyeballed in the running app: every remaining change is either
      behaviour-preserving or on an error path (malformed XML, 65535-message
      wrap, bad certificate) that normal use doesn't reach.

---

## `qt-cpp-review` audit — src/ codebase scan

Read-only review (lint + 6 parallel deep-analysis agents) over all of `src/`.
No code changed. Model contracts, ownership/lifecycle, and thread safety came
back clean; open items below are from API/correctness, error handling, and
performance/quality.

### 📋 Left open
The first seven items below are now closed — see "Shared Digitraffic formatting
helpers + `qt-cpp-review` follow-ups" above, which also records why the `hhmm()`
one was a false alarm. The rest are still open.

- [x] `StationBoardService::rebuildBoard()` and `TrainDetailsService::rebuildStops()`
      duplicate the causeCode→causeText composition logic (added by the two
      delay-cause sessions). Extract one shared helper
      `(causeCode, causeDetailedCode, categoryNames, detailedCategoryNames) -> QString`.
- [x] `TrainDetailsService::hhmm()` (`TrainDetailsService.cpp:25-33`) lacks the
      `Qt::ISODate` fallback that `StationBoardService::hhmm()`
      (`StationBoardService.cpp:21-29`) has — a timestamp missing fractional
      seconds silently blanks in the train-detail panel but still renders on
      the station board. Extract one shared timestamp-parsing helper.
      **Premise disproved:** the two parse modes are identical when parsing, so
      the panels never disagreed. Helper extracted anyway; fallback dropped.
- [x] `TimetableModel::setStops()` + `TrainDetailsService::rebuildStops()`
      copy the stop vector 3x per rebuild (fires on every live MQTT update for
      the selected train) instead of moving. `TimetableModel.cpp`'s
      `m_stops = rows;` should be `m_stops = std::move(rows);`, and
      `rebuildStops()` should move `resolved` into `setStops()`.
- [x] `FmiWeatherClient::handleData()` (`FmiWeatherClient.cpp:81-111`) never
      checks `QXmlStreamReader::hasError()` after the parse loop — a
      truncated/malformed response silently pushes partial data to the model
      with no error signal.
- [x] `m_packetId` in `DigitrafficMqttClient` (`quint16`, unguarded increment)
      wraps to 0 after 65535 SUBSCRIBE/UNSUBSCRIBE calls, which MQTT 3.1.1
      treats as an invalid packet id. Cheap fix: `if (++m_packetId == 0) m_packetId = 1;`.
- [x] `DigitrafficMqttClient`'s `QWebSocket` connection (`DigitrafficMqttClient.cpp:24-33`)
      has no `sslErrors` handler (the four `QNetworkAccessManager` owners have
      the same gap — low severity, public credential-free endpoints, but no
      diagnostic detail on a cert failure today).
- [x] `TrainDetailsService::onStationNames()`/`onCauseCategoryNames()`
      dereference `m_fleet` unconditionally; the near-identical
      `StationBoardService` methods guard with `if (m_fleet)`. Not currently
      exploitable, but the two sibling classes have drifted — add the guard
      for consistency.
- [x] Six bare `std::min`/`std::max` calls in `TrackService.cpp:102-112` (plus
      one each in `DigitrafficClient.cpp:174` and `TrainListModel.cpp:354`)
      aren't parenthesis-protected against the Windows.h macro clash — matters
      once the `windows-msvc`/`windows-llvm` presets are actually built.
      **Done** — fixed once via `NOMINMAX` rather than per call site; see
      "Kill the Windows.h min/max clash at the source" above.
- [x] Two unscoped enums without an explicit underlying type
      (`TrackListModel.h:26`, `TrainListModel.h:100`) risk a BiC break; add
      `: int` to both. **Done** — see "Pin the role enums' underlying type" above.
      A sweep confirmed these were the only two: `MqttCodec.h`'s `PacketType`
      already had `: quint8`.
- [x] `DigitrafficClient`'s `stationNames()`/`causeCategoryNames()`/
      `detailedCauseCategoryNames()` (`DigitrafficClient.h:69,75,82`) return
      `QHash` by value, copied on every call — likely negligible given call
      frequency, worth a `const&` pass only if profiling ever shows otherwise.
      **Closed as declined**, on the premise being wrong rather than the cost
      being acceptable: `QHash` is copy-on-write, so return-by-value is an atomic
      refcount bump, not a copy of the table. All six call sites are
      `m_x = m_fleet->y();` — they copy into a member regardless, so `const&`
      would save one refcount bump each, at call sites that run once per one-shot
      metadata fetch. It would also hand out a reference into a member that
      network replies rebuild, which is strictly worse than a COW handle. No
      change made.
- [x] `TrainListModel`/`TrackListModel`'s hand-written `roleNames()` rebuild
      the role hash on every call instead of caching it — likely harmless
      since Qt/QML calls it once per view attachment, but cheap to cache.
      **Done** — function-local `static const` in both; see "Build the role
      tables once" above.

Not left open (verified non-issues during the review): the lint pass's five
`QString::arg()` "%2 but only 1 .arg()" hits are all false positives (chained
`.arg().arg()` or the two-arg `arg(a, b)` overload, which the single-line
scanner doesn't parse); `TrainListModel.cpp:91`'s `default:` in a role
`switch` was traced and all 14 roles are in fact handled; the pervasive
direct-brace-init style (`Type var{args};`) is this codebase's established
idiom, not a defect.

---

## `qt-ui-design` audit — Warning findings

The five Warning-tier findings from the same audit pass.

### 🐛 Carriage cells were pointer-only despite carrying rich `Accessible.description`
- [x] Each carriage cell (`TrainDetailPanel.qml`) now sets `activeFocusOnTab: true`
      and shows the same accent focus border used elsewhere (thicker when
      focused) instead of only on hover; `ToolTip.visible` now also triggers on
      `car.activeFocus`, so the type/power/amenity detail has a keyboard path,
      not just a mouse one. Verified by tabbing through an IC train's carriage
      strip: each cell gets a visible focus ring and its own tooltip in order.

### ♻️ Compact toggle rows and close buttons sat below the 44 px desktop guideline
- [x] Bumped `ToggleRow` (24→32 px), `TrainDetailPanel`'s "Show all timing
      points" checkbox (24→32 px), both panels' close buttons (26→32 px), and
      `InfoPanel`'s Appearance segmented control (30→32 px) — a step toward the
      44 px guideline without doubling the sidebar's height (five toggles stack
      per screen).

### ♻️ Carriage grid's fixed-pixel cells didn't defend against text overflow
- [x] Added `clip: true` to the carriage cell body and `elide: Text.ElideRight`
      to the car-number label, so a label that outgrows its cell (e.g. under
      OS "Large text" scaling) is contained/truncated instead of spilling into
      neighbouring cells. Left the compact `panelBody`/`TypeScale` base as-is —
      that's a documented, deliberate "dense HUD" choice, not a bug.

### 🐛 Reduced-motion opt-out had three gaps
- [x] `Theme.reducedMotion` gated the LIVE pulse, marker glide, and direction
      arrow, but not `TrainMarker`'s selection-scale bump or the two side
      panels' opacity fades (`Main.qml`) — all three now check it too.

### ✨ No feedback while a refresh is in flight
- [x] `DigitrafficClient` gained a `loading` property (`Q_PROPERTY(bool
      loading …)`), true from the moment `refresh()` issues its position +
      category requests until both replies land (a paired increment/decrement
      counter, `adjustPending()`, so the two in-flight requests don't
      double-fire the signal). The sidebar's Refresh button now reads
      "Refreshing…" and disables itself for the round-trip instead of sitting
      inert (Doherty Threshold). Verified live: clicking Refresh flips the
      button text immediately and it reverts once the fetch completes.

### 📋 Left open
- [ ] Station dots remain pointer-only. Trains no longer are: the searchable train
      list (U2-C1) shipped later. Original note: map markers and station dots remain
      pointer-only (Tab-reaching an individual train/station to open its panel). This is a bigger,
      previously-declined scope item — the project's own history notes it
      "needs a train list view, out of scope now that the list-dependent
      feature ideas were declined" — so it's left as a known limitation rather
      than silently re-opening that decision.

### ✅ Verification
- [x] Clean `windows-llvm` build; `ctest` 3/3. All five fixes eyeballed live
      (see notes above); no regressions in the sidebar's visual density.

---

## `qt-ui-design` audit — Critical findings (ToggleRow icon, amenity colour)

Two Critical findings from a fresh `qt-ui-design` audit pass over the QML surface.

### 🐛 `ToggleRow` checkmark regressed to hardcoded `pixelSize`
- [x] Every label in the app was migrated to `font.pointSize` (so text follows
      the OS "Large text" scale) except `ToggleRow`'s checkmark, which still
      drew a raw `"✓"` glyph at `font.pixelSize: 11` — the sole `pixelSize`
      survivor in the whole `qml/` tree, and inconsistent with the `AppIcon`
      component used for every other check/close glyph. `ToggleRow` backs the
      sidebar's Commuter/Long-distance/Cargo/Siding/Weather toggles. Swapped
      for `AppIcon { name: "check"; size: TypeScale.panelIconSm }`
      (`ToggleRow.qml`), matching `TrainDetailPanel`'s own checkbox.

### 🐛 Carriage amenity dots: colour was the sole carrier, hover the only disclosure
- [x] The catering/accessible/family/pet dots on each carriage cell
      (`TrainDetailPanel.qml`) were bare colour-only circles, with the meaning
      exposed only via a hover `ToolTip` (pointer) or `Accessible.description`
      (screen reader) — a sighted, keyboard-only user had no way to tell them
      apart (WCAG 1.4.1 Use of Color). Each badge now shows the amenity
      string's own first letter (C/A/F/P) so the dots are distinguishable
      without relying on hue at all. Ink colour picked via a new
      `Theme.inkFor(fill)` — the WCAG relative-luminance formula extracted
      from `TrainMarker`'s marker-label ink picker so both call sites share
      one implementation; `TrainMarker` keeps its local wrapper only for its
      saturated-red special case before delegating to `Theme.inkFor()`.

### ✅ Verification
- [x] Clean `windows-llvm` build; `ctest` 3/3. Both fixes eyeballed live:
      confirmed the sidebar toggles render a crisp check icon, and confirmed
      an IC train's carriage strip shows legible white "P"/"C" and dark
      "A"/"F" letters on their respective amenity-colour badges.

---

## Sidebar polish — scrollbar overlap, duplicate track count

Two UI issues spotted by the user while eyeballing the running app.

### 🐛 Sidebar ScrollBar overlapped text
- [x] `InfoPanel`'s `ColumnLayout` filled the full `Flickable` width, leaving no
      gutter for the `ScrollBar` docked on the right edge — invisible while the
      panel's content fit without scrolling, but the recent `panel*` type-scale
      pass added enough rows that it now does, and the thumb drew on top of the
      last few pixels of every `fillWidth` row (worst on the wrapped attribution
      text). Reserved a 12 px gutter (`width: flick.width - 12`) so the thumb no
      longer sits on top of content (`InfoPanel.qml`).

### 🐛 Track-segment count shown twice, and disagreeing
- [x] The sidebar showed **two** track-segment counts that didn't match: the
      live viewport-filtered count (`trackCount`, e.g. "2514 track segments")
      next to a one-time "N track segments ready" status line reporting the
      *total* baked network (e.g. "4934"). Root cause: `TrackService` set that
      status once after the initial load and never cleared it, permanently
      blocking `statusText`'s intended fallback to the live train-fetch status
      (`trackService.status.length > 0 ? trackService.status : trainClient.status`
      in `Main.qml`). Cleared the status on success instead of reporting the
      total (`TrackService.cpp`) — the live count already conveys what's
      rendered, and the status line now correctly shows the live train-fetch
      status ("N trains • updated HH:MM:SS") once tracks finish loading.

### ✅ Verification
- [x] Clean `windows-llvm` build. Both fixes eyeballed live: shrank the running
      app's window to force the sidebar into scroll mode and confirmed the
      thumb no longer overlaps any row (including the wrapped attribution
      text); confirmed the sidebar now shows a single track count and the
      status line falls through to the live train-fetch status after load.

---

## Weather overlay switched to FMI open data

The road-weather proxy is replaced with real weather observations.

### ♻️ FMI observations replace the Fintraffic road-weather proxy
- [x] New `FmiWeatherClient` fetches `opendata.fmi.fi` WFS
      (`fmi::observations::weather::simple`, `parameters=temperature`, whole-country
      bbox, last-30-min window) and keeps each station's latest reading. The simple
      format is flat XML (`BsWfsElement`: coordinate + time + value inline), parsed
      with `QXmlStreamReader` — one request, so the old two-stage
      station-metadata + data fetch collapses into one. `NaN` values (missing
      sensor) are skipped. Poll every 10 min (FMI's reporting cadence).
- [x] `RoadWeatherClient` deleted; `WeatherPoint` drops the unused `name` role
      (the map chips never showed it and FMI simple has no station names).
      Sidebar toggle relabelled "Weather" (`showWeather`) — no proxy disclaimer
      needed now that it's actual weather-station data.

### ✅ Verification
- [x] Clean `windows-llvm` build; `ctest` 3/3. The client's exact query verified
      against live FMI data (~190 stations return temperature records).
      Chip rendering on the running map not yet eyeballed (same delegate as
      before, only the model source changed).

---

## Panel/marker type scale + crisper small text

### 🐛 Side-panel and marker text too large
- [x] `TypeScale` gained a `panel*` role family (`panelCaption`/`panelBody`/
      `panelSubhead`/`panelTitle` + matching icon sizes) at a fixed 0.75×
      `panelScale`, alongside the existing plain roles. `InfoPanel`,
      `TrainDetailPanel`, `StationBoardPanel`, `ToggleRow`, and the train
      marker badge text (`TrainMarker.qml`) now reference the `panel*` roles;
      the FMI weather map chip still uses the plain scale (untouched — not
      flagged).

### 🐛 Blurry small text on train markers
- [x] Shrinking the marker text to `panelCaption` (8.25 pt) exposed the
      softness of Qt Quick's default `Text.QtRendering` (GPU distance-field
      glyphs) at small sizes. Set `renderType: Text.NativeRendering` on the
      three `TrainMarker.qml` labels (badge, speed, delay) — platform-hinted
      rasterisation, crisp at small sizes, and fine here since this text is
      never transformed/scaled (NativeRendering's one real limitation).

### ✅ Verification
- [x] Clean `linux-release` build after each step; `ctest` 3/3; app launched
      (persistent, not just a smoke-timeout) and eyeballed live by the user,
      who confirmed the result looks good.

---

## Marker declutter near busy termini (e.g. Helsinki)

### ✨ Density-aware label suppression
- [x] Qt Location has no built-in marker clustering (`MapItemView` is a plain
      model→delegate repeater — checked against the Qt 6.11 docs), so this is
      app logic. `TrainListModel` now precomputes `nearestNeighborMeters` for
      every row once per REST snapshot (O(n²) over the live fleet, but only
      every 60 s, so trivially cheap); MQTT single-train upserts don't
      recompute it since a terminus is essentially stationary between polls.
- [x] `Main.qml`'s train delegate combines that with a zoom/latitude-derived
      ground resolution (`map.metersPerPixel`, standard spherical-Mercator
      formula) so `labelsVisible` drops to a bare dot whenever another train
      is closer than ~30 px on screen — on top of the existing zoom < 8
      country-scale collapse. A stationary cluster at a terminus platform now
      reads as dots instead of overlapping text badges.

### ✅ Verification
- [x] Clean `linux-release` build; app launches with no QML warnings; `ctest`
      3/3. Not yet eyeballed against a live cluster of trains at Helsinki
      (needs the app running against live Digitraffic data at the right time
      of day).

---

## Feature batch — station board, punctuality stats, road-weather overlay

Three of the deferred feature ideas, built API-first (endpoints verified against
live Digitraffic before coding).

### ✨ #1 Station departure board
- [x] Passenger stations render as clickable dots (`StationListModel`, populated
      from the existing /metadata/stations fetch — passenger stations only, shown
      at zoom ≥ 9). Clicking one opens a board panel.
- [x] `StationBoardService` fetches `/live-trains/station/{code}` (same train-object
      shape the app already parses) and turns each calling train into a board row
      (`StationBoardModel`): time + live estimate, destination, track, delay,
      arriving/departing. `StationBoardPanel.qml` lists them, sorted by time.
- [x] Shares the right-side slot with the train detail panel — selecting a station
      clears any train selection and vice versa, so they never overlap.

### ✨ #5 Punctuality stats
- [x] No stats endpoint exists, so it's aggregated **client-side** from the
      `/live-trains` delay data already polled each cycle (`DigitrafficClient::`
      `recomputePunctuality`): % on time (≤5 min) per broad category, shown as a
      sidebar caption line. No extra request.

### ✨ #4 Road-weather overlay (labelled as road, not rail)
- [x] The rail API publishes **no** weather; this uses Fintraffic **road** weather
      (`tie.digitraffic.fi`) as a nearby-conditions proxy, clearly labelled as such.
      `RoadWeatherClient` fetches station coords once + air temperature (`ILMA`
      sensor) on a slow timer; `WeatherStationModel` feeds a map layer of
      temperature chips. Off by default (idle, no traffic) behind a sidebar
      "Road weather" toggle.

### ✅ Verification
- [x] Clean `linux-release` build; app launches with no QML warnings; `ctest` 3/3.
      Endpoints (`/live-trains/station`, road weather stations + data) verified
      against live data before implementation. Interactive click/toggle paths not
      yet eyeballed on the running map.

---

## UI-audit accessibility fixes — marker contrast, type scale, a11y, panel overflow

Four `qt-ui-design` audit findings, applied to the QML surface (no C++). PR #41.

### 🐛 Marker label contrast (WCAG)
- [x] `TrainMarker` capsule labels hardcoded white ink, which fell below 4.5:1 on the
      light train hues (cyan/orange/pink/stale-grey). New `inkFor()` picks black or
      white by true sRGB relative luminance — per train type, mirroring
      `Theme.accentText` — and `labelInk` drives the badge, km/h and `+N min` labels.

### ♻️ Type scale + accessibility polish
- [x] Capsule labels routed through `TypeScale.caption` (were raw 9/11 px; the 9 px
      sub-labels sat below the scale's documented 11 px floor).
- [x] Carriage cells expose `Accessible.name`/`description` (type · power · amenities)
      so that detail is reachable without the hover tooltip (`TrainDetailPanel.qml`).
- [x] `InfoPanel` wraps its content in a `Flickable` and caps its height to the space
      below the top margin, so a short window scrolls the card (themed scrollbar)
      instead of clipping the lower sections off-screen (`InfoPanel.qml`).

### ✅ Verification
- [x] Clean `linux-release` build (qmlcachegen validates the QML); smoke-launched with
      an empty log (no QML warnings). Deferred: keyboard-reachable markers and sidebar
      cursor consistency (audit #3/#6) — see **Still open** below.

---

## Track-category styling + themed timetable scrollbar

PR #38. Running lines vs sidings now read distinctly, and the timetable scrollbar
matches the dark panel.

### ✨ Track categories by `paaraide`
- [x] `RailGraph`/`TrackService` carry each segment's `paaraide` main-track flag
      through to a `mainTrack` role on `TrackListModel`; the `Main.qml` track delegate
      draws running lines bolder/opaque (`Theme.railColor`, width 2.2) and sidings
      thinner/dimmer (`Theme.railSidingColor`, width 1.3). Sidings hide via the legend
      toggle.

### ✨ Themed timetable scrollbar
- [x] The timetable `ScrollBar` gets a thin muted-ink handle that fades in on
      hover/press, reading correctly on the dark card (`TrainDetailPanel.qml`).

---

## Map/legend polish — filters, cause text, breadcrumb trail

Four small features, each reusing an existing service/pattern rather than
adding new architecture.

### ✨ Track-category legend + siding toggle
- [x] `InfoPanel` legend swatches (`Theme.railColor` / `railSidingColor`) plus a
      "Show sidings" toggle (`showSidings`); the track `MapPolyline` delegate in
      `Main.qml` hides non-`mainTrack` segments when it's off.

### ✨ Train-type filter
- [x] `InfoPanel` gained `showCommuter` / `showLongDistance` / `showCargo`
      toggles + `categoryVisible(category)`; the `TrainMarker` delegate binds
      `visible` to it. An unrecognised/empty category (metadata not loaded yet)
      always shows, so trains never vanish at startup.
- [x] New shared `ToggleRow.qml` (labelled checkbox, keyboard-focusable with a
      focus ring, mirrors the Appearance segment's accessibility pattern) —
      4 call sites (siding + 3 category toggles) justified factoring it out.

### ✨ Delay-cause text on the timetable
- [x] `DigitrafficClient` fetches `/metadata/cause-category-codes` once
      (mirrors the existing one-shot station-names fetch) and exposes
      `causeCategoryNames()` (categoryCode -> Finnish name).
- [x] `TrainDetailsService::buildStops()` captures each stop's top-level cause
      `categoryCode` (departure preferred over arrival, like `delayMinutes`);
      `rebuildStops()` resolves it to `TimetableStop::causeText`, shown as an
      italic caption line under the track/passing label in
      `TrainDetailPanel.qml`. Only the top-level code is resolved (not
      `detailedCategoryCode`/`thirdCategoryCode`) — coarser, but one fetch.

### ✨ Breadcrumb trail for the selected train
- [x] `Main.qml` appends the selected train's snapped position (from the
      existing `matchInfoFor()` 750 ms poll) to `win.trailPoints` (capped at 8),
      reset on selection change, rendered as a fading `MapPolyline`. No new
      C++/model state — reuses the same diagnostics feed as the route/connector
      overlay.

---

## Track accuracy — Tier 2 (topology-routed map matching)

Route-constrained map matching: markers now follow each train's *scheduled* path
through double-track and junctions, and a stopped train pins to its booked
platform track. Plan + findings in `docs/track-accuracy-tier2-plan.md`.

### ✨ Re-bake with identity + topology + station crosswalk
- [x] **Schema-v2 blob** (`scripts/bake_rails.py`): keeps per-track `tunniste`,
      `paaraide`, `kaupallinenNumero`, `seuraavatRaiteet`, `viereisetRaiteet`,
      `rautatieliikennepaikat`, `ratakmvalit` (was geometry-only), and bakes a
      station crosswalk (`stations`, `operatingPoints`). `schemaVersion: 2` lets
      the loader reject old blobs. 4936 tracks, 557 stations → **2.6 MB (+9 %)**.
- [x] **Crosswalk join verified** — `uicKoodi` over the union of
      `rautatieliikennepaikat` + `liikennepaikanosat` (parts), matched to
      `/metadata/stations.stationUICCode`: **214/215 passenger stations resolve**
      (only the parts layer makes hubs like Pasila resolvable; parent-op fallback
      for tracks). `lyhenne`/coarse-op `uicKoodi` do **not** join.

### ✨ Derived-graph routing + route-constrained matching
- [x] **`RailGraph`** (new pure, unit-testable core): parses the v2 blob, builds a
      routing graph from **geometry endpoints + `viereisetRaiteet`** (because
      `seuraavatRaiteet` is empty in the live data — 38 edges nationally), and
      provides Dijkstra route resolution, chainage-windowed projection, and
      platform snapping. `TrackService` owns it and derives render segments from it.
- [x] **Off-thread route precompute** (`TrackService::precomputeRoutes`): resolves
      each train's station sequence to a chainage-parameterised polyline in a
      `QtConcurrent` task, deduped + memoised; a 60 s refresh only adds new routes.
- [x] **Route-constrained match** (`TrainListModel::applyOne`): snaps to the
      nearest point on the train's route within a `speed·Δt` window (1-D chainage
      carried across fixes for continuity), platform-snaps a stopped train to its
      `commercialTrack`, and falls back to the Tier-1 nearest+heading matcher when
      no route is resolved or the fix is off the booked route.

### ✅ Validation
- [x] **Unit tests** (`tests/tst_railgraph.cpp`, QtTest + CTest): fixture parse,
      endpoint-graph route stitching, chainage projection, platform snapping, plus
      a real-blob smoke test (HKI→PSL→TPE resolves; on-route point projects <1 m).
      **9/9 pass.**
- [x] **Debug overlay** (`Main.qml`): the selected train's resolved route polyline,
      a raw→snapped connector, a ring at the raw fix; the detail panel shows
      `on route / nearest track · N m off · <tunniste>`.
- [x] Builds clean (`windows-llvm`); app runs with live data (REST+MQTT+routing) —
      no crashes/warnings.
- [ ] 📋 Live on-map eyeballing of parallel-track/junction/platform behaviour
      (inherently visual; not fully judgeable from unit tests).

---

## Dark mode, map panning & UI-audit polish

A map-interaction fix, full light/dark/auto theming, three dark-mode/launch bug
fixes, and the remaining `qt-ui-design` audit items.

### 🐛 Bug fixes
- [x] **Horizontal panning was throttled** — `Map.center` was two-way bound to the
      loader's `savedCenter*` (the binding read center *from* them while
      `onCenterChanged` wrote them *back*), so every `map.pan()` was re-asserted by
      the binding and horizontal drags barely moved. Center/zoom are now restored
      imperatively once in `Component.onCompleted`; the handlers only write back for
      theme-reload persistence (`Main.qml`).
- [x] **No console window on launch** — the target is a GUI-subsystem app in
      Release (`WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>`); Debug keeps the console
      attached for `qDebug`/logs (`CMakeLists.txt`). Verified PE subsystem = GUI.
- [x] **Timetable unreadable in dark mode** — the native-styled `ItemDelegate`
      painted a white system-palette background, hiding the theme-coloured
      (near-white) text. Its background is now driven by `Theme`
      (`TrainDetailPanel.qml`).
- [x] **Delay badges hidden under the scrollbar** — the timetable row reserves the
      vertical `ScrollBar` width on the right, and a conflicting `verticalCenter`
      anchor was removed (`TrainDetailPanel.qml`).

### ✨ / ♻️ UI audit — Criticals (C1–C3) + Warnings/Opportunities (W1–W4, O1–O3)
- [x] **C1** Theme-aware markers: dark hues lifted for legibility on the dark
      basemap, light dot stroke in dark mode, theme-aware label/km-h colours.
- [x] **C2** `Theme.accentText` is dark ink on the light dark-mode accent (white
      on it was ~2.8:1 → now ~6.4:1).
- [x] **C3** marker text labels gate on `zoomLevel >= 8.0` (dots only at country
      scale) — fixes the overlap clutter.
- [x] **W1** km/h marker sub-label 8 px → 11 px.
- [x] **W2** new `TypeScale` singleton (caption/body/subhead/title) replaces ~6
      ad-hoc font sizes across the panels (sizes are px — OS font-scale TODO below).
- [x] **W3** reduced-motion opt-out (`Theme.reducedMotion`, persisted via
      `QtCore.Settings`); the LIVE pulse gates on it.
- [x] **W4** Appearance segments, the detail-panel close button, and the show-all
      checkbox are keyboard-focusable (Tab + Space/Enter) with focus rings and
      `Accessible` roles.
- [x] **O1** marker labels sit on a semi-opaque themed pill (was a 1 px outline).
- [x] **O2** selection is a haloed accent double-ring that reads on blue/navy dots.
- [x] **O3** new `AppIcon` (Canvas line-art, theme-recolourable) replaces the
      emoji glyphs (train / close / check). New singletons registered in CMake:
      `TypeScale.qml`, `AppIcon.qml`.

### ✅ Verification
- [x] Clean `windows-llvm` Release build; no QML errors on startup. Screenshot-
      verified: horizontal + vertical pan, dark-mode markers and timetable, delay
      badges clear of the scrollbar, and a console-free GUI launch.

---

## Accessibility — UI audit critical fixes

From the `qt-ui-design` audit. The three **Critical** (WCAG / core-law) findings:

### 🐛 / ♻️ Fixes
- [x] **Keyboard focus invisible** — the custom-styled sidebar buttons dropped
      the style's focus ring. Added `focusPolicy: Qt.StrongFocus` and a
      `visualFocus`-driven focus ring (accent outline) on *Refresh* and
      *Load tracks* (`InfoPanel.qml`).
- [x] **Lateness was colour-only** — the marker late ring (amber/red) is now
      paired with a textual `+N min` badge so the state is legible without colour
      perception (colour-blind safety). Added a `delayMinutes` model role
      (`TrainListModel`) and the badge (`TrainMarker.qml`).
- [x] **Sub-4.5:1 text contrast** — raised failing greys to ≥ 4.5:1: sidebar
      attribution `#9aa0a6`→`#6b7280`; detail-panel status `#888888`, track
      sub-label and neutral delay `#999999` → `#5f6671`
      (`InfoPanel.qml`, `TrainDetailPanel.qml`).

### ✅ Verification
- [x] Builds clean; app loads with no QML errors. Screenshot-verified an amber
      late train rendering both the ring **and** a matching "+5 min" badge.

---

## Map framing & sidebar polish

### ✨ Features
- [x] Sidebar card (`InfoPanel`) redesigned: rounded 12 px card with a soft drop
      shadow, icon badge + title/subtitle header, hairline dividers, a pulsing
      green **LIVE** indicator paired with the live-train count, and flat
      primary/outlined action buttons (custom-styled, `QtQuick.Controls.Basic`).

### 🐛 Bug fixes
- [x] **Map was not interactive** — Qt 6 removed `MapGestureArea`, so the `Map`
      had no pan/zoom at all (the old "enabled by default" comment was wrong).
      Added explicit `DragHandler` (pan), `WheelHandler` (wheel/trackpad zoom),
      `PinchHandler` (pinch zoom, north-up — no rotation), and `StandardKey`
      zoom-in/out shortcuts (`Main.qml`).

### ♻️ Changes
- [x] Map now opens framed on **southern Finland** (the Helsinki–Turku–Tampere
      rail triangle, centre 61.0 °N, 24.5 °E, zoom 7.0) instead of the capital
      area; clamped to `minimumZoomLevel` 4.0 (zoom out for the whole country) /
      `maximumZoomLevel` 18.0 (`Main.qml`).
- [x] The whole pre-baked rail network (4936 segments) is now rendered: loaded
      once at startup via `trackService.load()` and held as a static model, so
      panning/zooming no longer rebuilds polyline delegates. Dropped the
      per-viewport `loadForBounds` fetch, the `trackZoomThreshold` gate, and the
      debounce timer (`Main.qml`). Cost: ~+110 MB RSS over the filtered view.
- [x] Rail stroke bumped to width 2.2, colour `#8c95a0` (was 1.4 / `#b4b8bf`) so
      the network reads clearly at the overview zoom (`Main.qml`).

### ✅ Verification
- [x] Visual: southern Finland in view, full rail network drawn as legible grey
      lines with trains on top; redesigned sidebar shows live count, LIVE pulse,
      restyled buttons, and "4936 track segments". Wheel-zoom confirmed working.
- [x] Measured: ~400 MB RSS, ~44 % of a core idle (the idle CPU is dominated by
      the live train markers, not the static rail polylines).

---

## Status-ring rules (refinement)

### ♻️ Changes
- [x] Late rings now have a clear two-tier threshold: **amber at 5–14 min late,
      red at 15+ min** (nothing under 5 min). Constants `kLateMinutes`/
      `kVeryLateMinutes` (`TrainListModel`).
- [x] Delay rings apply to **scheduled passenger trains only** — Cargo,
      Locomotive, Shunting and On-track-machines carry no ring. Green "ready" ring
      additionally requires a genuinely on-time (`delay <= 0`), stopped train.

### ✅ Verification
- [x] Visual: green rings only on stopped trains, red rings on very-late ICs.
- [x] Data cross-check vs live `/live-trains`: amber tier populated, all
      non-passenger categories excluded.

---

## Live-train pipeline (REST + MQTT → map)

### ✨ Features
- [x] Marker colours: full juliadata.fi palette keyed on `trainType`, with a
      category/speed fallback (`TrainMarker.qml`).
- [x] Badge labels: commuter line letter → `"TYPE NUMBER"` → bare number, plus a
      `km/h` sub-line while moving (`TrainMarker.qml`).
- [x] `commuterLine` model role, sourced from `/live-trains`
      (`TrainListModel`, `DigitrafficClient`).
- [x] Status rings: green (ready/stopped on time) · amber (1–5 min late) · red
      (>5 min) · grey-dimmed (stale / cancelled / not running). Computed in
      `TrainListModel::ringStateFor()` from live status + position age/speed.
- [x] `TrainStatus` (delay / cancelled / running) parsed from `/live-trains`
      (`DigitrafficClient::handleCategories`).

### 🐛 Bug fixes
- [x] **REST metadata never applied** — manual `Accept-Encoding: gzip` disabled
      Qt's transparent decompression, so every REST reply parsed as raw gzip and
      failed silently (markers stayed orange/bare-number, no rings). Removed the
      manual header in `DigitrafficClient`, `TrainDetailsService`,
      `TrackService`; Qt now negotiates + inflates automatically.
- [x] **Rail tracks failed to load** — infra-api rejected fractional bbox
      coordinates (`400 "Coordinate must be an integer number"`). Now floor/ceil
      to whole metres (`TrackService::loadForBounds`). 529 segments load.

### ♻️ Changes / refactors
- [x] `TrainListModel` now has a single timestamp-guarded `applyOne()` funnel for
      both REST and MQTT updates (was two separate paths).
- [x] REST snapshot **merges + prunes** (120 s grace) instead of
      `beginResetModel()` — no marker flicker, MQTT positions not clobbered.
- [x] Bearing history (`previousPositions`) garbage-collected to live trains.
- [x] REST poll cadence 5 s → 60 s resync (`DigitrafficClient`); MQTT carries
      live deltas in between.
- [x] Resync actually enabled — `DigitrafficClient.active: true` in `Main.qml`
      (was `false`, so nothing pruned after the bootstrap).
- [x] Rail lines restyled to thin light grey (`#b4b8bf`, width 1.4) so trains
      read as the focal layer on the light base (`Main.qml`).

### ✅ Verification
- [x] Builds and links (via `-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=build/bin`, see
      follow-up below).
- [x] Ran the app and screenshot-verified: type colours, labels, km/h, status
      rings, live MQTT, and 529 rail segments on the CARTO light base.

---

## Build & tooling

### ✨ Features
- [x] `CMakePresets.json` pins the toolchain per OS — **Clang** on Linux/macOS,
      **MSVC 2022** (VS 17 generator, x64) on Windows — each building into its own
      `build/<preset>/` folder, with the executable under `bin/` for clarity.
- [x] Windows: `windeployqt` post-build step bundles the Qt DLLs and required
      plugins (windows platform, TLS backend for `wss://`, QML / QtLocation
      geoservices / QtPositioning) next to the `.exe`, plus `--compiler-runtime`,
      so a fresh build runs without Qt on `PATH` (`CMakeLists.txt`).

### ♻️ Changes
- [x] **CMake exe/module name collision** (fixed) — default `cmake --build build`
      used to fail at link (`cannot open output file TrainsOnMap: Is a directory`)
      because the extension-less executable collided with the `TrainsOnMap/` QML
      module directory on Linux/macOS. Fixed by emitting the executable to a
      `bin/` subfolder via `RUNTIME_OUTPUT_DIRECTORY` (`CMakeLists.txt`).
- [x] README **Build & run** rewritten around the presets, with per-OS paths
      (`build/<preset>/bin/...`).

### ✅ Verification
- [x] `cmake --preset linux-clang` + `cmake --build --preset linux-clang`
      configures with Clang 22 and builds; the Clang binary launches and renders
      trains, rings, and rail tracks.
- [x] Windows build verified on Windows 11 + Qt 6.11.1 (2026-06-15): clean
      from-scratch configure + Release build with the **MSVC** preset (VS 2022
      Build Tools v17.14, `Visual Studio 17 2022` generator) and with a **MinGW**
      kit (Qt's bundled GCC 13 + Ninja), both exit 0 and emit `TrainsOnMap.exe`.
      The `windeployqt` post-build step runs and bundles the Qt DLLs/plugins.
      Launching the deployed `.exe` standalone not yet confirmed.

---

## Rail geometry (offline)

### ✨ Features
- [x] Rail network is **pre-baked and shipped in the repo** instead of fetched on
      every launch. `scripts/bake_rails.py` tiles the national network from the
      infra-api, de-dupes by `tunniste`, strips to geometry-only, and writes a
      compressed snapshot (`resources/rails.geojson.qz`).
- [x] The snapshot is embedded as a Qt resource and loaded once at startup;
      `TrackService` now projects it to WGS84 in memory and `loadForBounds()`
      filters to the viewport — no network calls for tracks (`TrackService`,
      `CMakeLists.txt`).

### ♻️ Changes
- [x] `TrackService` no longer uses `QNetworkAccessManager` / the infra-api
      endpoint; the live-fetch + bbox-request path is removed.

### 📝 Notes
- Container is Qt's `qCompress` (zlib) format, not a literal `.gz`, so it loads
  with pure Qt Core (`qUncompress`) — no `find_package(ZLIB)` or build-time
  gunzip, keeping the MSVC 2022 build dependency-free. Re-bake with
  `python3 scripts/bake_rails.py` when the rail topology changes.

---

## Simplification pass (repo-wide over-engineering audit)

### ♻️ Changes
- [x] **`TrackMatcher` interface folded away** — it had exactly one implementation
      (`TrackService`), and `DigitrafficClient` already coupled to `TrackService*`
      directly. The `TrackMatch` / `RouteMatchRequest` value types moved into
      `TrackService.h`; `TrainListModel` now holds a forward-declared
      `const TrackService *` (`TrackMatcher.h` deleted).
- [x] **`/metadata/stations` fetched once, not twice** — `DigitrafficClient` now
      also parses station names from its one-shot stations fetch and exposes them
      via `stationNames()`; `TrainDetailsService` consumes them through its new
      `fleet` property (wired in `Main.qml`) instead of issuing its own request.
- [x] **Dead code deleted** — unused `tm35fin::fromWgs84()` (forward projection,
      no callers) and `TrainListModel::nearestRouteStation()` (line-for-line
      duplicate of `nearestRouteStationCode()`; the one call site now looks the
      code up in `m_stationCoords`).
- [x] **Baked blob slimmed** — `ratakmvalit` (~0.5 MB of linear referencing) and
      the crosswalk diagnostics (`uic`/`opOid`/`match`/`distM`) are no longer
      baked; `RailGraph::loadFromJson` never read them. Raw JSON 8.3 → 7.7 MB
      (crosswalk resolution stats are still printed at bake time).

---

## 📋 Known issues / follow-ups
- [ ] `/trains/{date}` summary cache not added — `/live-trains` already supplies
      type/category/line for currently-running trains (covers cross-midnight), so
      it's unnecessary for now. Revisit only if a type source independent of
      "currently running" is needed.

### Feature ideas
- [x] **Station departure board** — done: clickable station layer +
      `StationBoardService`/`StationBoardModel` + `StationBoardPanel` over
      `/live-trains/station/{code}` (see the feature batch section above).
- [x] ~~**Favourite/pinned trains**~~ — declined, not appealing.
- [x] ~~**"Nearest trains to me"**~~ — declined, not appealing.
- [x] **Rail-weather overlay** — done: first as a Fintraffic **road**-weather
      proxy (the rail API publishes no weather), since replaced by real FMI
      open-data observations (`FmiWeatherClient`, see the FMI section above).
- [x] **On-time / punctuality stats** — done: there is no statistics endpoint, so
      it's aggregated client-side from the `/live-trains` delay data
      (`DigitrafficClient::recomputePunctuality`), no new fetch.

### UI design audit (qt-ui-design)
All audit findings — Criticals **and** the Warnings/Opportunities below — are now
implemented (see "Dark mode, map panning & UI-audit polish" above).

**✅ Done**
- [x] `TypeScale` singleton (modular scale) replaced the hardcoded font sizes.
- [x] `Theme` singleton of role-based colour tokens — drives light/dark/auto and
      reconciles the previously-divergent semantic colours.
- [x] Marker label declutter — text hidden below zoom 8 (dots only).
- [x] Reduced-motion opt-out for the LIVE pulse (`Theme.reducedMotion`).
- [x] Dark theme for overlays — basemap + all overlay colours follow `Theme`.

**📋 Still open**
- [x] ~~Type sizes are px, not `pointSize`.~~ Done — every `TypeScale`-driven
      label now sets `font.pointSize` instead of `pixelSize`, so text follows
      the OS "Large text" / accessibility DPI setting.
- [x] ~~Sidebar redundant affordances.~~ Done — dropped the "Load tracks"
      button (auto-refresh on pan/zoom already covered it, so it was a no-op)
      and stopped `TrackService::loadForBounds` from restating the viewport
      count into `status`, which duplicated the dedicated track-count label.
- [x] ~~Map markers are click-only; no keyboard pan.~~ Partially done — the map
      itself now pans with the arrow keys (existing Ctrl+/- already zoomed).
      Individual train markers still aren't Tab-reachable one-by-one; doing
      that properly needs a train list view, which is out of scope now that
      the list-dependent feature ideas below were declined.
- [x] ~~Action buttons are 32 px tall.~~ Done — Refresh is now 44 px
      (the only action button left after "Load tracks" was removed).
- [x] ~~`TrainDetailPanel` only toggles `visible`.~~ Done — both right-side
      panels (train detail + station board) now fade over 220 ms; the loaded
      item is kept around (hidden) after first use instead of being torn down,
      so the closing fade has something to animate.
- [x] ~~Timetable `ScrollBar` styling needs refinement to match the dark panel.~~
      Done — themed handle (PR #38).
- [x] ~~Dark basemap tile cache: stale `light_all` tiles linger after switching
      theme.~~ Done — `Main.qml` gives each basemap style its own cache directory
      (`cacheDirFor`).
