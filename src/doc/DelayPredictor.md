# DelayPredictor

## 1. Class Overview

`DelayPredictor` gives a probability distribution over the delay a train will have
at one of its upcoming stops. The distribution comes from a **Bayesian network**
that is learned offline from Digitraffic history (`scripts/train_delay_model.py`,
pyAgrum) and shipped as BIFXML. In the app it is evaluated with
[aGrUM](https://agrum.gitlab.io)'s exact `LazyPropagation` inference.

Because it is a real inference engine, inputs that aren't known (no actual time
yet, a missing timestamp) are left out of the evidence and marginalised over.
There are no default values to invent.

## 2. Project Structure and Dependencies

| File | Role |
|------|------|
| `src/DelayPredictor.h` | Public API: plain C++17 + QtCore, no aGrUM types. |
| `src/DelayPredictor.cpp` | The aGrUM implementation (C++20), compiled only into `trainsonmap_bayes` when `TRAINSONMAP_WITH_AGRUM=ON`. |
| `src/DelayPredictorStub.cpp` | Same class for builds without aGrUM: `isCompiledIn()` and `isAvailable()` are false, `predict()` is empty. |
| `src/DelayBuckets.h` | Header-only `delaybuckets` namespace: the variable contract and the bucketing of raw values into labels. |
| `resources/models/delay.bifxml` | The learned network, embedded as `:/models/delay.bifxml`. |

- **Owner:** `TrainDetailsService` holds one, loads the embedded model (or
  `$TRAINSONMAP_DELAY_MODEL`) at construction, and calls `applyForecasts()`
  from `rebuildStops()`.
- **Tests:** `tests/tst_delaybuckets.cpp` always runs.
  `tests/tst_delaypredictor.cpp` runs on aGrUM builds, against
  `tests/data/delay_fixture.bifxml`.
- **Link isolation:** aGrUM's targets are imported directly from
  `<prefix>/lib/cmake/aGrUM/agrum{BASE,BN}-targets.cmake`. The project doesn't
  use `find_package(aGrUM)`, because that config file includes the target files
  of every module, so it fails on a BN-only install.

## 3. The variable contract

| Variable | Labels |
|----------|--------|
| `cur_delay`, `target_delay` | `early` (<0) · `d0_3` · `d3_10` · `d10_20` · `d20p` |
| `ahead_min` | `m0_15` · `m15_45` · `m45_90` · `m90_180` · `m180p` |
| `category` | `commuter` · `long_distance` |
| `train_type` | `commuter` · `IC` · `S` · `PYO` · `HDM` · `other` |
| `hour` (Helsinki local, at target) | `night` · `morning_peak` · `day` · `evening_peak` · `evening` |
| `daytype` | `weekday` · `weekend` |
| `season` | `winter` · `spring` · `summer` · `autumn` |
| `cause` | `none` · learned category letters · `other` |

`load()` rejects a network whose fixed variables are missing or have a different
label set (order doesn't matter), or whose `cause` lacks `none`/`other`. A cause
letter that the network doesn't know maps to `other`.

## 4. API

```cpp
struct DelayEvidence {
    std::optional<int> curDelayMinutes;  // unknown before departure
    int aheadMinutes = -1;               // <0 unknown
    QString trainCategory, trainType;    // raw Digitraffic values
    QDateTime targetScheduled;           // invalid = unknown
    QString causeCode;                   // empty = none
};

static bool isCompiledIn();
bool load(const QByteArray &bifxml, QString *error = nullptr);
bool loadFile(const QString &path, QString *error = nullptr);
bool isAvailable() const;
QList<double> predict(const DelayEvidence &) const;  // DelayLabels order, or empty
```

`predict()` returns empty when no model is loaded, or when the train category
isn't covered (cargo and others). Results are cached on the bucketed evidence
string (at most 4096 entries). The panel is rebuilt on every live MQTT message,
but the distinct evidence combinations are few.

## 5. How the service builds the evidence (`TrainDetailsService::applyForecasts`)

- **Now:** the last timing point (booked or passing) that has an actual time.
  Its `delayMinutes` is `cur_delay`. Its scheduled departure (or arrival, if the
  train hasn't left it yet) is the reference for `ahead_min`.
- **Cause:** the latest cause code at or before "now".
- **Targets:** every booked, non-cancelled stop after "now". Each uses its own
  scheduled arrival (departure at the origin) for `ahead_min`, `hour`, `daytype`
  and `season`.
- **Before departure:** `cur_delay` is unset and `ahead_min` counts from the
  origin's scheduled departure.

## 6. Threading

Not thread-safe: the `LazyPropagation` engine is reused across calls. It lives on
the GUI thread with its owning service.
