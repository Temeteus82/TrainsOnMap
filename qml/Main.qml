pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtLocation
import MapLibre.Location 4.0
import QtPositioning

import TrainsOnMap

ApplicationWindow {
    id: win
    visible: true
    width: 1100
    height: 820
    // Wide enough for the sidebar beside a right-hand panel, tall enough for the
    // sidebar's two cards (Q1-I1).
    minimumWidth: 660
    minimumHeight: 480
    title: qsTr("Trains on Map — Finland (Digitraffic)")
    color: Theme.windowBg

    // Stock controls (tooltips, spinners, text selection) paint from the palette,
    // which follows the system scheme rather than the app's Light/Dark choice.
    palette.toolTipBase: Theme.cardBg
    palette.toolTipText: Theme.textStrong
    palette.dark: Theme.textMuted
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText

    // Tier-2 diagnostics for the selected train: { rawLat, rawLon, snapLat,
    // snapLon, offset, tunniste, onRoute }. Polled (the model exposes it via an
    // invokable, not a notifying role) while a train is selected, and drives the
    // route/raw-vs-snapped debug overlay and the detail-panel diagnostics line.
    property var selMatch: ({})
    // Fading breadcrumb trail: the selected train's snapped positions, appended
    // as selMatch is refreshed (below), capped so the trail stays short.
    property var trailPoints: []
    readonly property int maxTrailPoints: 8
    onSelMatchChanged: {
        if (selMatch.snapLat === undefined)
            return
        // The poll assigns a fresh object every tick whether or not the train
        // moved; only a new position extends the trail (R3-4).
        const last = trailPoints[trailPoints.length - 1]
        if (last && last.latitude === selMatch.snapLat && last.longitude === selMatch.snapLon)
            return
        trailPoints = trailPoints.concat([QtPositioning.coordinate(selMatch.snapLat, selMatch.snapLon)])
                                  .slice(-maxTrailPoints)
    }
    Timer {
        running: trainDetails.hasSelection
        interval: 750
        repeat: true
        triggeredOnStart: true
        onTriggered: win.selMatch = trainClient.model.matchInfoFor(
                         trainDetails.trainNumber, trainDetails.departureDate)
    }
    // Reset/refresh selMatch the instant the selection changes. The Timer above
    // keeps running across a selection change (running stays true), so without
    // this the ring/connector/diagnostics would show the *previous* train's data
    // for up to 750 ms until the next tick (#9).
    Connections {
        target: trainDetails
        function onSelectionChanged() {
            win.trailPoints = []   // new/no selection: don't carry the old train's trail
            win.selMatch = trainDetails.hasSelection
                ? trainClient.model.matchInfoFor(trainDetails.trainNumber,
                                                 trainDetails.departureDate)
                : ({})
            // Pin the selected train's route so it isn't evicted from the route
            // cache (and its overlay/Tier-2 match lost) if the train drops out of
            // the live fleet while still selected (R7). Empty list unpins.
            trackService.pinRoute(trainDetails.hasSelection ? trainDetails.routeStations : [])
        }
        // routeStations resolves asynchronously after the timetable loads, so
        // (re)pin when it arrives or changes for the current selection.
        function onRouteStationsChanged() {
            if (trainDetails.hasSelection)
                trackService.pinRoute(trainDetails.routeStations)
        }
    }

    // ---- Backend services (C++) -------------------------------------------
    // REST bootstraps the full set of trains and resyncs/prunes every 60 s;
    // MQTT streams live position deltas in between. active:true fetches the
    // bootstrap snapshot immediately and starts the resync timer.
    DigitrafficClient {
        id: trainClient
        active: true
        matcher: trackService   // snap/flag GPS fixes against the rail network
    }

    DigitrafficMqttClient {
        id: trainStream
        model: trainClient.model
        active: true
    }

    TrackService {
        id: trackService
    }

    TrainDetailsService {
        id: trainDetails
        stream: trainStream      // live timetable updates for the selected train
        fleet: trainClient       // shares its station code -> name map (one fetch)
    }

    StationBoardService {
        id: stationBoard
        fleet: trainClient       // reuses the station code -> name map for destinations
    }

    // Optional weather overlay (FMI open data, opendata.fmi.fi). Idle until the
    // sidebar toggle turns it on.
    FmiWeatherClient {
        id: fmiWeather
        active: panel.showWeather
    }

    // ---- Map ---------------------------------------------------------------
    // MapLibre vector basemap: CARTO Positron / Dark Matter, chosen by Theme.
    //
    // Both styles are registered up front, one map type each, and a theme flip
    // switches `activeMapType` (U3-W2). The map used to be torn down and rebuilt
    // through a Loader instead — a habit from the old osm plugin, which read its
    // provider only at construction — and that stalled the GUI thread for up to
    // ~0.9 s and needed saved-view plumbing to survive. The rails layer below is
    // re-applied on the new style by the plugin when it finishes loading.
    Map {
        id: map
        anchors.fill: parent
        plugin: Plugin {
            name: "maplibre"
            PluginParameter {
                // Local copies (resources/styles, next to the executable), so the
                // style loads offline and the rails layer below is always added.
                name: "maplibre.map.styles"
                value: [{ url: "asset://styles/positron.json", name: "light" },
                        { url: "asset://styles/dark-matter.json", name: "dark" }]
            }
        }

        readonly property var themeMapType: {
            const want = Theme.isDark ? "dark" : "light"
            for (const t of supportedMapTypes)
                if (t.name === want)
                    return t
            return undefined
        }
        // The Binding evaluates `value` even while `when` is false, and
        // undefined can't convert to a map type (it logs a warning at startup
        // before the plugin has registered the styles), so fall back to the
        // current type until then.
        Binding {
            target: map
            property: "activeMapType"
            value: map.themeMapType ?? map.activeMapType
            when: map.themeMapType !== undefined
        }

        // The whole rail network as one GeoJSON source; per-item
        // MapPolylines each become a MapLibre layer and freeze the GUI thread.
        MapLibre.style: Style {
            // POI category icons for the styles' poi_major layer (U3-O3); CARTO's
            // sprite holds a single icon. Re-applied on every style load, like
            // the rails below. Listed out: Style takes its parameters as plain
            // children, so a Repeater (Items only) can't generate them.
            ImageParameter { styleId: "poi-civic";     source: ":/poi/civic.svg" }
            ImageParameter { styleId: "poi-culture";   source: ":/poi/culture.svg" }
            ImageParameter { styleId: "poi-education"; source: ":/poi/education.svg" }
            ImageParameter { styleId: "poi-health";    source: ":/poi/health.svg" }
            ImageParameter { styleId: "poi-lodging";   source: ":/poi/lodging.svg" }
            ImageParameter { styleId: "poi-shop";      source: ":/poi/shop.svg" }
            ImageParameter { styleId: "poi-sport";     source: ":/poi/sport.svg" }
            ImageParameter { styleId: "poi-transport"; source: ":/poi/transport.svg" }
            ImageParameter { styleId: "poi-worship";   source: ":/poi/worship.svg" }

            SourceParameter {
                styleId: "rails"
                type: "geojson"
                property string data: ":/data/rails.wgs84.geojson"
            }
            LayerParameter {
                styleId: "rails-line"
                type: "line"
                property string source: "rails"
                layout: { "line-join": "round", "line-cap": "round" }
                paint: {
                    "line-color": ["case", ["get", "paaraide"],
                                   Theme.railColor.toString(), Theme.railSidingColor.toString()],
                    // U3-O2: grow with zoom so the rails stay heavier than the
                    // basemap's streets, whose widths grow too (MapLibre zoom,
                    // about one below the app's zoomLevel).
                    "line-width": ["interpolate", ["linear"], ["zoom"],
                                   8,  ["case", ["get", "paaraide"], 2.2, 1.3],
                                   16, ["case", ["get", "paaraide"], 5, 2.5]],
                    "line-opacity": ["case", ["get", "paaraide"], 1, panel.showSidings ? 1 : 0]
                }
                // A re-evaluated paint only emits paintUpdated; the map applies
                // changes on StyleParameter::updated, so forward it (the layer
                // already exists, so this just re-sets the paint properties).
                onPaintUpdated: updateNotify()
            }
        }

        minimumZoomLevel: 4.0
        maximumZoomLevel: 18.0

        // Anchor point captured when a pinch starts, so the gesture zooms
        // around the fingers rather than the map centre.
        property geoCoordinate startCentroid
        copyrightsVisible: true
        color: Theme.windowBg     // neutral backdrop shown while tiles load

        // Zoom-only terms, computed once per zoom change here rather than once
        // per delegate per frame. Bools only notify delegates on a crossing.
        readonly property bool labelZoomOk: zoomLevel >= 8.0
        readonly property bool weatherZoomOk: zoomLevel >= 8.0
        readonly property bool stationZoomOk: zoomLevel >= 9.0
        // ~30 px declutter radius in metres at the equator — standard spherical-
        // Mercator ground resolution for 256 px tiles; a marker scales it by
        // its own cos(latitude) (TrainMarker.cosLat).
        readonly property real labelRadiusEqMeters: 30 * 156543.03392 / Math.pow(2, zoomLevel)

        // Opening view: southern Finland, the whole network with labelled trains
        // (U2-W9). Set imperatively, not bound: a center/zoomLevel binding would
        // re-assert itself against map.pan() on every drag event.
        Component.onCompleted: {
            center = QtPositioning.coordinate(61.00, 24.50)
            zoomLevel = 7.0
        }

        // ---- Tier-2 debug overlay (selected train) -----------------------
        // Re-evaluate the route binding when a precompute finishes resolving.
        property int routeTick: 0
        Connections {
            target: trackService
            function onRoutesReady() { map.routeTick++ }
        }

        // The train's resolved route polyline (derived-graph path), accent-tinted.
        MapPolyline {
            id: routeOverlay
            visible: trainDetails.hasSelection && path.length > 1
            line.width: 4
            line.color: Theme.accent
            // U3-W3: 0.45 blended to 2.0:1 / 2.3:1 on the ground; 0.7 is 3.1 / 3.9.
            opacity: 0.7
            path: {
                void map.routeTick   // dependency: refresh when routes finish resolving
                return trainDetails.hasSelection
                    ? trackService.routePolyline(trainDetails.routeStations) : []
            }
        }

        // Connector from the raw GPS fix to the snapped position.
        MapPolyline {
            visible: trainDetails.hasSelection && win.selMatch.rawLat !== undefined
                     && win.selMatch.snapLat !== undefined
            line.width: 1.5
            line.color: Theme.accent
            opacity: 0.8
            path: visible
                  ? [QtPositioning.coordinate(win.selMatch.rawLat, win.selMatch.rawLon),
                     QtPositioning.coordinate(win.selMatch.snapLat, win.selMatch.snapLon)]
                  : []
        }

        // The raw (unsnapped) fix as a small hollow ring.
        MapQuickItem {
            visible: trainDetails.hasSelection && win.selMatch.rawLat !== undefined
            coordinate: visible
                        ? QtPositioning.coordinate(win.selMatch.rawLat, win.selMatch.rawLon)
                        : QtPositioning.coordinate(0, 0)
            anchorPoint.x: 6
            anchorPoint.y: 6
            sourceItem: Rectangle {
                width: 12; height: 12; radius: 6
                color: "transparent"
                border.color: Theme.accent
                border.width: 2
            }
        }

        // Fading breadcrumb trail of the selected train's recent matched
        // positions (win.trailPoints, appended from the same 750 ms poll that
        // drives the route/connector overlay above).
        MapPolyline {
            visible: win.trailPoints.length > 1
            line.width: 3
            line.color: Theme.accent
            opacity: 0.35
            path: win.trailPoints
        }

        // Optional weather overlay (FMI): air-temperature chips, shown only
        // when the layer is enabled (model is empty otherwise) and zoomed in.
        MapItemView {
            model: fmiWeather.model
            delegate: MapQuickItem {
                id: weatherItem
                required property var model
                visible: map.weatherZoomOk
                coordinate: model.coordinate
                anchorPoint.x: chip.width / 2
                anchorPoint.y: chip.height / 2
                sourceItem: Rectangle {
                    id: chip
                    radius: 3
                    color: Theme.cardBg
                    border.width: 1
                    border.color: weatherItem.model.tempC < 0 ? Theme.weatherCold : Theme.weatherWarm
                    implicitWidth: chipText.implicitWidth + 8
                    implicitHeight: chipText.implicitHeight + 3
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: weatherItem.model.tempText
                        textFormat: Text.PlainText
                        font.pointSize: TypeScale.caption
                        color: Theme.textStrong
                    }
                }
            }
        }

        // Clickable passenger-station layer (under the trains). Dots appear
        // once zoomed in enough to pick one out; clicking opens its board.
        MapItemView {
            model: trainClient.stations
            delegate: MapQuickItem {
                id: stationItem
                required property var model
                visible: map.stationZoomOk
                coordinate: model.coordinate
                anchorPoint.x: 5
                anchorPoint.y: 5
                sourceItem: Rectangle {
                    width: 10; height: 10; radius: 5
                    color: Theme.cardBg
                    border.color: Theme.accent
                    border.width: 2
                    // U2-W7: 10 px dot + 7 px per side = 24×24, the
                    // minimum WCAG 2.2 2.5.8 (AA) asks of a target.
                    TapHandler {
                        margin: 7
                        onTapped: {
                            stationBoard.show(stationItem.model.code, stationItem.model.name)
                            trainDetails.clear()   // right panel shows one thing
                        }
                    }
                    HoverHandler {
                        margin: 7
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }
        }

        // Live train layer.
        MapItemView {
            model: trainClient.model
            delegate: TrainMarker {
                visible: panel.categoryVisible(model.category)
                selected: trainDetails.hasSelection && trainDetails.trainNumber === model.trainNumber
                          && trainDetails.departureDate === model.departureDate
                // Dots only at country scale; reveal the text badges once
                // zoomed in enough that they no longer collide into a blur.
                // Density check on top: a terminus (e.g. Helsinki) can have
                // several trains within a couple hundred metres of each other
                // even at a zoom where labels are otherwise legible, so also
                // drop to a dot if the nearest other train is closer than
                // ~30 px on screen (nearestNeighborMeters is precomputed once
                // per poll in TrainListModel; ponytail: 30 px is a tuned
                // heuristic, not derived from the badge's actual size).
                labelsVisible: map.labelZoomOk
                               && (model.nearestNeighborMeters < 0
                                   || model.nearestNeighborMeters
                                      > map.labelRadiusEqMeters * cosLat)
                onClicked: (trainNumber, departureDate) => {
                    trainDetails.show(trainNumber, departureDate)
                    stationBoard.clear()   // right panel shows one thing
                }
            }
        }

        // ---- Pan / zoom input (Qt 6 needs explicit handlers) --------------
        // Drag to pan, wheel/trackpad to zoom, pinch to zoom; the map stays
        // north-up (no rotation handler). Keyboard +/- zoom in steps too, and
        // arrow keys pan (W4 — markers themselves stay mouse-only, but the map
        // view is now fully keyboard-reachable).
        focus: true
        Keys.onPressed: (event) => {
            const step = 80   // px per key-repeat, matches a comfortable drag
            switch (event.key) {
            case Qt.Key_Left:  map.pan(-step, 0); event.accepted = true; break
            case Qt.Key_Right: map.pan(step, 0);  event.accepted = true; break
            case Qt.Key_Up:    map.pan(0, -step); event.accepted = true; break
            case Qt.Key_Down:  map.pan(0, step);  event.accepted = true; break
            }
        }
        PinchHandler {
            id: pinch
            target: null
            onActiveChanged: if (active)
                map.startCentroid = map.toCoordinate(pinch.centroid.position, false)
            onScaleChanged: (delta) => {
                map.zoomLevel += Math.log2(delta)
                map.alignCoordinateToPoint(map.startCentroid, pinch.centroid.position)
            }
            grabPermissions: PointerHandler.TakeOverForbidden
        }
        WheelHandler {
            id: wheel
            // Magic Mouse / Wayland trackpads report as touchpads (QTBUG-87646).
            acceptedDevices: Qt.platform.pluginName === "cocoa"
                             || Qt.platform.pluginName === "wayland"
                             ? PointerDevice.Mouse | PointerDevice.TouchPad
                             : PointerDevice.Mouse
            rotationScale: 1 / 120
            property: "zoomLevel"
        }
        DragHandler {
            id: drag
            target: null
            onTranslationChanged: (delta) => map.pan(-delta.x, -delta.y)
        }
        Shortcut {
            enabled: map.zoomLevel < map.maximumZoomLevel
            sequences: [StandardKey.ZoomIn]
            onActivated: map.zoomLevel = Math.round(map.zoomLevel + 1)
        }
        Shortcut {
            enabled: map.zoomLevel > map.minimumZoomLevel
            sequences: [StandardKey.ZoomOut]
            onActivated: map.zoomLevel = Math.round(map.zoomLevel - 1)
        }
    }

    // ---- Overlay UI --------------------------------------------------------

    // U2-O2: with an empty fleet, a dead network or an MQTT that never connected,
    // the map is blank tiles and the only signal was a muted line inside the
    // sidebar card. "Graceful Failure" wants the fallback stated where the user is
    // actually looking. The body reuses the client's own status string rather than
    // inventing a second error vocabulary that could disagree with the sidebar.
    Card {
        id: emptyState
        // Only once a fetch has settled: `loading` covers the first poll, so this
        // never flashes over a map that is simply still filling.
        visible: trainClient.model.count === 0 && !trainClient.loading
        anchors.centerIn: parent
        width: Math.min(320, parent.width - 24)
        implicitHeight: emptyStateText.implicitHeight + 2 * padding
        height: implicitHeight

        Accessible.role: Accessible.AlertMessage
        Accessible.name: emptyStateTitle.text
        Accessible.description: emptyStateBody.text

        // Column, not ColumnLayout: this file has no QtQuick.Layouts import and two
        // stacked labels do not need one.
        Column {
            id: emptyStateText
            anchors.centerIn: parent
            width: parent.width - 2 * emptyState.padding
            spacing: 6

            Label {
                id: emptyStateTitle
                width: parent.width
                text: qsTr("No trains to show")
                font.pointSize: TypeScale.subhead
                font.bold: true
                color: Theme.textStrong
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
            Label {
                id: emptyStateBody
                width: parent.width
                text: trainClient.status.length > 0
                      ? trainClient.status
                      : qsTr("Nothing is running right now. Use Refresh in the sidebar to try again.")
                font.pointSize: TypeScale.caption
                color: Theme.textMuted
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
        }
    }

    // U3-C4: CARTO's terms and OSM's ODbL want a visible credit, and the MapLibre
    // plugin draws none (copyrightsVisible above has no effect with it). The full
    // line lives in the sidebar's settings group, which is closed by default, so
    // keep a short one on the map itself. It steps left of whichever right-hand
    // panel is open rather than hiding under it.
    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        anchors.rightMargin: 12 + (detailPanelLoader.visible ? detailPanelLoader.width + 12
                                   : stationBoardLoader.visible ? stationBoardLoader.width + 12 : 0)
        implicitWidth: attribution.implicitWidth + 12
        implicitHeight: attribution.implicitHeight + 4
        radius: 4
        color: Theme.cardBg

        Label {
            id: attribution
            anchors.centerIn: parent
            text: qsTr("© CARTO © OpenStreetMap contributors")
            font.pointSize: TypeScale.caption
            color: Theme.textMuted
        }
    }

    InfoPanel {
        id: panel
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 12

        trainCount: trainClient.model.count
        trackCount: trackService.segmentCount   // whole network, as the vector layer draws it
        refreshing: trainClient.loading
        streamConnected: trainStream.connected
        streamStatus: trainStream.status
        punctuality: trainClient.punctuality
        statusText: trackService.status.length > 0 ? trackService.status : trainClient.status
        mapZoom: map.zoomLevel
        // The list card below, its 12 px gap and the 12 px window margin.
        bottomReserve: trainListPanel.minimumHeight + 12 + 12

        onRefreshRequested: trainClient.refresh()
    }

    // Keyboard/assistive path to the app's primary action, and the only way to
    // *find* a named train (U2-C1 / U2-O1). Shares the sidebar's category
    // toggles so the list and the map always show the same fleet.
    TrainFilterModel {
        id: fleetFilter
        sourceModel: trainClient.model
        showCommuter: panel.showCommuter
        showLongDistance: panel.showLongDistance
        showCargo: panel.showCargo
    }

    TrainListPanel {
        id: trainListPanel
        anchors.left: parent.left
        anchors.top: panel.bottom
        anchors.leftMargin: 12
        anchors.topMargin: 12
        // No bottom anchor. Binding one to `undefined` does *not* clear it — the
        // card stayed full height — so the height is explicit instead: its own
        // header when collapsed, otherwise down to 12 px off the window bottom.
        // Same shape as InfoPanel's height cap.
        height: trainListPanel.collapsed
                ? trainListPanel.implicitHeight
                : Math.max(0, parent.height - trainListPanel.y - 12)

        model: fleetFilter
        totalCount: trainClient.model.count

        onTrainActivated: (trainNumber, departureDate, coordinate) => {
            trainDetails.show(trainNumber, departureDate)
            stationBoard.clear()          // the right slot shows one thing
            // Selecting a train you can't see is disorienting, so bring it into
            // view — the list is usable at any zoom, including the ones where
            // markers are unlabelled dots.
            if (coordinate && coordinate.isValid)
                map.center = coordinate
        }
    }

    // Timetable detail panel — only built once a train is picked (still true:
    // `everShown` latches true on first use so the item then persists, hidden,
    // instead of being torn down — that's what lets the close fade actually play
    // rather than popping the panel out instantly).
    Loader {
        id: detailPanelLoader
        property bool everShown: false
        active: trainDetails.hasSelection || everShown
        onActiveChanged: if (active) everShown = true
        opacity: trainDetails.hasSelection ? 1 : 0
        visible: opacity > 0
        // Slides in as it fades; follows `opacity`, so reduced motion covers both.
        transform: Translate { x: (1 - detailPanelLoader.opacity) * 24 }
        // U2-W4: focus enters the panel when it opens, so Tab reaches its close
        // button instead of restarting at the top of the window — and goes back
        // to the train list when it closes, rather than nowhere. Not on a swap
        // to the station board, though: that panel took focus when it opened and
        // this one's fade-out finishes later (R3-2).
        onVisibleChanged: {
            if (!visible && stationBoard.hasSelection)
                return
            const t = visible ? (item as Item) : trainListPanel
            if (t)
                t.forceActiveFocus()
        }
        Behavior on opacity {
            enabled: !Theme.reducedMotion
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
        width: 340
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 12
        sourceComponent: TrainDetailPanel {
            details: trainDetails
            matchInfo: win.selMatch
        }
    }

    // Station board — same right-side slot as the train detail panel; the two are
    // mutually exclusive (selecting a train clears the station board and vice
    // versa), so they never overlap. Same lazy-build-then-fade treatment as above.
    Loader {
        id: stationBoardLoader
        property bool everShown: false
        active: stationBoard.hasSelection || everShown
        onActiveChanged: if (active) everShown = true
        opacity: stationBoard.hasSelection ? 1 : 0
        visible: opacity > 0
        // Slides in as it fades; follows `opacity`, so reduced motion covers both.
        transform: Translate { x: (1 - stationBoardLoader.opacity) * 24 }
        // U2-W4: same focus entry/return as the detail panel above.
        onVisibleChanged: {
            if (!visible && trainDetails.hasSelection)
                return
            const t = visible ? (item as Item) : trainListPanel
            if (t)
                t.forceActiveFocus()
        }
        Behavior on opacity {
            enabled: !Theme.reducedMotion
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
        width: 340
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 12
        sourceComponent: StationBoardPanel {
            service: stationBoard
        }
    }
}
