# UI polish plan (2026-12-30)

Goal: make the UI look more modern and polished without losing what the three UI
audits established.

Basis: a read-only scan of the eleven files in `qml/` at `5cab73e`. The app was
**not run**, so check the visual points against the real window before acting on
them. Line numbers refer to that commit.

**Status (2026-12-30): all three steps implemented.**

Correction to F3: the carriage and forecast tooltips did not clash with the theme,
they never appeared. The attached `ToolTip.text` form loads its tip from the
`QtQuick.Controls` module, and only `QtQuick.Controls.Basic` is deployed. They are
declared as `ToolTip {}` objects now.

## Summary

The base is solid: one theme file, one type scale, automated contrast checks.
What dates the UI is inconsistent cards, flat depth and checkbox-heavy controls,
not the colours.

## Findings

| # | Issue | Where |
|---|---|---|
| F1 | Only the info card has a shadow, and it is a hard-edged offset rectangle. The other cards have none. | `InfoPanel.qml:81` |
| F2 | Corner radius is 12 on the left cards and 8 on the right. Padding is 16, 12 or 14. Right-panel width is 340 or 320. | All panels, `Main.qml:602,635` |
| F3 | Tooltips and spinners use the system palette, so they can clash when Light or Dark is forced. | `TrainDetailPanel.qml:184,360`, `StationBoardPanel.qml:108` |
| F4 | The full-width 44 px Refresh button is the loudest element, though the data is already live. | `InfoPanel.qml:264` |
| F5 | Toggle rows and theme segments have no hover feedback. | `ToggleRow.qml`, `InfoPanel.qml:460` |
| F6 | Status is a stack of similar grey text lines, including "track segments", which is mostly a diagnostic. | `InfoPanel.qml:194-261` |
| F7 | Timetable rows are dense: `arr 12:03 → 12:05`, a separate delay, and a square-ended forecast bar. | `TrainDetailPanel.qml:589-762` |
| F8 | The scrollbar is written four times and the close button twice, with small differences. The detail panel has its own copy of `ToggleRow`. | `InfoPanel.qml:153`, `TrainListPanel.qml:123`, `TrainDetailPanel.qml:98,419,489`, `StationBoardPanel.qml:64,124` |

## Plan

### Step 1: consistent base (small, low risk)

- [x] Add a shared `Card.qml`: radius 12, 16 px padding, soft shadow using
      `RectangularShadow` from `QtQuick.Effects` (no new dependency). Use it for
      the four panels and the empty-state card. (F1, F2)
- [x] Use one width for both right-hand panels. (F2)
- [x] Set the window palette from `Theme`, so tooltips and spinners follow the
      app theme. (F3)
- [x] Share one scrollbar and one close button, and reuse `ToggleRow` for "Show
      all timing points". (F8)

### Step 2: modern controls (small to medium)

- [x] Turn the checkboxes into sliding switches with hover states, and add hover
      to the theme segments. (F5)
- [x] Shrink Refresh to an icon button in the header. Keep its "Refreshing…"
      state visible and its accessible name. (F4)
- [x] Make the train count the headline, with a "LIVE" pill beside it. Move
      "track segments" into the settings group. (F6)
- [x] Slide the right-hand panels in slightly as they fade.

### Step 3: stronger train identity (medium, biggest visual gain)

- [x] Replace the dots in the train list with coloured badges such as `IC 967`,
      matching the map markers.
- [x] Draw the timetable as a vertical route line with stop dots: filled for
      passed, highlighted for next. (F7)
- [x] Show the scheduled time struck through beside the new estimate, and round
      the ends of the forecast bar. (F7)

Do steps 1 and 2 first, then step 3 separately once the result has been seen.

## Keep as is

- Train marker colours: the light palette deliberately matches juliadata.fi.
- The contrast-tested palette. Any new or changed colour token must pass
  `scripts/check_contrast.py` (ctest `contrast`); add new tokens to its lists.
- The four `TypeScale` text sizes.
- Keyboard operation, focus rings, and accessible names and roles.
- "Reduce motion": every new animation must respect `Theme.reducedMotion`.

## Not planned

- Frosted-glass blur: it would mean re-rendering the live map behind every card.

## Checks for each step

- Run the app in Light, Dark and Auto, including a forced theme that differs from
  the system one.
- Try the minimum window size (660×480) and both right-hand panels.
- Tab through the changed controls, and use Space/Enter and Escape.
- Run ctest, including `contrast`.
