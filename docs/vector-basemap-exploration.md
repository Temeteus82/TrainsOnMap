# Vector basemap exploration (2026-09-08)

> **Outcome: shipped.** The app now uses the MapLibre vector basemap on Linux,
> Windows and macOS, and the Esri raster tiles are gone. The rest of this document
> records the exploration; its recommendations and `Main.qml` line references
> describe the app before the switch. For the current setup see the
> [README](../README.md).
>
> **Status in September: blocked upstream, no code changed.** The decision was taken to move
> the basemap from Esri raster tiles to CARTO vector tiles. The tile source and
> its licensing check out; the *renderer* does not. `maplibre-native-qt` v4.0.0
> (unreleased) builds against our Qt 6.11.2 and its QtLocation plugin loads and
> attaches, but renders nothing on either graphics backend on Apple Silicon —
> Metal draws a blank silently (a known open upstream bug,
> [#300](https://github.com/maplibre/maplibre-native-qt/issues/300), that its
> maintainer cannot reproduce), and the OpenGL path throws on the first
> vertex-buffer upload (unreported upstream). See
> [The MapLibre spike](#the-maplibre-spike).
>
> **Update 2026-09-13 — Linux and Windows render.** The same upstream commit,
> built for OpenGL, renders the CARTO styles inside the real app with every
> overlay intact on Linux and on Windows (MSVC). It is only usable once the rail
> network moves from per-segment `MapPolyline`s to a single GeoJSON style layer:
> the plugin turns each `MapPolyline` into its own MapLibre source and layer on
> the GUI thread, which froze the UI for up to 7.4 s. On Windows the whole UI has
> to run on OpenGL instead of Direct3D 11. The two open Windows-only upstream bugs
> (exit hang, teardown crash) did not reproduce. See
> [Linux and Windows](#linux-and-windows-2026-09-13).
>
> **Update 2026-10-30 — macOS renders too.** A newer upstream `main`
> (`c3485f3`), built for Metal against the official Qt 6.12.0 kit, draws the
> basemap in the real app, and zoom works. See
> [macOS — verified](#macos--verified-2026-10-30). The blockers below describe
> the September spike and are kept for the record.
>
> Nothing in `qml/`, `src/` or `CMakeLists.txt` was touched. The whole spike ran
> in a scratch directory and is reproducible from
> [Appendix: reproduction](#appendix-reproduction).

Question asked: can the map be converted to a vector map, and if so how?

Verified on: macOS 26.6.2 (Darwin 25.6.0), Apple M5, Homebrew Qt 6.11.2 (arm64),
CMake 4.4.3 + Ninja, on a clean `main` at `120d34c`.

## What is already vector

Nearly all of it. Every feature the app draws is a QtLocation map item on the Qt
Quick scene graph, not an image:

| Layer | Type | Source |
|---|---|---|
| Rail network | `MapPolyline` via `MapItemView` | [`qml/Main.qml:285`](../qml/Main.qml) |
| Selected route overlay | `MapPolyline` | [`qml/Main.qml:308`](../qml/Main.qml) |
| Raw-fix connector / ring | `MapPolyline`, `MapQuickItem` | [`qml/Main.qml:322`](../qml/Main.qml) |
| Weather chips | `MapQuickItem` via `MapItemView` | [`qml/Main.qml:363`](../qml/Main.qml) |
| Stations | `MapQuickItem` via `MapItemView` | [`qml/Main.qml:392`](../qml/Main.qml) |
| Trains | `TrainMarker` via `MapItemView` | [`qml/Main.qml:421`](../qml/Main.qml) |

The single raster surface is the **basemap**: Esri `World_Light_Gray_Base` /
`World_Dark_Gray_Base` PNG tiles, fetched through Qt's `osm` geoservices plugin
pointed at the embedded provider manifests in `resources/basemap/{light,dark}/street`.

So "convert to a vector map" reduces to one question: replace the basemap.

## What the raster basemap costs today

1. **A theme flip rebuilds the whole `Map`.** [`qml/Main.qml:128-157`](../qml/Main.qml)
   destroys and recreates the `Plugin` + `Map` through a `Loader` on
   `isDarkChanged`, because the `osm` plugin resolves its providers only at
   construction. That drags along the `savedCenter*`/`savedZoom`/`everBuilt`
   dance to preserve the view across the rebuild, and a separate disk cache per
   style (`cacheDirFor()`) so the two grounds cannot poison each other.
2. **No HiDPI.** [`qml/Main.qml:187`](../qml/Main.qml) records why: with
   `osm.mapping.highdpi_tiles` Qt looks for a `street-hires` manifest, and Esri's
   MapServer has no `@2x` endpoint. The ground is soft on Retina while every
   polyline over it is crisp.
3. **`Theme` does not own the basemap colours.** [`qml/Theme.qml:88-146`](../qml/Theme.qml)
   is a run of hand-tuned contrast ratios measured *against a ground we cannot
   change* — including `ringVeryLate` being lifted `#F25555` → `#F36868` when the
   basemap moved to Esri Dark Gray. Every future basemap change re-opens that.
4. **Network dependency and third-party attribution** on every cold start.

A vector basemap fixes 1–3 outright: styles are data, so light/dark becomes a
`activeMapType` switch with no rebuild, geometry is resolution-independent, and
the style JSON is ours to recolour.

## Options considered

### A. MapLibre Native Qt + hosted vector tiles — *chosen, then blocked*

Swap `Plugin { name: "osm" }` for `Plugin { name: "maplibre" }` and hand it style
URLs. Every existing overlay keeps working untouched, because they are QtLocation
map items and the plugin is a QtLocation geoservices plugin. This is the only
mature route to real MVT rendering inside a `Map`; Qt Location itself has no
vector tile support and dropped the Mapbox plugins in Qt 6.

### B. Bake our own basemap over `itemsoverlay` — *the fallback*

We already do exactly this for rails: `scripts/bake_rails.py` →
`resources/rails.geojson.qz` (2.4 MB) → `RailGraph` → viewport-culled
`MapPolyline`s through a spatial grid, ~10k segments and 211k coordinates
nationally, with the culling machinery in `src/TrackService.cpp`.

Add a second baked blob — coastline, lakes, major roads, urban areas for Finland
from Natural Earth or an OSM extract — render it as `MapPolygon`/`MapPolyline`
through the same path, and switch the plugin to **`itemsoverlay`**, Qt's official
empty-map plugin (already deployed in our bundle). No tile fetch at all.

- **Wins:** fully offline, keyless, no new dependency, resolution-independent,
  and `Theme` finally owns every colour on screen — which deletes costs 1–4 above
  in one move.
- **Loses:** no place labels. Note this is *not* a regression:
  `World_Light_Gray_Base` is Esri's label-free base layer, labels live in a
  separate Reference layer we never load. If labels are wanted later, the
  declutter heuristic already in `TrainMarker` is the seed.

### C. Custom MVT decoder

Fetch `.mvt`, decode the protobuf, draw with Qt Quick Shapes. Rejected: large,
and it reimplements what B gets for free at our scale.

## CARTO as the tile source

We left CARTO in `6360da4` because it began watermarking keyless raster tiles.
That is still true, and it is *raster-only*.

**Verified 2026-09-08:**

- `basemaps.cartocdn.com/light_all/7/74/37.png` returns HTTP 200 stamped
  diagonally with "API KEY REQUIRED / carto.com/basemaps/apikey".
- `tiles-a.basemaps.cartocdn.com/vectortiles/carto.streets/v1/7/74/37.mvt`
  returns HTTP 200, `application/x-protobuf`, 129 KB — **no key, no watermark**.
- `positron-gl-style/style.json` is style spec v8, 93 layers, one vector source
  (`carto.streets/v1`, z0–14), glyphs and sprites on `tiles.basemaps.cartocdn.com`.

Style URLs, replacing the raster style ids we used to use:

| Style | URL | Old raster id |
|---|---|---|
| Positron | `…/gl/positron-gl-style/style.json` | `light_all` |
| Dark Matter | `…/gl/dark-matter-gl-style/style.json` | `dark_all` |
| Voyager | `…/gl/voyager-gl-style/style.json` | `rastertiles/voyager` |

Positron and Dark Matter are the grounds this palette was *originally* tuned
against — `qml/Theme.qml:146` still measures cargo navy against Dark Matter — so
going back to them realigns most of that work rather than forcing another round.

### Terms, and one contradiction worth recording

[carto.com/legal/basemap-terms](https://carto.com/legal/basemap-terms) describes
a free tier for anyone holding an API key: 5,000,000 tile requests per calendar
month aggregated across a customer's keys, commercial or not, suspendable "at any
time, in its sole discretion and for any or no reason". Attribution to both CARTO
and OpenStreetMap must stay prominent. Redistributing tiles, bulk downloading and
**server-side caching** are prohibited; a client-side disk cache is ordinary
client behaviour and is fine.

**The contradiction:** the `LICENSE.md` of CARTO's own style repository
(`CartoDB/basemap-styles`) still states that access to the basemap tile services
is "restricted to CARTO enterprise customers and Non-Profit GRANTS only and is
not available for free public use". The legal terms page is the newer and
authoritative source, and the free key-request flow works, so we proceed on that
basis — but it is written down here because the two disagree in CARTO's own
materials. The style *code* is BSD-3-Clause, so vendoring a copy of the style
JSON is permitted; the *tiles* are not ours to redistribute.

**Consequence for the key.** CARTO's public `style.json` does not currently
propagate a key into its source URLs — `?api_key=` and `?key=` both return the
identical unkeyed source. When the key requirement reaches vector, the mechanism
is therefore unknown. That argues for **vendoring our own copy of the style JSON**
in `qrc:` with the source `tiles` array written out explicitly, so a `?key=` can
be appended the day it is needed. Vendoring also lets `Theme` recolour the ground
and lets us drop layers we do not want (POIs), which is a rendering cost win.

## The MapLibre spike

Against `maplibre/maplibre-native-qt` at `ed7cc1d` (2026-08-24, `main`,
`VERSION.txt` = **4.0.0, marked unreleased in `CHANGELOG.md`**).

### What works

1. **It builds against Qt 6.11.2.** Their CI matrix already targets 6.11.2, and
   Homebrew's Qt ships the `Qt6LocationPrivate` module the plugin needs (94
   private headers under `QtLocation.framework/Headers/6.11.2`). Two deviations
   from their `macOS` preset are required:
   - `-DCMAKE_OSX_ARCHITECTURES=arm64` — the preset builds universal
     (`x86_64;arm64`), Homebrew's Qt is arm64-only, so the x86_64 slice fails to
     link (it surfaces as `QTest` link errors in the test targets).
   - `-DBUILD_TESTING=OFF`.
2. **The QtLocation plugin loads and attaches.**
   `Plugin.availableServiceProviders` → `maplibre,itemsoverlay,osm`;
   `isAttached: true`; no error string.
3. **The CARTO style registers as a map type** and `mapReady` goes true. Passing
   several URLs to `maplibre.map.styles` registers one `QGeoMapType` each
   (`src/location/qt_mapping_engine.cpp:129-177`), which is what would let a
   light/dark flip become an `activeMapType` switch with **no `Loader` rebuild**.
4. **The CARTO chain is reachable keyless.** A clean run caches `style.json`,
   `tiles.json` and both sprite resources in the plugin's ambient cache.

Useful plugin parameters found in `qt_mapping_engine.cpp`: `maplibre.map.styles`,
`maplibre.cache.directory`, `maplibre.cache.size`, `maplibre.client.name/version`
and `maplibre.items.insert_before` — the last would let our rails and trains be
inserted *beneath* the basemap's label layers. `maplibre.api.key` is **not**
useful for CARTO: it only feeds the built-in MapLibre/MapTiler/Mapbox provider
templates, so a CARTO key has to be carried in the style URL ourselves.

### What blocks it

**Metal backend — renders nothing, silently.** The map paints only the style's
background colour and requests **zero** vector tiles (`select count(*) from
tiles` = 0 in the ambient cache, while the style and sprites are cached). No
crash, no warning, and `mapReady` goes true.

Tested through a C++ harness that calls
`QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal)` *before* constructing
the `QGuiApplication`, the way `examples/quick/main.cpp` does — an earlier run
via the bare `qml` runtime skipped that call, and the result is the same either
way. Reproduced against **two unrelated tile sources**, CARTO Positron and
MapLibre's own `demotiles.maplibre.org` style, so the failure is not
source-specific.

The limitation is stated in the project's own documentation,
`docs/Usage.md:79` — *"Only OpenGL backend is supported for now!"* — but it sits
under the QML setup instructions, and upstream
[#243](https://github.com/maplibre/maplibre-native-qt/issues/243) (open since
2025-10-21, no maintainer reply, milestone *4.0 - Drawables renderer*) is an
unanswered request to clarify whether that warning covers Widgets too. For our
path — QML via the QtLocation plugin — it plainly applies.

This matters because Qt Quick on macOS defaults to Metal, and their own macOS
CMake preset defaults to `MLN_WITH_METAL=ON`. For a Metal build,
`QMapLibre::supportedRendererType()` does return Metal, so an app following the
example's pattern will select the backend that does not work.

**We do not reproduce upstream
[#300](https://github.com/maplibre/maplibre-native-qt/issues/300)** ("[macOS]
[Metal] Segmentation Fault in `QtMetalRenderableResource::bind()` during QML Map
Instantiation", open since 2026-08-12), which is otherwise a near-identical
configuration — macOS 26.5.2 / M1 Pro / Qt 6.11.1 Homebrew / MapLibre 4.0.0
`origin/main` / `-DMLN_WITH_METAL=ON -DMLN_WITH_OPENGL=OFF`. That reporter gets a
segfault; we get a silent blank. In that thread the maintainer states macOS is
their primary development platform with no such issue, and the reporter confirms
the failure persists with the official Qt binaries rather than Homebrew's.

Their `examples/quick` app could not be used as a control: it builds and links,
but its deployed bundle fails to load QML before reaching any rendering
(`Type MapView unavailable` → `PinchHandler is not a type`, and with the system
QML modules forced onto the import path instead, `Item is not a type`). That is a
deployment defect in the example, unrelated to the renderer.

**OpenGL backend — crashes on the first frame.** Rebuilt with
`-DMLN_WITH_METAL=OFF -DMLN_WITH_OPENGL=ON` and run with
`QSG_RHI_BACKEND=opengl`:

```
libc++abi: terminating due to uncaught exception of type std::bad_alloc

mbgl::gl::UploadPass::createVertexBufferResource(size=16) at upload_pass.cpp:40
mbgl::RenderStaticData::upload                     at render_static_data.cpp:15
mbgl::Renderer::Impl::render                       at renderer_impl.cpp:248
QMapLibre::MapRenderer::render                     at map_renderer.cpp:163
QMapLibre::TextureNodeOpenGL::render               at texture_node_opengl.cpp:75
QMapLibre::QGeoMapMapLibrePrivate::updateSceneGraph at qgeomap.cpp:144
QDeclarativeGeoMap::updatePaintNode
```

The `std::bad_alloc` is **not** memory exhaustion. `upload_pass.cpp:40` reads:

```cpp
MBGL_CHECK_ERROR(glBufferData(GL_ARRAY_BUFFER, size, data, ...));
if (glGetError()) {
    throw std::bad_alloc();
}
```

— a GL error rethrown as `bad_alloc`, on a **16-byte** static vertex buffer, the
very first upload of the frame. Reproduced identically under macOS's default
OpenGL 2.1 compatibility profile (what the `qml` runtime gets) and under a forced
3.3 core profile from a purpose-built C++ harness, so it is not a profile
mismatch. The likely root is that their macOS configure prints "Configuring
OpenGL **ES** backend" and macOS has no GLES.

### Conclusion of the spike

On Apple Silicon, v4.0.0-dev's QtLocation path renders on neither backend:
Metal is unimplemented in the bindings, OpenGL throws immediately. Since
"Full renderer backend support for Vulkan, Metal and OpenGL" is listed as a
v4.0.0 feature in their `CHANGELOG.md`, this is on the upstream path — it is not
finished.

**The blocker is the renderer, not CARTO.** Any MVT source — OpenFreeMap,
MapTiler, self-hosted — hits the identical wall, as the demotiles run above
shows directly. The CARTO decision, the key and the terms analysis all remain
valid and can be picked straight back up.

**Upstream state.** The Metal failure is a known, open, actively-triaged problem
(#300) that the maintainer cannot reproduce; our machine is a third data point
with a *different* symptom (silent blank rather than segfault). The OpenGL
`bad_alloc` appears to be **unreported** — searching the tracker for `bad_alloc`,
`UploadPass` and `OpenGL macOS` returns only #300, which is Metal-only.

## Linux and Windows (2026-09-13)

Question asked: the macOS spike was blocked by the renderer, so can the Linux and
Windows builds use the vector basemap instead?

Upstream had not moved since the spike: `main` is still `ed7cc1d`, v4.0.0 is
still unreleased, and #300 / #243 are unchanged.

### Linux — verified

Verified on: CachyOS (Linux 7.2.4), AMD Radeon RX 6900 XT (Mesa 26.2.2, radeonsi,
GL 4.6 core / GLES 3.2), KDE Plasma on Wayland, system Qt 6.11.2 (which ships the
`QtLocation` private headers), clang, against a clean `main` at `15b0e96`.

`maplibre-native-qt` `ed7cc1d` builds unmodified with its `Linux-OpenGL` preset
(`QT_ROOT_DIR=/usr`), and all three upstream suites pass (`test_mln_quick`,
`test_mln_location`, `test_mln_widgets`). Configure again prints "Configuring
OpenGL **ES** backend" — which is harmless here, because Mesa provides GLES 3.2,
and consistent with it being the likely root of the macOS `bad_alloc`.

The test was **the app itself**, not a probe QML: `Plugin { name: "maplibre" }`
swapped in for `osm` in a throwaway worktree, style URL chosen by `Theme.isDark`,
and the theme-flip `Loader` left in place so the teardown path is exercised. A
scripted timer grabbed `mapLoader` to PNG, flipped the theme, grabbed again and
called `Qt.quit()`; a 50 ms timer measured GUI-thread stalls.

**What works:**

- Positron and Dark Matter both render, labels included. Tiles are fetched and
  cached (the ambient cache holds `carto.streets/v1` MVTs), which is exactly what
  macOS never got to.
- Every overlay still draws: `MapQuickItem` trains and stations, the selected
  route `MapPolyline`, weather chips.
- The `Loader` destroying and re-creating the `Map` on a theme flip did not crash
  on any run, and the process exited cleanly (exit 0) every time.
- The only log noise is one CARTO style warning, `line dasharray requires at
  least two elements`.

**What does not, as-is — the rail layer.** Under this plugin the four shape
items are not drawn by Qt Quick. `QGeoMapMapLibrePrivate::supportedMapItemTypes()`
claims `MapRectangle | MapCircle | MapPolygon | MapPolyline`, and `addMapItem()`
turns each one into a MapLibre GeoJSON source plus a layer
(`src/location/qgeomap.cpp:257`, `StyleChange::addFeature`). `MapQuickItem` is
left to Qt. Our rails are thousands of `MapPolyline` delegates through
`MapItemView` ([`qml/Main.qml`](../qml/Main.qml)), so every one of them becomes a
style source and layer, built on the GUI thread.

Same machine, same scripted ~100 s run:

| | `osm` raster (today) | `maplibre`, rails as `MapPolyline`s | `maplibre`, rails disabled | `maplibre`, rails as one GeoJSON layer |
|---|---|---|---|---|
| CPU (user) | 32.7 s / 101 s | 101.4 s / 101 s | 6.7 s / 100 s | 17.7 s / 60 s |
| Peak RSS | 483 MB | 1.64 GB | 433 MB | 633 MB |
| Worst GUI-thread stall | 191 ms | **7,374 ms** | 84 ms | 147 ms |

With the per-item rails the GUI thread is saturated for the whole run, and train
markers visibly take ~40 s to reappear after a theme flip because live position
updates cannot get through. With rails disabled, MapLibre is *lighter* than the
raster basemap. The renderer is not the cost; the conversion is.

**The fix that was verified:** hand the network to MapLibre as one source and one
layer, through the plugin's attached style (it attaches to a plain `Map`, not
only `MapView`):

```qml
import MapLibre.Location 4.0

Map {
    MapLibre.style: Style {
        SourceParameter {
            styleId: "rails"
            type: "geojson"
            property string data: ":/data/rails.geojson"
        }
        LayerParameter {
            styleId: "rails-line"
            type: "line"
            property string source: "rails"
            layout: { "line-join": "round", "line-cap": "round" }
            paint: {
                "line-color": ["case", ["get", "paaraide"], "#a8b0b9", "#8994a3"],
                "line-width": ["case", ["get", "paaraide"], 2.2, 1.3]
            }
        }
    }
}
```

That drew all 4,962 features, beneath the markers, with the main/siding split
driven by the baked `paaraide` property, and brought the numbers back to parity
(last column above). Two traps on the way, both silent or misleading:

1. **CRS.** `rails.geojson.qz` is EPSG:3067 metres — `TrackService` reprojects on
   load via [`src/Projection.h`](../src/Projection.h). A GeoJSON source must be
   WGS84 lon/lat; fed the baked coordinates, MapLibre accepts the source without
   error and draws the rails far off-screen. The probe used a WGS84 copy
   (`tm35fin::toWgs84` ported to Python, `paaraide` kept, 5.2 MB).
2. **`data` must be a `:`-prefixed resource path.**
   `src/core/style/source_style_change.cpp:52` reads the file only when the string
   starts with `:`; anything else — a `file://` URL included — is parsed as inline
   GeoJSON, failing with `Unable to add source with id "rails" : Invalid value. at
   offset 1`.

Not verified in the probe: whether `paint` re-evaluates when `Theme` colours
change (the probe used literal colours), and the selected-route and connector
`MapPolyline`s stayed per-item — one each, which is harmless.

**Attribution.** The plugin shows none; CARTO's terms require CARTO and
OpenStreetMap credits, so the app would have to draw them.

### Windows — verified on MSVC

Verified on: Windows 11 Pro (10.0.26200), AMD Radeon RX 6900 XT, official Qt
6.11.2 `msvc2022_64` kit (which ships the `QtLocation` private headers), MSVC
19.44 (VS 2022 Build Tools), CMake 4.4.3 + Ninja, against a clean `main` at
`970bf42`. Same upstream commit, `ed7cc1d`.

`maplibre-native-qt` builds unmodified with its `Windows-OpenGL` preset from a
`vcvars64` shell, and all three upstream suites pass. Configure again prints
"Configuring OpenGL **ES** backend", which is harmless here too. The app builds
with our own `windows-msvc` preset. The plugin DLLs must match the app's ABI,
so the MapLibre build and the app build must use the same toolchain.

**llvm-mingw, our release toolchain, also works (2026-11-16).** It is not in
upstream's CI matrix. Tested with Qt 6.12.0 `llvm-mingw_64`, Clang 22.1.7
(`D:\Qt\Tools\llvm-mingw2217_64`) and upstream `c3485f3`. The `Windows-OpenGL`
preset builds unmodified (539/539 steps, no warnings) with `QT_ROOT_DIR` set to
that kit and `CC=clang`/`CXX=clang++`, and all three upstream suites pass. The
app then builds with `windows-llvm-qt612` against that install. Run by hand, the
basemap, rails and trains draw correctly, with no errors in the log.

The `Windows-Vulkan` preset works on llvm-mingw too (Vulkan SDK 1.4.363). It
needs the bundled Vulkan headers pinned, exactly as on MSVC (see the Vulkan
notes above). The build finishes 597/597 with no warnings: lld links the SDK's
MSVC-format `vulkan-1.lib` without complaint. All three upstream suites pass.
The app, built against that install, runs Qt Quick on Vulkan
(`QSG_INFO=1` logs `Creating QRhi with backend Vulkan`) and draws correctly by
eye, with no errors in the log.

As on Linux, the test was the app itself in a throwaway worktree: the `maplibre`
plugin with both CARTO styles registered, rails as the single GeoJSON layer from
`resources/rails.wgs84.geojson` (the per-segment `MapItemView` removed), and a
scripted ~90 s run. The script grabbed the map in light, flipped to dark,
grabbed, flipped back, zoomed to Helsinki at z10, grabbed, then called
`Qt.quit()`, with a 50 ms timer measuring GUI-thread stalls. A wrapper recorded
CPU, peak RSS and whether the process exited within 130 s.

| | OpenGL, flip by `activeMapType` | OpenGL, flip by `Loader` rebuild (today's code) | Direct3D 11 (Qt default) |
|---|---|---|---|
| Basemap | ✅ Positron + Dark Matter, labels | ✅ same | ❌ blank, `QOpenGLContext is NULL!` |
| Rails layer, overlays | ✅ all drawn; rails layer survives each style switch | ✅ same | only `MapQuickItem`s |
| Exit | clean, code 0 | clean, code 0 (4 `Map` teardowns) | clean, code 0 |
| CPU (user+sys) / wall | 21 s / 89 s | 24 s / 89 s | 30 s / 89 s |
| Peak working set | 531 MB | 505 MB | 220 MB |
| Worst GUI-thread stall | 392 ms (startup) | 877 ms (during a rebuild) | 252 ms |

No raster baseline was taken on Windows, so the CPU and memory columns compare
against each other, not against today's `osm` build.

**What works:**

- Both styles render with labels, and every overlay draws on top: trains,
  stations and the rails layer, with the main/siding split still coming from
  `paaraide`.
- **An in-place style switch keeps the custom layer.** Flipping the theme by
  setting `activeMapType` (no `Loader`, no rebuild) re-applies the attached
  `Style`'s `SourceParameter`/`LayerParameter` on the new style, because
  `QGeoMapMapLibre::onMapChanged` re-queues them when a style finishes loading
  (`src/location/qgeomap.cpp:467`). This confirms on real hardware that
  light/dark can become a map-type switch.
- The only log noise is the same CARTO warning as on Linux,
  `line dasharray requires at least two elements`.

**The two open Windows-only upstream bugs did not reproduce:**

- [#285](https://github.com/maplibre/maplibre-native-qt/issues/285), where Release
  builds **never exit** after the window closes (reported with Qt 6.11.1 / MSVC /
  OpenGL, the GUI thread blocked in `mbgl::util::Thread<MainResourceLoaderThread>`'s
  destructor). Every run here exited with code 0 in about 89 s, right after
  `Qt.quit()`.
- [#302](https://github.com/maplibre/maplibre-native-qt/issues/302), a **crash on
  `Map` teardown** (`mbgl::gl::Context::~Context` calling GL with no current
  context). The rebuild run destroyed and re-created the `Map` three times (once
  at start, once per flip), plus once at exit, logged from
  `Component.onDestruction`, and did not crash. The community patch in that
  thread is still unmerged. Not seeing either bug on one machine with a real GPU
  driver is not proof they are gone; it means they are not a blocker we can
  demonstrate.

**What remains:**

- **The whole UI has to move to OpenGL.** Qt Quick defaults to Direct3D 11 on
  Windows, and the OpenGL plugin needs a current `QOpenGLContext`. Without one,
  `updateSceneGraph` logs `QOpenGLContext is NULL!` and draws nothing
  (`src/location/qgeomap.cpp:78`), as the D3D11 column shows. The probe used
  `QSG_RHI_BACKEND=opengl`; shipping would mean
  `QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)` in `main.cpp`
  before the `QGuiApplication` exists. Machines without a real GL driver (VMs,
  RDP) were not tried and would fall back to software GL.
- ~~**Leaving llvm-mingw** for the Windows release, or proving MapLibre on it.~~
  MapLibre builds and passes its tests on llvm-mingw (2026-11-16, above), so the
  release can stay on it.
- **Deployment.** The probe ran with `QT_PLUGIN_PATH`/`QML_IMPORT_PATH` pointed
  at the MapLibre build tree; `windeployqt` does not know about the three
  `QMapLibre*.dll`s or the two plugin directories, so the release zip would need
  them copied in explicitly.

### macOS — verified (2026-10-30)

Verified on: Apple Silicon, official Qt 6.12.0 kit (`~/Qt/6.12.0/macos`),
`maplibre-native-qt` `main` at `c3485f3` (2026-09-20, still `VERSION.txt` 4.0.0,
unreleased), with the app on `main` after #97.

MapLibre was built with their `macOS` preset plus `-DCMAKE_BUILD_TYPE=Release
-DCMAKE_OSX_ARCHITECTURES=arm64 -DBUILD_TESTING=OFF`, leaving the preset's
`MLN_WITH_METAL=ON`, and installed to `~/Qt/QMapLibre-6.12.0`. The app's Release
build (`macos-clang-qt612` with `-DQMapLibre_DIR=…/lib/cmake/QMapLibre`) passes
all 11 ctest suites and signs cleanly. Run by hand, the basemap draws and zoom
works, with no issues seen. This is the silent blank from the spike, now gone.
We did not dig into which upstream change fixed it.

### Verdict by platform

| | Renders? | What stands between it and shipping |
|---|---|---|
| **Linux** | ✅ verified in-app | Rails as one GeoJSON layer (WGS84 bake); MapLibre built from unreleased source |
| **Windows** | ✅ verified in-app (MSVC, OpenGL) | Same as Linux, plus deploying the MapLibre DLLs (MSVC or llvm-mingw, OpenGL by default since MapLibre's Vulkan backend lags with Smart Access Memory, see the README; `main.cpp` matches Qt Quick's API to MapLibre's); #285/#302 not reproduced |
| **macOS** | ✅ verified in-app (Metal), 2026-10-30 | See [macOS — verified](#macos--verified-2026-10-30) |

## Where this leaves us

1. **Report upstream**, in two parts. Add our Metal data point to
   [#300](https://github.com/maplibre/maplibre-native-qt/issues/300) — a third
   machine, a differing symptom, and confirmation that it is not source-specific,
   against a maintainer who cannot reproduce. Then open a **new** issue for the
   OpenGL `bad_alloc`, which is not on the tracker: it has a clean backtrace, an
   obvious proximate cause (`upload_pass.cpp:40` rethrowing a GL error), and is
   independent of the Metal bug. Revisit when v4.0.0 ships.
2. **Stay on Esri raster** in the meantime — it works, it is keyless, and it is
   already deployed.
3. **Or start option B**, the baked basemap, which needs no new dependency, no
   key and no upstream fix. Cheapest probe: extend the bake to emit a Natural
   Earth 10m coastline + lakes blob, render as `MapPolygon` over `itemsoverlay`,
   and judge it at zoom 4–9 before committing to roads and urban areas.
4. **Whichever way this goes, plan the rails as one layer.** The per-item
   conversion is what makes MapLibre unusable with our network on Linux, and it is
   platform-independent. A WGS84 GeoJSON emitted by `scripts/bake_rails.py` next to
   the existing `.qz` is the prerequisite for any MapLibre build. *Done:*
   `resources/rails.wgs84.geojson` (`bake_rails.py --wgs84-only` re-derives it
   from the blob).
5. **A Linux + Windows vector basemap is possible today**, leaving macOS on the
   Esri raster. That splits the basemap code by platform. On Windows it uses
   OpenGL (MapLibre's Vulkan backend lags with Smart Access Memory; see the README), on Linux
   Vulkan (`main.cpp` sets Qt Quick to match), and the release build can stay
   on llvm-mingw.
   #285 and #302 did not reproduce, so they no longer block; keep an eye on
   both upstream.

Trying the released v3.0.0 tag is **not** recommended: it targets Qt 6.5–6.7
against our 6.11 private headers, and it is the same macOS GL path that is
already crashing.

## Appendix: reproduction

```bash
git clone --depth 1 --recurse-submodules --shallow-submodules \
    https://github.com/maplibre/maplibre-native-qt.git mlq   # ~1.6 GB checked out
cd mlq
QT_ROOT_DIR=/opt/homebrew cmake --preset macOS \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DBUILD_TESTING=OFF \
    -DMLN_WITH_METAL=OFF -DMLN_WITH_OPENGL=ON
QT_ROOT_DIR=/opt/homebrew cmake --build ../build/qt6-macOS --parallel
```

Then, against a QML file holding a `Map` with
`Plugin { name: "maplibre"; PluginParameter { name: "maplibre.map.styles"; value: "https://basemaps.cartocdn.com/gl/positron-gl-style/style.json" } }`:

```bash
QT_PLUGIN_PATH=<build>/src/location/plugins \
DYLD_FRAMEWORK_PATH=<build>/src/core:<build>/src/location:<build>/src/quick \
QSG_RHI_BACKEND=opengl \
qml probe.qml
```

Tile traffic is verifiable from the ambient cache set by
`maplibre.cache.directory`:

```bash
sqlite3 <cachedir>/maplibre.db "select count(*) from tiles;"
sqlite3 <cachedir>/maplibre.db "select substr(url,1,80), length(data) from resources;"
```

Linux (2026-09-13), system Qt:

```bash
QT_ROOT_DIR=/usr cmake --preset Linux-OpenGL -DBUILD_TESTING=ON
cmake --build ../build/qt6-Linux-OpenGL --parallel
ctest --test-dir ../build/qt6-Linux-OpenGL
```

Run TrainsOnMap against it (after swapping the `Plugin` in `qml/Main.qml`) with:

```bash
B=<mlq>/../build/qt6-Linux-OpenGL
QT_PLUGIN_PATH=$B/src/location/plugins \
QML_IMPORT_PATH=$B/src/location/plugins \
LD_LIBRARY_PATH=$B/src/core:$B/src/location:$B/src/quick \
QT_FORCE_STDERR_LOGGING=1 \
./build/linux-release/bin/TrainsOnMap
```

`QML_IMPORT_PATH` is needed only for `import MapLibre.Location`.
`QT_FORCE_STDERR_LOGGING=1` matters when stderr is not a terminal: Qt on Linux
otherwise sends `console.log` and the MapLibre log to journald, and the run looks
silent.

Windows (2026-09-13), MSVC, from a `cmd` shell. Clone to a short path such as
`F:\mlq`: the submodule tree is deep, and with `LongPathsEnabled` off a clone
under a long directory is fragile. The preset's `binaryDir` is
`${sourceParentDir}/build`, so the build lands next to the clone.

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set QT_ROOT_DIR=D:\Qt\6.11.2\msvc2022_64
set PATH=%QT_ROOT_DIR%\bin;%PATH%
cmake --preset Windows-OpenGL -DBUILD_TESTING=ON
cmake --build --preset Windows-OpenGL --parallel
ctest --test-dir ..\build\qt6-Windows-OpenGL -C Release
```

The app has to be an MSVC build too (`cmake --preset windows-msvc` with
`CMAKE_PREFIX_PATH=D:/Qt/6.11.2/msvc2022_64`). Run it against the plugin with:

```bat
set B=F:\build\qt6-Windows-OpenGL
set PATH=D:\Qt\6.11.2\msvc2022_64\bin;%B%\src\core\Release;%B%\src\location\Release;%B%\src\quick\Release;%PATH%
set QT_PLUGIN_PATH=%B%\src\location\plugins
set QML_IMPORT_PATH=%B%\src\location\plugins
set QSG_RHI_BACKEND=opengl
set QT_FORCE_STDERR_LOGGING=1
build\windows-msvc\bin\Release\TrainsOnMap.exe
```

Drop `QSG_RHI_BACKEND` to see the Direct3D 11 blank.
