// aGrUM implementation of DelayPredictor. Compiled as C++20 in the
// `trainsonmap_bayes` library only; nothing outside this file includes aGrUM.
#include "DelayPredictor.h"

#include "DelayBuckets.h"

#include <QFile>
#include <QHash>
#include <QLoggingCategory>

#include <agrum/BN/BayesNet.h>
#include <agrum/BN/inference/lazyPropagation.h>
#include <agrum/BN/io/BIFXML/BIFXMLBNReader.h>

#include <algorithm>
#include <array>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

Q_LOGGING_CATEGORY(lcDelay, "trainsonmap.delay")

namespace {

constexpr const char *TargetVar = "target_delay";

/// The fixed-label variables of the contract (DelayBuckets.h). `cause` is
/// checked separately: its letter labels are learned from the data.
struct VarSpec {
    const char *name;
    std::vector<std::string> labels;
};

const std::vector<VarSpec> &fixedVariables()
{
    static const std::vector<VarSpec> specs = {
        {"cur_delay", {"early", "d0_3", "d3_10", "d10_20", "d20p"}},
        {"target_delay", {"early", "d0_3", "d3_10", "d10_20", "d20p"}},
        {"ahead_min", {"m0_15", "m15_45", "m45_90", "m90_180", "m180p"}},
        {"category", {"commuter", "long_distance"}},
        {"train_type", {"commuter", "IC", "S", "PYO", "HDM", "other"}},
        {"hour", {"night", "morning_peak", "day", "evening_peak", "evening"}},
        {"daytype", {"weekday", "weekend"}},
        {"season", {"winter", "spring", "summer", "autumn"}},
    };
    return specs;
}

/// Same label set, any order: the posterior is reordered by name in predict().
bool sameLabelSet(std::vector<std::string> a, std::vector<std::string> b)
{
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    return a == b;
}

} // namespace

struct DelayPredictor::Impl {
    std::unique_ptr<gum::BayesNet<double>> bn;
    std::unique_ptr<gum::LazyPropagation<double>> engine;
    QHash<QString, std::string> causeLabels;              ///< learned letters (+ none/other)
    std::array<gum::Idx, delaybuckets::DelayBucketCount> targetIndex{}; ///< DelayLabels[i] -> network label index
    mutable QHash<QString, QList<double>> cache;          ///< bucketed-evidence key -> posterior
};

DelayPredictor::DelayPredictor() : d(std::make_unique<Impl>()) {}
DelayPredictor::~DelayPredictor() = default;

bool DelayPredictor::isCompiledIn() { return true; }

bool DelayPredictor::isAvailable() const { return d->engine != nullptr; }

bool DelayPredictor::loadFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("cannot open %1: %2").arg(path, f.errorString());
        return false;
    }
    return load(f.readAll(), error);
}

bool DelayPredictor::load(const QByteArray &bifxml, QString *error)
{
    d = std::make_unique<Impl>();
    auto fail = [error](const QString &why) {
        qCWarning(lcDelay) << "delay model rejected:" << why;
        if (error)
            *error = why;
        return false;
    };

    auto bn = std::make_unique<gum::BayesNet<double>>();
    try {
        std::istringstream in(bifxml.toStdString());
        gum::BIFXMLBNReader<double> reader(bn.get(), in);
        reader.proceed();
    } catch (const gum::Exception &e) {
        return fail(QString::fromStdString(e.errorContent()));
    }

    for (const VarSpec &spec : fixedVariables()) {
        try {
            const auto &var = bn->variableFromName(spec.name);
            if (!sameLabelSet(var.labels(), spec.labels))
                return fail(QStringLiteral("variable %1 has unexpected labels").arg(spec.name));
        } catch (const gum::NotFound &) {
            return fail(QStringLiteral("missing variable %1").arg(spec.name));
        }
    }

    QHash<QString, std::string> causeLabels;
    try {
        for (const std::string &l : bn->variableFromName("cause").labels())
            causeLabels.insert(QString::fromStdString(l), l);
    } catch (const gum::NotFound &) {
        return fail(QStringLiteral("missing variable cause"));
    }
    if (!causeLabels.contains(QStringLiteral("none")) || !causeLabels.contains(QStringLiteral("other")))
        return fail(QStringLiteral("cause needs the labels none and other"));

    const auto &target = bn->variableFromName(TargetVar);
    for (int i = 0; i < delaybuckets::DelayBucketCount; ++i)
        d->targetIndex[i] = target.index(delaybuckets::DelayLabels[i]);

    d->causeLabels = std::move(causeLabels);
    d->bn = std::move(bn);
    d->engine = std::make_unique<gum::LazyPropagation<double>>(d->bn.get());
    d->engine->addTarget(TargetVar);
    qCInfo(lcDelay) << "delay model loaded:" << d->bn->size() << "variables," << d->bn->sizeArcs() << "arcs";
    return true;
}

QList<double> DelayPredictor::predict(const DelayEvidence &ev) const
{
    if (!isAvailable())
        return {};
    const QString category = delaybuckets::categoryLabel(ev.trainCategory);
    if (category.isEmpty())
        return {};

    // (variable, label) pairs for everything known; unknowns are left out.
    std::vector<std::pair<const char *, std::string>> evidence;
    evidence.reserve(8);
    evidence.emplace_back("category", category.toStdString());
    evidence.emplace_back("train_type",
                          delaybuckets::trainTypeLabel(ev.trainCategory, ev.trainType).toStdString());
    if (ev.curDelayMinutes)
        evidence.emplace_back("cur_delay", delaybuckets::delayLabel(*ev.curDelayMinutes).toStdString());
    if (ev.aheadMinutes >= 0)
        evidence.emplace_back("ahead_min", delaybuckets::aheadLabel(ev.aheadMinutes).toStdString());
    if (ev.targetScheduled.isValid()) {
        evidence.emplace_back("hour", delaybuckets::hourLabel(ev.targetScheduled).toStdString());
        evidence.emplace_back("daytype", delaybuckets::daytypeLabel(ev.targetScheduled).toStdString());
        evidence.emplace_back("season", delaybuckets::seasonLabel(ev.targetScheduled).toStdString());
    }
    const QString cause = delaybuckets::causeLabel(ev.causeCode);
    evidence.emplace_back("cause", d->causeLabels.value(cause, d->causeLabels.value(QStringLiteral("other"))));

    QString key;
    for (const auto &[var, label] : evidence)
        key += QLatin1String(var) + u'=' + QString::fromStdString(label) + u';';
    if (const auto it = d->cache.constFind(key); it != d->cache.cend())
        return *it;

    QList<double> result;
    try {
        d->engine->eraseAllEvidence();
        for (const auto &[var, label] : evidence)
            d->engine->addEvidence(var, label);
        d->engine->makeInference();
        const gum::Tensor<double> &posterior = d->engine->posterior(TargetVar);
        gum::Instantiation inst(posterior);
        const gum::DiscreteVariable &var = posterior.variable(0);
        result.reserve(delaybuckets::DelayBucketCount);
        for (int i = 0; i < delaybuckets::DelayBucketCount; ++i) {
            inst.chgVal(var, d->targetIndex[i]);
            result.push_back(posterior.get(inst));
        }
    } catch (const gum::Exception &e) {
        // E.g. evidence the network gives zero probability: no forecast, not a crash.
        qCWarning(lcDelay) << "delay inference failed:" << QString::fromStdString(e.errorContent());
        return {};
    }

    // Distinct keys are few (bucketed inputs), but bound it anyway.
    if (d->cache.size() >= 4096)
        d->cache.clear();
    d->cache.insert(key, result);
    return result;
}
