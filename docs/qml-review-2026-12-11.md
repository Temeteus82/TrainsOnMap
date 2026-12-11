# QML review: `qml/` (2026-12-11)

A run of the `qt-qml-review` skill over the 11 files in `qml/`, on `main` at `54b17c0`. It had three phases:

1. The skill's deterministic linter, which found 148 issues.
2. `qmllint` from Qt 6.12.1, run with the `build/macos-clang-qt612` import paths.
3. Six read-only analysis agents: bindings, layout, loading/lifecycle, delegates, states, and performance.

The agents rate each finding for confidence. A score of 80 or more is a finding; 60–79 is an item to check by hand.

IDs use a `Q1-` prefix so they don't collide with the `R3-`, `CPP*-` and `U*-` tags already quoted in source comments.

## Status

| Finding | Status |
|---|---|
| Q1-D1 to Q1-D6 | Fixed on `fix/qml-review-findings`. The app builds, the 13 tests pass, `qmllint` reports nothing new, and a 25 s live run logged no QML warnings. None of the fixes was tried by hand: tapping or dragging on markers, filtering out the selected train, or zooming across level 8. |
| Q1-I1, Q1-I2 | Open, need checking in the running app. |
| Q1-L1 to Q1-L6 | Open. Mostly style; fix them as files are touched. |

---

## Fixed

- **Q1-D1** `TrainMarker.qml`: the arrow's `x`/`y` Behaviors also animated capsule resizes (labels toggling, speed text width), so the arrow slid off the badge for 300 ms, and the whole fleet animated at once when the zoom crossed 8. The arrow's orbit is now derived from its animated `rotation`.
- **Q1-D2** `Main.qml`: `labelsVisible` ran `cos` and `pow` per marker on every zoom frame. The zoom terms now live on `map`, and markers multiply them by a per-fix `cosLat`.
- **Q1-D3**: added `Text.PlainText` to marker, weather-chip and panel delegate text. AutoText scanned for rich text on every update, and would render a `<` from the feed as markup.
- **Q1-D4** `TrainDetailPanel.qml`: the status label didn't wrap, so an error status containing a URL drew past the card. It now uses `Layout.fillWidth` with wrapping. The StationBoardPanel status label wraps too.
- **Q1-D5** `TrainListPanel.qml`: removing the current row moved the highlight, and Enter, to a neighbouring train. Clearing the search also selected row 0 on its own. The current index is now cleared when its row is removed.
- **Q1-D6**: train and station markers used MouseArea, which grabs on press and competes with the map's pan and pinch. They now use `TapHandler` and `HoverHandler`, keeping the 24×24 hit area through `margin`.

---

## Open: check by hand

### Q1-I1: A tall InfoPanel can push TrainListPanel off-screen (confidence 72)
`qml/InfoPanel.qml:73`, `qml/Main.qml:535-545`

InfoPanel caps its height at `parent.height - y - 12`, which ignores the list card anchored below it. At that cap, the list's height clamps to 0 when expanded, or its header falls off-screen when collapsed. Either way the keyboard-accessible train list (U2-C1) disappears. No minimum window size is set.

**To check:** open the settings group, then make the window shorter.

**Fix idea:** make InfoPanel's cap reserve space for the list's collapsed header, or put both cards in one `ColumnLayout` with `Layout.minimumHeight`. Also set the window's `minimumHeight`.

### Q1-I2: Hidden marker labels still update at country zoom (confidence 68)
`qml/TrainMarker.qml:229-274`

Below zoom 8 only `visible` is turned off. The three Texts still update their text and layout on every poll, for every train.

**To check:** profile zoomed out with the full fleet, and compare against a build with the label Column in a `Loader { active: labelsVisible }`. That Loader would create and destroy the labels at every crossing of zoom 8, which is the trade-off.

---

## Open: lint

The full output is reproducible with `python3 <qt-qml-review>/references/lint-scripts/qt_qml_lint.py qml/*.qml`.

- **Q1-L1 Ordering (ORD-1), 91 hits**, mostly in TrainDetailPanel, InfoPanel and StationBoardPanel: property assignments after `Layout.*` attached properties, and ids placed mid-object. Style only.
- **Q1-L2 Transparent Rectangle (PRF-1), 17 hits**: these still create a scene-graph node. The two per-train ones (`TrainMarker.qml` status and suspect rings) matter most. Rectangles that draw a border are fine as they are.
- **Q1-L3 `property var` (BND-1), 11 hits**: give each a real type where one exists. Delegate `required property var model` stays as it is.
- **Q1-L4 Group notation (STY-3), 15 hits; `clip` (PRF-3), 6 hits**: the ListView clips are correct. Check the per-row clip in the timetable delegate (`TrainDetailPanel.qml`, `ItemDelegate`).
- **Q1-L5 Other, 8 hits**:
  - `Main.qml:6` versioned import and import order. `MapLibre.Location 4.0` may need its version.
  - No `id: root` in Main, Theme, TrainMarker and TypeScale.
  - `var` at `TrainDetailPanel.qml:163`.
  - `list<>` at `TrainDetailPanel.qml:559`, which is fine because the list is replaced whole.
- **Q1-L6 Unqualified `model.*` in delegates (qmllint)**, `Main.qml` weather chip and station delegate: this resolves through the context object at runtime, but qmlsc can't compile it, and a `model` property added to an inner type would take over the lookup. Give each delegate root an id and qualify the access, as `TrainListPanel` does with `row.model`.

**qmllint noise, no action needed:**
- `MapLibre.Location` doesn't import for the linter. That causes the unqualified warnings at `Main.qml:187` and `:192`, which resolve correctly at runtime.
- The Theme and TypeScale singleton warnings come from linting the source without the generated qmldir.
- `TrainListPanel` `activate`: `currentItem` is typed `QQuickItem*`, but the call resolves at runtime.
