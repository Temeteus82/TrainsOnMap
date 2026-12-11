import QtQuick
import QtQuick.Shapes
import QtLocation
import QtPositioning

import TrainsOnMap

/// Delegate for a single train inside a MapItemView. Model roles come from
/// TrainListModel: coordinate, trainNumber, speed, bearing, trainType, category,
/// commuterLine.
///
/// Visual style mirrors the TrainSpotter (Swift/MapKit) app: a filled, type-
/// coloured capsule with white "TYPE NUMBER" + km/h text, and a separate
/// direction arrow that orbits the capsule to the heading side (apex outward),
/// fading with speed and gliding along the shortest arc on a turn.
///
/// Colours are the juliadata.fi palette, keyed on trainType, with a
/// category/speed fallback for types the legend doesn't enumerate (so a moving
/// train is never a bland grey dot). See trainspotter-qt-docs/MarkerColors.Qt.md.
MapQuickItem {
    id: marker

    required property var model
    property bool selected: false
    // Show the text capsule only when zoomed in enough to read it; at country
    // scale the labels collide into an unreadable mass, so we render dots only.
    property bool labelsVisible: true

    signal clicked(int trainNumber, string departureDate)

    // trainType -> fill colour. The palette (and its dark-mode branch) lives in
    // Theme so a theme pass is one file; see Theme.trainColorFor.
    function colorFor(type, category, speed) {
        return Theme.trainColorFor(type, category, speed);
    }

    // Badge text: a commuter line letter if any, else "TYPE NUMBER", else number.
    function labelFor(line, type, number) {
        if (line && line.length > 0)
            return line;                       // "R", "Z", "U", …
        if (type && type.length > 0)
            return type + " " + number;        // "IC 967", "T 5280"
        return "" + number;                    // "967" until the type cache loads
    }

    // Pick black or white ink for text on a coloured capsule — whichever gives the
    // most contrast (WCAG relative luminance). Same idea as Theme.accentText, but
    // the train fill varies per type so it's computed: hardcoded white fell below
    // 4.5:1 on the light hues (cyan/orange/pink/stale-grey).
    function inkFor(fill) {
        // WCAG 2's relative-luminance formula weights red at only 0.2126, so a
        // fully saturated red/magenta (IC's #FF0000, HV/MV's #FF006E) scores as
        // "dark enough" for black text to numerically win (5.25:1 vs 4.0:1 for
        // white) — even though white reads far more legibly in practice. This is
        // a known blind spot of the WCAG 2 math for red hues (part of why WCAG 3
        // proposes APCA instead); bias to white for that specific case rather
        // than reimplementing a whole perceptual-contrast algorithm for it.
        if (fill.r > 0.9 && fill.g < 0.1)
            return "white"
        return Theme.inkFor(fill)
    }

    readonly property color trainColor: colorFor(model.trainType, model.category, model.speed)
    readonly property string badgeLabel: labelFor(model.commuterLine, model.trainType, model.trainNumber)

    // Live status ring (passenger trains only). Mirroring TrainSpotter, only the
    // late tiers ring the capsule: amber = 5–14 min late, red = 15+ min late.
    // A "stale" train is greyed/dimmed instead of ringed.
    readonly property bool stale: model.ringState === "stale"
    // Late tiers also carry a textual "+N min" badge so the state is legible
    // without relying on the ring colour alone (colour-blind safety).
    readonly property bool late: model.ringState === "amber" || model.ringState === "red"
    readonly property color ringColor: {
        switch (model.ringState) {
        case "amber": return Theme.ringLate;
        case "red":   return Theme.ringVeryLate;
        default:      return "transparent";
        }
    }
    // Greyed when stale, else the type colour. Drives the capsule fill (or, when
    // stale, its hollow border) + arrow.
    readonly property color dotColor: stale ? Theme.trainStale : trainColor
    // Contrast-correct ink for the capsule labels (computed once per fill change).
    // A stale capsule is hollow (card fill), so its labels use card text.
    readonly property color labelInk: stale ? Theme.textMuted : inkFor(dotColor)

    // ---- Direction-arrow geometry (TrainSpotter parity) ------------------
    readonly property real arrowW: 11
    readonly property real arrowH: 8
    // Gap between the capsule edge and the arrow's centre as it orbits.
    readonly property real arrowGap: 2.5 + arrowH / 2
    // Hidden at a standstill; tapers from 0.35 up to fully opaque at 50 km/h.
    readonly property real arrowOpacity: {
        if (model.speed <= 0)
            return 0
        const t = Math.min(Math.max(model.speed / 50, 0), 1)
        return 0.35 + 0.65 * t
    }

    // Position-quality flag (#1). A fix with poor GPS accuracy, or one that sits
    // far enough off any rail that it was kept raw (not snapped, offset beyond the
    // ~150 m snap-accept), is an approximate position. Flag it so the marker isn't
    // read as a precise location when it's really a guess; the exact figures show
    // in the detail panel. accuracy/trackOffsetMeters are -1 when unknown.
    readonly property int accuracyMeters: model.accuracy
    readonly property real offsetMeters: model.trackOffsetMeters
    readonly property bool suspect: accuracyMeters > 100 || offsetMeters > 150

    // Glide along the rail between the (roughly periodic) position fixes instead
    // of teleporting on each one. Successive fixes are already snapped onto the
    // rail, so a short tween between two of them tracks the line closely; a fresh
    // fix simply retargets the animation in flight. Honour the reduced-motion
    // opt-out — then the coordinate snaps straight to each fix with no animation.
    //
    // Beyond maxGlideMeters the tween is disabled so the marker snaps instantly:
    // a CoordinateAnimation interpolates a straight chord, so gliding a multi-km
    // re-acquire (a tunnel GPS blackout) would visibly drag the dot across open
    // terrain off the rails. The threshold sits above any legitimate single-step
    // move — a 60 s REST resync at line speed (~200 km/h) is ~3.3 km — so routine
    // motion and the brief startup Tier-1->Tier-2 convergence still glide smoothly;
    // only a genuine multi-km teleport snaps.
    readonly property real maxGlideMeters: 4000

    // Decide glide-vs-snap once per incoming fix, not on every animation step.
    // The guard must NOT depend on the live (animating) `coordinate`: binding it
    // into Behavior.enabled re-evaluates distanceTo() every frame for every
    // gliding marker (the dominant binding churn in the profiler trace). Instead
    // mirror the model fix through `fix`, and on each change measure the jump from
    // the marker's current position to the new fix, latch the flag, THEN apply the
    // move — so the Behavior reads an already-settled `enabled` for this
    // transition. distanceTo() now runs once per fix rather than once per frame.
    // The isValid guard makes a marker entering the fleet appear at its position
    // rather than glide in from the invalid (0,0) default.
    readonly property var fix: model.coordinate
    // cos(latitude) for the declutter test in Main.qml: per fix, not per zoom frame.
    readonly property real cosLat: Math.cos(fix.latitude * Math.PI / 180)
    property bool glideEnabled: false
    onFixChanged: {
        glideEnabled = !Theme.reducedMotion
                       && coordinate.isValid
                       && coordinate.distanceTo(fix) < maxGlideMeters
        coordinate = fix
    }

    Behavior on coordinate {
        enabled: marker.glideEnabled
        CoordinateAnimation {
            duration: 1000
            easing.type: Easing.Linear
        }
    }

    // Anchor the coordinate at the centre of the capsule (the train's location).
    anchorPoint.x: content.width / 2
    anchorPoint.y: content.height / 2

    sourceItem: Item {
        id: content
        width: capsule.width
        height: capsule.height

        // Selection emphasis: scale the whole badge up around its centre — the
        // anchored coordinate (= capsule centre) stays pinned, so the marker
        // grows in place. Mirrors TrainSpotter's 1.15× selected scale.
        transformOrigin: Item.Center
        scale: marker.selected ? 1.15 : 1.0
        Behavior on scale {
            enabled: !Theme.reducedMotion
            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
        }

        // No dimming (U3-C1): 0.55 / 0.72 opacity blended stale and suspect
        // markers under 3:1 against the ground. Stale is a hollow capsule and
        // suspect has its own ring, so each state has a shape cue instead.

        // Selection halo: a translucent capsule of the train colour sitting just
        // outside the fill (TrainSpotter parity).
        Rectangle {
            anchors.centerIn: capsule
            width: capsule.width + 14
            height: capsule.height + 14
            radius: height / 2
            color: marker.dotColor
            opacity: 0.30
            visible: marker.selected
        }

        // Status ring (amber / red lateness), drawn just outside the capsule.
        Rectangle {
            anchors.centerIn: capsule
            width: capsule.width + 6
            height: capsule.height + 6
            radius: height / 2
            color: "transparent"
            border.width: 2.5
            border.color: marker.ringColor
            visible: marker.ringColor.a > 0
        }

        // Position-quality outline (#1): a thin neutral ring marks a suspect
        // (poor-accuracy / off-rail) fix. Neutral grey on purpose, so it never
        // reads as one of the coloured delay rings.
        Rectangle {
            anchors.centerIn: capsule
            width: capsule.width + 9
            height: capsule.height + 9
            radius: height / 2
            color: "transparent"
            border.width: 1.5
            border.color: Theme.ringSuspect
            opacity: 0.85
            visible: marker.suspect
        }

        // The capsule: type-coloured fill, white text. Collapses to a small dot
        // when labels are hidden (country scale). A stale train is hollow: card
        // fill inside a grey ring.
        Rectangle {
            id: capsule
            radius: height / 2
            color: marker.stale ? Theme.cardBg : marker.dotColor
            // Edge so the capsule separates from the ground even where the fill
            // can't (Theme.markerEdge, U3-C3).
            border.color: marker.stale ? Theme.trainStale : Theme.markerEdge
            border.width: marker.stale ? 2 : 1
            implicitWidth: marker.labelsVisible ? labelCol.implicitWidth + 14 : 14
            implicitHeight: marker.labelsVisible ? labelCol.implicitHeight + 6 : 14
            width: implicitWidth
            height: implicitHeight

            Column {
                id: labelCol
                anchors.centerIn: parent
                spacing: 0
                visible: marker.labelsVisible

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: marker.badgeLabel
                    font.pointSize: TypeScale.caption
                    font.bold: true
                    color: marker.labelInk
                    // QtRendering's distance-field glyphs go soft at this small a
                    // size. NativeRendering fixed that but pixelated during a map
                    // zoom gesture — this marker DOES get transformed (selection
                    // scale, and the Map's own zoom animation), which is exactly
                    // the case Qt's docs warn NativeRendering handles poorly.
                    // renderTypeQuality raises the distance-field texture's
                    // resolution instead, staying crisp without that limitation.
                    textFormat: Text.PlainText
                    renderType: Text.QtRendering
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: marker.model.speed > 0
                    text: Math.round(marker.model.speed) + " km/h"
                    font.pointSize: TypeScale.caption
                    color: marker.labelInk
                    opacity: 0.9
                    textFormat: Text.PlainText
                    renderType: Text.QtRendering
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                }

                // Lateness as text (paired with the ring colour, not colour alone).
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: marker.late
                    text: qsTr("+%1 min").arg(marker.model.delayMinutes)
                    font.pointSize: TypeScale.caption
                    font.bold: true
                    color: marker.labelInk
                    textFormat: Text.PlainText
                    renderType: Text.QtRendering
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                }
            }
        }

        // Direction arrow — a triangle (apex = travel direction) orbiting the
        // capsule to the heading side. Both its orbit position and its rotation
        // glide along the shortest arc on a turn (TrainSpotter parity).
        Shape {
            id: arrow
            width: marker.arrowW
            height: marker.arrowH
            antialiasing: true
            visible: marker.model.speed > 0
            opacity: marker.arrowOpacity

            // Orbit from the animated `rotation`, not the raw bearing: a turn
            // still glides (via the rotation Behavior) while a capsule resize
            // (labels toggling, speed text width) snaps the arrow with it.
            readonly property real rad: rotation * Math.PI / 180
            readonly property real cx: capsule.width / 2
            readonly property real cy: capsule.height / 2
            // North (0°) → top, clockwise. Item space is y-down, so north is −y.
            x: cx + (cx + marker.arrowGap) * Math.sin(rad) - width / 2
            y: cy - (cy + marker.arrowGap) * Math.cos(rad) - height / 2
            rotation: marker.model.bearing
            transformOrigin: Item.Center

            // U2-O3: 300 ms, not 600. A small element's motion budget is
            // 100–150 ms and anything past 500 ms reads as broken; 300 still
            // glides the arrow around the capsule rather than snapping it.
            // (The 1000 ms CoordinateAnimation above is a different case — it
            // paces real-world movement to the data cadence, not a UI transition.)
            Behavior on rotation { enabled: !Theme.reducedMotion
                RotationAnimation { duration: 300; direction: RotationAnimation.Shortest
                    easing.type: Easing.InOutQuad } }

            ShapePath {
                fillColor: marker.dotColor
                strokeColor: Theme.markerEdge
                strokeWidth: 0.75
                startX: arrow.width / 2; startY: 0
                PathLine { x: 0;            y: arrow.height }
                PathLine { x: arrow.width;  y: arrow.height }
                PathLine { x: arrow.width / 2; y: 0 }
            }
        }

        // Whole marker (capsule + arrow) is clickable. As a bare 14 px dot it
        // reaches 24×24, the WCAG 2.2 2.5.8 minimum (U3-O1).
        // Handlers, not MouseArea: TapHandler doesn't take an exclusive grab
        // on press, so a pan/pinch starting on a marker still reaches the map.
        TapHandler {
            margin: marker.labelsVisible ? 0 : 5
            onTapped: marker.clicked(marker.model.trainNumber, marker.model.departureDate)
        }
        HoverHandler {
            margin: marker.labelsVisible ? 0 : 5
            cursorShape: Qt.PointingHandCursor
        }
    }
}
