#pragma once

#include <QDateTime>
#include <QString>
#include <QTimeZone>

/// Discretisation of the delay-forecast network's inputs and output — the
/// shared contract between the offline trainer (scripts/train_delay_model.py,
/// which must bucket identically) and DelayPredictor, which sets these labels
/// as evidence on the learned Bayesian network.
///
/// Header-only and pure QtCore (no aGrUM), so it is unit-tested on every build,
/// including CI where the predictor itself is compiled out.
///
///   variable       labels (boundaries)
///   cur_delay /    early (<0) · d0_3 (0–2) · d3_10 (3–9) · d10_20 (10–19) · d20p (20+)
///   target_delay   minutes, Digitraffic `differenceInMinutes`
///   ahead_min      m0_15 · m15_45 · m45_90 · m90_180 · m180p
///                  scheduled minutes from the current stop to the target stop
///   category       commuter · long_distance   (anything else: no forecast)
///   train_type     commuter (any Commuter-category train) · IC · S · PYO · HDM · other
///   hour           night 0–5 · morning_peak 6–8 · day 9–14 · evening_peak 15–18 · evening 19–23
///                  local Europe/Helsinki hour of the target's scheduled time
///   daytype        weekday · weekend (Sat/Sun; public holidays are not special-cased)
///   season         winter (Dec–Feb) · spring (Mar–May) · summer (Jun–Aug) · autumn (Sep–Nov)
///   cause          none · the upper-cased first letter of the latest `categoryCode`
///                  reported at or before the current stop. Letters the network does
///                  not know map to `other` in DelayPredictor (the label set is learned).
namespace delaybuckets {

/// Index order of the cur_delay / target_delay labels; DelayPredictor returns
/// the target posterior in this order.
inline constexpr int DelayBucketCount = 5;
inline const char *const DelayLabels[DelayBucketCount] = {"early", "d0_3", "d3_10", "d10_20", "d20p"};

inline int delayIndex(int minutes)
{
    if (minutes < 0)
        return 0;
    if (minutes < 3)
        return 1;
    if (minutes < 10)
        return 2;
    if (minutes < 20)
        return 3;
    return 4;
}

inline QString delayLabel(int minutes)
{
    return QString::fromLatin1(DelayLabels[delayIndex(minutes)]);
}

inline QString aheadLabel(int minutes)
{
    if (minutes < 15)
        return QStringLiteral("m0_15");
    if (minutes < 45)
        return QStringLiteral("m15_45");
    if (minutes < 90)
        return QStringLiteral("m45_90");
    if (minutes < 180)
        return QStringLiteral("m90_180");
    return QStringLiteral("m180p");
}

/// From Digitraffic `trainCategory`; empty for categories the model doesn't cover
/// (cargo, shunting, test runs …) — the caller then skips the forecast.
inline QString categoryLabel(const QString &trainCategory)
{
    if (trainCategory == QLatin1String("Commuter"))
        return QStringLiteral("commuter");
    if (trainCategory == QLatin1String("Long-distance"))
        return QStringLiteral("long_distance");
    return {};
}

inline QString trainTypeLabel(const QString &trainCategory, const QString &trainType)
{
    if (trainCategory == QLatin1String("Commuter"))
        return QStringLiteral("commuter");
    for (const char *known : {"IC", "S", "PYO", "HDM"}) {
        if (trainType == QLatin1String(known))
            return trainType;
    }
    return QStringLiteral("other");
}

/// The local Finnish wall-clock time of a (UTC) Digitraffic timestamp.
inline QDateTime helsinkiTime(const QDateTime &instant)
{
    static const QTimeZone tz("Europe/Helsinki");
    return instant.toTimeZone(tz);
}

inline QString hourLabel(const QDateTime &instant)
{
    const int h = helsinkiTime(instant).time().hour();
    if (h < 6)
        return QStringLiteral("night");
    if (h < 9)
        return QStringLiteral("morning_peak");
    if (h < 15)
        return QStringLiteral("day");
    if (h < 19)
        return QStringLiteral("evening_peak");
    return QStringLiteral("evening");
}

inline QString daytypeLabel(const QDateTime &instant)
{
    return helsinkiTime(instant).date().dayOfWeek() >= 6 ? QStringLiteral("weekend")
                                                         : QStringLiteral("weekday");
}

inline QString seasonLabel(const QDateTime &instant)
{
    const int m = helsinkiTime(instant).date().month();
    if (m == 12 || m <= 2)
        return QStringLiteral("winter");
    if (m <= 5)
        return QStringLiteral("spring");
    if (m <= 8)
        return QStringLiteral("summer");
    return QStringLiteral("autumn");
}

/// `none` without a cause code, else its upper-cased main-category letter.
inline QString causeLabel(const QString &categoryCode)
{
    if (categoryCode.isEmpty())
        return QStringLiteral("none");
    return categoryCode.left(1).toUpper();
}

} // namespace delaybuckets
