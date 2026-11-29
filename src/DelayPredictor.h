#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

#include <memory>
#include <optional>

/// What is known about one (train, upcoming stop) pair when asking for a
/// forecast. Raw Digitraffic values; DelayPredictor buckets them through
/// DelayBuckets.h. Any field left at its "unknown" value is simply not set as
/// evidence, and the network marginalises over it.
struct DelayEvidence {
    std::optional<int> curDelayMinutes;  ///< delay at the last stop with an actual time
    int aheadMinutes = -1;               ///< scheduled minutes from that stop to the target; <0 unknown
    QString trainCategory;               ///< Digitraffic `trainCategory` ("Commuter", "Long-distance", …)
    QString trainType;                   ///< Digitraffic `trainType` ("IC", "S", …)
    QDateTime targetScheduled;           ///< scheduled time at the target stop; invalid = unknown
    QString causeCode;                   ///< latest cause `categoryCode` so far, empty = none
};

/// Per-stop delay forecast from a Bayesian network learned offline
/// (scripts/train_delay_model.py) and evaluated with aGrUM's LazyPropagation.
///
/// This header is deliberately plain C++17 + QtCore: the aGrUM implementation
/// (DelayPredictor.cpp, C++20) lives in the separate `trainsonmap_bayes`
/// library, so aGrUM's headers never reach the rest of the app. Built without
/// aGrUM (TRAINSONMAP_WITH_AGRUM=OFF), DelayPredictorStub.cpp provides the same
/// class, permanently unavailable.
///
/// Not thread-safe: the inference engine is reused across calls. It lives on the
/// GUI thread with TrainDetailsService.
class DelayPredictor
{
public:
    DelayPredictor();
    ~DelayPredictor();
    DelayPredictor(const DelayPredictor &) = delete;
    DelayPredictor &operator=(const DelayPredictor &) = delete;

    /// False when the app was built without aGrUM.
    static bool isCompiledIn();

    /// Parses a BIFXML network and validates it against the variable contract
    /// in DelayBuckets.h. On failure the predictor stays (or becomes)
    /// unavailable and `error`, if given, says why.
    bool load(const QByteArray &bifxml, QString *error = nullptr);
    /// load() from a file or Qt resource path (e.g. ":/models/delay.bifxml").
    bool loadFile(const QString &path, QString *error = nullptr);

    bool isAvailable() const;

    /// Posterior of `target_delay` in DelayBuckets.h's DelayLabels order (sums to
    /// 1), or an empty list when unavailable or the train category isn't
    /// covered by the model (cargo, …). Cached on the bucketed evidence.
    QList<double> predict(const DelayEvidence &evidence) const;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
