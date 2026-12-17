#!/usr/bin/env python3
"""Learn the delay-forecast Bayesian network from Digitraffic history.

Writes resources/models/delay.bifxml (read by DelayPredictor via aGrUM's
BIFXMLBNReader) and resources/models/delay.meta.json (window, sample counts,
metrics); --out DIR writes them to DIR instead, for trial runs. The network is
written only if it beats both baselines on held-out days, otherwise the script
exits non-zero and leaves the old model in place.

--update slides the committed model's window (same length) up to yesterday,
fetching any day not in the cache, and also requires the new network to beat the
committed one on the new held-out days by more than MIN_GAIN log-loss (exit 3
otherwise). Exit 0 with nothing written if the model is already up to date.
--grow does the same but keeps the window's first day, so the window grows by the
new days and no old ones are dropped.

Needs pyAgrum and pandas, e.g. in a venv outside the repo:

    python3 -m venv ~/opt/venv-pyagrum
    ~/opt/venv-pyagrum/bin/pip install pyagrum pandas
    ~/opt/venv-pyagrum/bin/python -I scripts/train_delay_model.py --days 365

Data: GET https://rata.digitraffic.fi/api/v1/trains/<YYYY-MM-DD> — every train
of one departure date with its full timeTableRows. Each day is cached gzipped
under build/delay-cache/ (gitignored), so re-runs only fetch the missing days.

Samples. For each passenger run (trainCategory Commuter / Long-distance), the
timeTableRows are folded into timing points exactly as TrainDetailsService's
buildStops() does (consecutive ARRIVAL/DEPARTURE rows of one station merged,
departure delay preferred). Every point with an actual time is a possible
"now"; every later booked, non-cancelled stop with an actual time is a possible
target. Per run at most NOW_PER_RUN "now" points are drawn, and per "now" at
most TARGETS_PER_NOW targets, each from a different ahead_min bucket, so long
runs don't dominate and pairs from one run stay few (they are correlated).

The bucketing below mirrors src/DelayBuckets.h one to one (tst_delaybuckets
pins the C++ side; keep the two in step):

    cur_delay / target_delay  early <0 · d0_3 0–2 · d3_10 3–9 · d10_20 10–19 · d20p 20+
    ahead_min                 m0_15 · m15_45 · m45_90 · m90_180 · m180p (scheduled minutes)
    category                  commuter · long_distance
    train_type                commuter (any Commuter) · IC · S · PYO · HDM · other
    hour (Helsinki, target)   night 0–5 · morning_peak 6–8 · day 9–14 · evening_peak 15–18 · evening 19–23
    daytype                   weekday · weekend (Sat/Sun)
    season                    winter DJF · spring MAM · summer JJA · autumn SON
    cause                     none · main-category letter (frequent ones) · other

Evaluation: the last ~1/6 of the window (by departure date) is held out. The
network is compared there against (a) the marginal of target_delay and (b)
"delay persists": P(target_delay | cur_delay) alone, both estimated on the
training days with add-one smoothing. Metrics: mean log-loss, multi-class Brier
score, and a per-bucket calibration table.
"""

from __future__ import annotations

import argparse
import datetime as dt
import gzip
import json
import math
import random
import sys
import time
import urllib.error
import urllib.request
from collections import Counter, defaultdict
from pathlib import Path
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parent.parent
CACHE = ROOT / "build" / "delay-cache"
MODELS = ROOT / "resources" / "models"
API = "https://rata.digitraffic.fi/api/v1/trains/{date}"
HEADERS = {"Digitraffic-User": "TrainsOnMap", "Accept-Encoding": "gzip"}
HELSINKI = ZoneInfo("Europe/Helsinki")

NOW_PER_RUN = 4
TARGETS_PER_NOW = 3
CAUSE_MIN_COUNT = 500   # rarer cause letters fold into "other"
# --update replaces the committed network only if log-loss drops by more than this.
# The saved BIFXML rounds probabilities, so an identical retrain still "wins" by ~1e-8;
# 1e-4 is also about the gap seen between the 1- and 2-year models (a tie in practice).
MIN_GAIN = 1e-4

DELAY = ["early", "d0_3", "d3_10", "d10_20", "d20p"]
AHEAD = ["m0_15", "m15_45", "m45_90", "m90_180", "m180p"]
CATEGORY = ["commuter", "long_distance"]
TRAIN_TYPE = ["commuter", "IC", "S", "PYO", "HDM", "other"]
HOUR = ["night", "morning_peak", "day", "evening_peak", "evening"]
DAYTYPE = ["weekday", "weekend"]
SEASON = ["winter", "spring", "summer", "autumn"]
INPUTS = ["cur_delay", "ahead_min", "category", "train_type", "hour", "daytype", "season", "cause"]
TARGET = "target_delay"


# ---- bucketing (mirror of src/DelayBuckets.h) --------------------------------

def delay_label(minutes: int) -> str:
    if minutes < 0:
        return "early"
    if minutes < 3:
        return "d0_3"
    if minutes < 10:
        return "d3_10"
    if minutes < 20:
        return "d10_20"
    return "d20p"


def ahead_label(minutes: float) -> str:
    if minutes < 15:
        return "m0_15"
    if minutes < 45:
        return "m15_45"
    if minutes < 90:
        return "m45_90"
    if minutes < 180:
        return "m90_180"
    return "m180p"


def category_label(train_category: str) -> str | None:
    return {"Commuter": "commuter", "Long-distance": "long_distance"}.get(train_category)


def train_type_label(train_category: str, train_type: str) -> str:
    if train_category == "Commuter":
        return "commuter"
    return train_type if train_type in ("IC", "S", "PYO", "HDM") else "other"


def hour_label(local: dt.datetime) -> str:
    h = local.hour
    if h < 6:
        return "night"
    if h < 9:
        return "morning_peak"
    if h < 15:
        return "day"
    if h < 19:
        return "evening_peak"
    return "evening"


def daytype_label(local: dt.datetime) -> str:
    return "weekend" if local.isoweekday() >= 6 else "weekday"


def season_label(local: dt.datetime) -> str:
    m = local.month
    if m == 12 or m <= 2:
        return "winter"
    if m <= 5:
        return "spring"
    if m <= 8:
        return "summer"
    return "autumn"


def cause_letter(code: str) -> str:
    return code[:1].upper() if code else "none"


# ---- data --------------------------------------------------------------------

def fetch_day(day: dt.date) -> list:
    """One departure date's trains, from the cache or (politely) the API."""
    path = CACHE / f"{day.isoformat()}.json.gz"
    if not path.exists():
        req = urllib.request.Request(API.format(date=day.isoformat()), headers=HEADERS)
        for attempt in range(4):
            try:
                with urllib.request.urlopen(req, timeout=60) as r:
                    body = r.read()
                    if r.headers.get("Content-Encoding") != "gzip":
                        body = gzip.compress(body)
                break
            except (urllib.error.URLError, TimeoutError) as e:
                if attempt == 3:
                    raise
                print(f"  {day}: {e}; retrying", file=sys.stderr)
                time.sleep(5 * (attempt + 1))
        CACHE.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(".tmp")
        tmp.write_bytes(body)
        tmp.rename(path)
        time.sleep(0.5)
    return json.loads(gzip.decompress(path.read_bytes()))


def parse_utc(s: str | None) -> dt.datetime | None:
    if not s:
        return None
    return dt.datetime.fromisoformat(s.replace("Z", "+00:00"))


def build_points(rows: list) -> list[dict]:
    """TrainDetailsService::buildStops(), in Python: merged timing points."""
    points: list[dict] = []
    for row in rows:
        code = row.get("stationShortCode", "")
        if not points or points[-1]["code"] != code:
            points.append({"code": code, "arr": None, "dep": None, "delay": 0, "arr_diff": None,
                           "dep_diff": None, "cancelled": False, "cause": "", "commercial": False,
                           "stopping": False, "seen": False, "departed": False})
        p = points[-1]
        is_arrival = row.get("type") == "ARRIVAL"
        sched = parse_utc(row.get("scheduledTime"))
        diff = row.get("differenceInMinutes")
        if is_arrival:
            p["arr"] = sched
        else:
            p["dep"] = sched
        if diff is not None and row.get("actualTime"):
            p["arr_diff" if is_arrival else "dep_diff"] = diff
        d = diff or 0
        if not is_arrival or p["delay"] == 0:
            p["delay"] = d
        if row.get("cancelled"):
            p["cancelled"] = True
        causes = row.get("causes") or []
        if causes and (not is_arrival or not p["cause"]):
            code_ = causes[0].get("categoryCode") or ""
            if code_:
                p["cause"] = code_
        if row.get("commercialStop"):
            p["commercial"] = True
        if row.get("trainStopping"):
            p["stopping"] = True
        if row.get("actualTime"):
            p["seen"] = True
            if not is_arrival:
                p["departed"] = True
    any_commercial = any(p["commercial"] for p in points)
    any_stopping = any(p["stopping"] for p in points)
    for p in points:
        p["booked"] = p["commercial"] if any_commercial else (p["stopping"] if any_stopping else True)
    return points


def samples_for_run(train: dict, rng: random.Random) -> list[dict]:
    category = category_label(train.get("trainCategory", ""))
    if category is None or train.get("cancelled"):
        return []
    ttype = train_type_label(train.get("trainCategory", ""), train.get("trainType", ""))
    points = build_points(train.get("timeTableRows") or [])
    nows = [i for i, p in enumerate(points) if p["seen"]]
    rng.shuffle(nows)
    out = []
    for i in nows[:NOW_PER_RUN]:
        now = points[i]
        # The current delay as the app sees it: the point's delayMinutes, which is
        # the departure difference once departed and the arrival one before.
        cur = now["dep_diff"] if now["departed"] and now["dep_diff"] is not None else now["arr_diff"]
        if cur is None:
            cur = now["dep_diff"]
        if cur is None:
            continue
        ref = now["dep"] if now["departed"] and now["dep"] else (now["arr"] or now["dep"])
        if ref is None:
            continue
        cause = ""
        for k in range(i, -1, -1):
            if points[k]["cause"]:
                cause = points[k]["cause"]
                break
        by_bucket = defaultdict(list)
        for j in range(i + 1, len(points)):
            t = points[j]
            if not t["booked"] or t["cancelled"]:
                continue
            tdiff = t["arr_diff"] if t["arr_diff"] is not None else t["dep_diff"]
            tsched = t["arr"] or t["dep"]
            if tdiff is None or tsched is None:
                continue
            ahead = max(0.0, (tsched - ref).total_seconds() / 60)
            by_bucket[ahead_label(ahead)].append((tsched, tdiff))
        buckets = list(by_bucket)
        rng.shuffle(buckets)
        for b in buckets[:TARGETS_PER_NOW]:
            tsched, tdiff = rng.choice(by_bucket[b])
            local = tsched.astimezone(HELSINKI)
            out.append({"cur_delay": delay_label(cur), "ahead_min": b, "category": category,
                        "train_type": ttype, "hour": hour_label(local),
                        "daytype": daytype_label(local), "season": season_label(local),
                        "cause": cause_letter(cause), TARGET: delay_label(tdiff)})
    return out


# ---- model -------------------------------------------------------------------

def template_bn(gum, cause_labels: list[str]):
    """All variables with their full contract label sets, no arcs."""
    bn = gum.BayesNet("delay")
    for name, labels in [("cur_delay", DELAY), (TARGET, DELAY), ("ahead_min", AHEAD),
                         ("category", CATEGORY), ("train_type", TRAIN_TYPE), ("hour", HOUR),
                         ("daytype", DAYTYPE), ("season", SEASON), ("cause", cause_labels)]:
        bn.add(gum.LabelizedVariable(name, name, labels))
    return bn


def posterior_fn(gum, bn):
    """ev (labels in INPUTS order) -> P(target_delay) list, memoised. A cause letter the
    network has no label for (a model learned on other days) is read as "other"."""
    ie = gum.LazyPropagation(bn)
    ie.addTarget(TARGET)
    causes = set(bn.variable("cause").labels())
    cache = {}

    def post(ev):
        if ev not in cache:
            ie.eraseAllEvidence()
            for var, lab in zip(INPUTS, ev):
                ie.addEvidence(var, lab if var != "cause" or lab in causes else "other")
            ie.makeInference()
            p = ie.posterior(TARGET)
            cache[ev] = [p[{TARGET: l}] for l in DELAY]
        return cache[ev]
    return post


def evaluate(gum, bn, test, train_counts, previous=None):
    """Log-loss / Brier / calibration of the network, the two baselines and, if given,
    the previous network."""
    marg = Counter(r[TARGET] for r in train_counts)
    n = sum(marg.values())
    p_marg = [(marg[l] + 1) / (n + len(DELAY)) for l in DELAY]
    by_cur = defaultdict(Counter)
    for r in train_counts:
        by_cur[r["cur_delay"]][r[TARGET]] += 1
    p_persist = {c: [(by_cur[c][l] + 1) / (sum(by_cur[c].values()) + len(DELAY)) for l in DELAY]
                 for c in DELAY}

    groups = Counter((tuple(r[v] for v in INPUTS), r[TARGET]) for r in test)
    models = {"network": posterior_fn(gum, bn), "persistence": lambda ev: p_persist[ev[0]],
              "marginal": lambda ev: p_marg}
    if previous is not None:
        models["previous"] = posterior_fn(gum, previous)
    res = {}
    for name, f in models.items():
        ll = brier = 0.0
        pred_sum = [0.0] * len(DELAY)
        total = 0
        for (ev, y), cnt in groups.items():
            p = f(ev)
            yi = DELAY.index(y)
            ll += -math.log(max(p[yi], 1e-12)) * cnt
            brier += sum((p[k] - (1.0 if k == yi else 0.0)) ** 2 for k in range(len(DELAY))) * cnt
            for k in range(len(DELAY)):
                pred_sum[k] += p[k] * cnt
            total += cnt
        res[name] = {"log_loss": ll / total, "brier": brier / total,
                     "mean_predicted": {l: pred_sum[k] / total for k, l in enumerate(DELAY)}}
    obs = Counter(y for (_, y), cnt in groups.items() for _ in range(cnt))
    res["observed"] = {l: obs[l] / len(test) for l in DELAY}
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--days", type=int, default=365, help="length of the window (default 365)")
    ap.add_argument("--end-date", type=dt.date.fromisoformat,
                    default=dt.date.today() - dt.timedelta(days=1),
                    help="last departure date, YYYY-MM-DD (default yesterday)")
    ap.add_argument("--seed", type=int, default=20261129)
    ap.add_argument("--force", action="store_true",
                    help="write the model even if it does not beat the baselines")
    ap.add_argument("--out", type=Path, default=MODELS,
                    help="directory for delay.bifxml and delay.meta.json "
                         "(default resources/models, i.e. replace the committed model)")
    ap.add_argument("--update", action="store_true",
                    help="slide the committed model's window up to yesterday (same length; "
                         "--days/--end-date are ignored) and write the result only if it also "
                         "beats the committed model on the new held-out days")
    ap.add_argument("--grow", action="store_true",
                    help="like --update, but keep the window's first day: the window grows "
                         "to yesterday and no old days are dropped")
    args = ap.parse_args()
    args.update = args.update or args.grow

    import pandas as pd
    import pyagrum as gum

    previous = prev_meta = None
    if args.update:
        prev_meta = json.loads((MODELS / "delay.meta.json").read_text())
        first = dt.date.fromisoformat(prev_meta["window"]["first"])
        last = dt.date.fromisoformat(prev_meta["window"]["last"])
        yesterday = dt.date.today() - dt.timedelta(days=1)
        if last >= yesterday:
            print(f"model is up to date (data through {last:%d.%m.%Y})")
            return 0
        if args.grow:
            args.days = (yesterday - first).days + 1
        else:
            args.days = (last - first).days + 1
        args.end_date = yesterday
        missing = sum(1 for k in range(args.days)
                      if not (CACHE / f"{yesterday - dt.timedelta(days=k)}.json.gz").exists())
        print(f"{'growing' if args.grow else 'updating'}: {(yesterday - last).days} days since "
              f"{last:%d.%m.%Y} ({missing} to fetch), window {args.days} days")
        previous = gum.loadBN(str(MODELS / "delay.bifxml"))

    days = [args.end_date - dt.timedelta(days=k) for k in range(args.days - 1, -1, -1)]
    split = days[len(days) - max(1, len(days) // 6)]
    rng = random.Random(args.seed)
    train_rows, test_rows = [], []
    t0 = time.time()
    for n, day in enumerate(days, 1):
        rows = [s for t in fetch_day(day) for s in samples_for_run(t, rng)]
        (test_rows if day >= split else train_rows).extend(rows)
        if n % 30 == 0 or n == len(days):
            print(f"  {n}/{len(days)} days, {len(train_rows) + len(test_rows)} samples "
                  f"({time.time() - t0:.0f} s)")
    if not train_rows or not test_rows:
        print("no samples", file=sys.stderr)
        return 1

    letters = Counter(r["cause"] for r in train_rows)
    keep = sorted(l for l, c in letters.items() if l != "none" and c >= CAUSE_MIN_COUNT)
    cause_labels = ["none", *keep, "other"]
    for r in (*train_rows, *test_rows):
        if r["cause"] not in cause_labels:
            r["cause"] = "other"
    print(f"cause labels: {cause_labels}")

    df = pd.DataFrame(train_rows, columns=[*INPUTS, TARGET])
    learner = gum.BNLearner(df, template_bn(gum, cause_labels))
    learner.useGreedyHillClimbing()
    learner.useScoreBIC()
    learner.useSmoothingPrior(1.0)
    learner.addMandatoryArc("cur_delay", TARGET)
    for v in INPUTS:
        learner.addForbiddenArc(TARGET, v)
    bn = learner.learnBN()
    arcs = sorted((bn.variable(a).name(), bn.variable(b).name()) for a, b in bn.arcs())
    print(f"learned {bn.sizeArcs()} arcs:")
    for a, b in arcs:
        print(f"  {a} -> {b}")
    print(f"parents of {TARGET}: {sorted(bn.variable(p).name() for p in bn.parents(TARGET))}")

    metrics = evaluate(gum, bn, test_rows, train_rows, previous)
    print(f"\nheld-out days from {split} ({len(test_rows)} samples):")
    for name in ("network", "persistence", "marginal", "previous"):
        if name not in metrics:
            continue
        m = metrics[name]
        print(f"  {name:12s} log-loss {m['log_loss']:.4f}  Brier {m['brier']:.4f}")
    print("  calibration (mean predicted vs observed):")
    for l in DELAY:
        print(f"    {l:7s} network {metrics['network']['mean_predicted'][l]:.3f}"
              f"  observed {metrics['observed'][l]:.3f}")

    beats = all(metrics["network"]["log_loss"] < metrics[b]["log_loss"]
                for b in ("persistence", "marginal"))
    meta = {
        "trained_on": dt.date.today().isoformat(),
        "window": {"first": days[0].isoformat(), "last": days[-1].isoformat(),
                   "test_from": split.isoformat()},
        "samples": {"train": len(train_rows), "test": len(test_rows)},
        "pyagrum": gum.__version__,
        "structure": {"score": "BIC", "search": "greedy hill climbing", "prior": "smoothing 1.0",
                      "arcs": [list(a) for a in arcs]},
        "cause_labels": cause_labels,
        "metrics": metrics,
        "beats_baselines": beats,
    }
    if previous is not None:
        meta["previous"] = {"window": prev_meta["window"],
                            "log_loss_on_new_test": metrics["previous"]["log_loss"]}
    if not beats and not args.force:
        print("\nthe network does not beat both baselines on log-loss; model not written",
              file=sys.stderr)
        return 2
    # The window's end moves forward by d days and its held-out sixth grows by at most
    # d // 6 + 1, so the split never moves back (sliding or --grow): the new test days
    # postdate the old model's training days, a fair head-to-head on data neither learned.
    if previous is not None and not args.force and \
            metrics["previous"]["log_loss"] - metrics["network"]["log_loss"] <= MIN_GAIN:
        print(f"\nthe new network does not beat the committed one by more than {MIN_GAIN} "
              "log-loss on the held-out days; model not written", file=sys.stderr)
        return 3
    out_model, out_meta = args.out / "delay.bifxml", args.out / "delay.meta.json"
    args.out.mkdir(parents=True, exist_ok=True)
    gum.saveBN(bn, str(out_model))
    out_meta.write_text(json.dumps(meta, indent=2) + "\n")
    print(f"\nwrote {out_model} ({out_model.stat().st_size // 1024} KiB) and {out_meta}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
