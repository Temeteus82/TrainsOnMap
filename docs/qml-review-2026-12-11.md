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
| Q1-D1 to Q1-D6 | Fixed (PR #113). Q1-D5 was confirmed on 2026-12-12 in the running app: filtering the selected train out and back in leaves nothing selected. Dragging or pinching on a marker, and zooming across level 8, have still not been tried by hand. |
| Q1-D7 | Found and fixed 2026-12-12 while checking screenshots. |
| Q1-I1 | Confirmed and fixed 2026-12-12. It was worse than suspected: it happened at the default window size. |
| Q1-I2 | Measured 2026-12-12, no change needed. |
| Q1-L1, Q1-L2, Q1-L4, Q1-L5 | Closed. The `var` and the timetable's per-row `clip` are fixed; the rest is style, or a false positive, and stays as it is. |
| Q1-L3, Q1-L6 | Fixed where a real type exists. |

---

## Fixed

- **Q1-D1** `TrainMarker.qml`: the arrow's `x`/`y` Behaviors also animated capsule resizes (labels toggling, speed text width), so the arrow slid off the badge for 300 ms, and the whole fleet animated at once when the zoom crossed 8. The arrow's orbit is now derived from its animated `rotation`.
- **Q1-D2** `Main.qml`: `labelsVisible` ran `cos` and `pow` per marker on every zoom frame. The zoom terms now live on `map`, and markers multiply them by a per-fix `cosLat`.
- **Q1-D3**: added `Text.PlainText` to marker, weather-chip and panel delegate text. AutoText scanned for rich text on every update, and would render a `<` from the feed as markup.
- **Q1-D4** `TrainDetailPanel.qml`: the status label didn't wrap, so an error status containing a URL drew past the card. It now uses `Layout.fillWidth` with wrapping. The StationBoardPanel status label wraps too.
- **Q1-D5** `TrainListPanel.qml`: removing the current row moved the highlight, and Enter, to a neighbouring train. Clearing the search also selected row 0 on its own. The current index is now cleared when its row is removed.
- **Q1-D6**: train and station markers used MouseArea, which grabs on press and competes with the map's pan and pinch. They now use `TapHandler` and `HoverHandler`, keeping the 24×24 hit area through `margin`.
- **Q1-D7** `TrainDetailPanel.qml`, `InfoPanel.qml`: the close button and the collapse chevron sat mid-header instead of at the right edge. A nested `ColumnLayout` with `Layout.fillWidth` doesn't stretch unless one of its children fills too, so the title labels now do.

---

## Checked by hand

### Q1-I1: A tall InfoPanel can push TrainListPanel off-screen (confidence 72)
`qml/InfoPanel.qml:73`, `qml/Main.qml:535-545`

InfoPanel caps its height at `parent.height - y - 12`, which ignores the list card anchored below it. At that cap, the list's height clamps to 0 when expanded, or its header falls off-screen when collapsed. Either way the keyboard-accessible train list (U2-C1) disappears. No minimum window size is set.

**Result (2026-12-12):** measured with the real panels in an offscreen harness. With the settings group open, InfoPanel wants 794 px, so at the default 820 px window the expanded list got 0 px and the collapsed header ended at 864 px, below the window.

**Fix:** InfoPanel has a `bottomReserve`, which `Main.qml` sets from the new `TrainListPanel.minimumHeight` (the header, or header, search field and two rows when expanded). The window has a 660×480 minimum. The list now keeps 172 px, and its bottom edge stays inside the window in all 12 combinations of settings open/closed, list expanded/collapsed and 820/600/480 px height.

### Q1-I2: Hidden marker labels still update at country zoom (confidence 68)
`qml/TrainMarker.qml:229-274`

Below zoom 8 only `visible` is turned off. The three Texts still update their text and layout on every poll, for every train.

**Result (2026-12-12):** not worth changing. In a synthetic benchmark (offscreen), updating 1,500 hidden Texts, i.e. 500 trains at once, took about 5 ms. Live updates arrive one train at a time, and the live fleet was about 160 trains.

---

## Lint

The full output is reproducible with `python3 <qt-qml-review>/references/lint-scripts/qt_qml_lint.py qml/*.qml`.

- **Q1-L1 Ordering (ORD-1), 91 hits**, mostly in TrainDetailPanel, InfoPanel and StationBoardPanel: property assignments after `Layout.*` attached properties, and ids placed mid-object. Style only.
- **Q1-L2 Transparent Rectangle (PRF-1), 17 hits**: no change. Each one draws a border (focus, status and suspect rings, checkboxes) or a hover fill, so `Item` can't replace it.
- **Q1-L3 `property var` (BND-1), 11 hits**: the panels' `details`, `service` and `model`, and the carriage `amenities`, now have real types. Delegate `model` and the diagnostics maps (`selMatch`, `matchInfo`) stay `var`, as does `trailPoints`.
- **Q1-L4 Group notation (STY-3), 15 hits; `clip` (PRF-3), 6 hits**: the ListView clips are correct. The per-row clip in the timetable delegate was left over from rows that collapsed to zero height, and is removed.
- **Q1-L5 Other, 8 hits**:
  - `Main.qml:6` versioned import and import order. `MapLibre.Location 4.0` may need its version.
  - No `id: root` in Main, Theme, TrainMarker and TypeScale.
  - `var` at `TrainDetailPanel.qml:163`: fixed.
  - `list<>` at `TrainDetailPanel.qml:559`, which is fine because the list is replaced whole.
- **Q1-L6 Unqualified `model.*` in delegates (qmllint)**, `Main.qml` weather chip and station delegate: this resolves through the context object at runtime, but qmlsc can't compile it, and a `model` property added to an inner type would take over the lookup. Fixed: the delegate roots have ids and the access is qualified.

**qmllint noise, no action needed:**
- `MapLibre.Location` doesn't import for the linter. That causes the unqualified warnings at `Main.qml:187` and `:192`, which resolve correctly at runtime.
- The Theme and TypeScale singleton warnings come from linting the source without the generated qmldir.
- `TrainListPanel` `activate`: `currentItem` is typed `QQuickItem*`, but the call resolves at runtime.
