// DelayPredictor for builds without aGrUM (TRAINSONMAP_WITH_AGRUM=OFF): the
// same API, never available, so callers need no #ifdefs.
#include "DelayPredictor.h"

#include <QCoreApplication>

struct DelayPredictor::Impl {};

DelayPredictor::DelayPredictor() = default;
DelayPredictor::~DelayPredictor() = default;

bool DelayPredictor::isCompiledIn() { return false; }

bool DelayPredictor::load(const QByteArray &, QString *error)
{
    if (error)
        *error = QStringLiteral("built without aGrUM (TRAINSONMAP_WITH_AGRUM=OFF)");
    return false;
}

bool DelayPredictor::loadFile(const QString &, QString *error) { return load({}, error); }

bool DelayPredictor::isAvailable() const { return false; }

QList<double> DelayPredictor::predict(const DelayEvidence &) const { return {}; }
