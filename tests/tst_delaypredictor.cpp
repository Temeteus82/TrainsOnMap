// DelayPredictor against tests/data/delay_fixture.bifxml, a hand-written network
// whose only informative arc is cur_delay -> target_delay, so every posterior
// here is known in closed form. Built only with TRAINSONMAP_WITH_AGRUM=ON.
#include "DelayPredictor.h"
#include "TrainDetailsService.h"

#include <QFile>
#include <QTest>
#include <QTimeZone>

namespace {

// The fixture's CPTs (rows: cur_delay; columns: target_delay, DelayLabels order).
constexpr double CurPrior[5] = {0.1, 0.5, 0.2, 0.1, 0.1};
constexpr double Cpt[5][5] = {{.6, .3, .05, .03, .02},
                              {.1, .7, .15, .03, .02},
                              {.02, .2, .6, .13, .05},
                              {.01, .04, .2, .55, .2},
                              {0, .01, .04, .15, .8}};

QByteArray fixture()
{
    QFile f(QStringLiteral(DELAY_FIXTURE));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("cannot open %s", DELAY_FIXTURE);
    return f.readAll();
}

DelayEvidence longDistance()
{
    DelayEvidence ev;
    ev.trainCategory = QStringLiteral("Long-distance");
    ev.trainType = QStringLiteral("IC");
    ev.aheadMinutes = 30;
    ev.targetScheduled = QDateTime(QDate(2026, 11, 20), QTime(10, 0), QTimeZone::UTC);
    return ev;
}

void compareDistribution(const QList<double> &got, const double (&want)[5])
{
    QCOMPARE(got.size(), 5);
    for (int i = 0; i < 5; ++i) {
        if (qAbs(got[i] - want[i]) > 1e-9)
            QFAIL(qPrintable(QStringLiteral("bucket %1: got %2, want %3").arg(i).arg(got[i]).arg(want[i])));
    }
}

} // namespace

class tst_DelayPredictor : public QObject
{
    Q_OBJECT

private slots:
    void loadsTheFixture()
    {
        QVERIFY(DelayPredictor::isCompiledIn());
        DelayPredictor p;
        QVERIFY(!p.isAvailable());
        QString error;
        QVERIFY2(p.load(fixture(), &error), qPrintable(error));
        QVERIFY(p.isAvailable());
    }

    void observedCurrentDelayGivesTheCptRow()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        for (int row = 0; row < 5; ++row) {
            static constexpr int minutesFor[5] = {-2, 1, 5, 12, 40};
            DelayEvidence ev = longDistance();
            ev.curDelayMinutes = minutesFor[row];
            compareDistribution(p.predict(ev), Cpt[row]);
        }
    }

    void unknownCurrentDelayIsMarginalised()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        double want[5] = {};
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 5; ++c)
                want[c] += CurPrior[r] * Cpt[r][c];
        compareDistribution(p.predict(longDistance()), want);
    }

    void cachedAnswerMatchesFresh()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        DelayEvidence ev = longDistance();
        ev.curDelayMinutes = 5;
        const QList<double> first = p.predict(ev);
        ev.curDelayMinutes = 7;   // same bucket -> cache hit
        QCOMPARE(p.predict(ev), first);
    }

    void uncoveredCategoryGivesNoForecast()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        DelayEvidence ev = longDistance();
        ev.trainCategory = QStringLiteral("Cargo");
        QVERIFY(p.predict(ev).isEmpty());
    }

    void unknownCauseLetterFallsBackToOther()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        DelayEvidence ev = longDistance();
        ev.curDelayMinutes = 1;
        ev.causeCode = QStringLiteral("Q7");   // not a label of the fixture's cause
        compareDistribution(p.predict(ev), Cpt[1]);
    }

    void rejectsAModelOffContract()
    {
        DelayPredictor p;
        QByteArray wrong = fixture();
        wrong.replace("<OUTCOME>m180p</OUTCOME>", "<OUTCOME>m240p</OUTCOME>");
        QString error;
        QVERIFY(!p.load(wrong, &error));
        QVERIFY2(error.contains(QLatin1String("ahead_min")), qPrintable(error));
        QVERIFY(!p.isAvailable());
        QVERIFY(p.predict(longDistance()).isEmpty());
    }

    // TrainDetailsService::applyForecasts: which stops get a forecast, and that
    // the current delay comes from the last point with an actual time.
    void serviceForecastsOnlyUpcomingBookedStops()
    {
        DelayPredictor p;
        QVERIFY(p.load(fixture()));
        const QDateTime t0(QDate(2026, 11, 20), QTime(8, 0), QTimeZone::UTC);
        auto stop = [&](const char *code, int minutes, bool booked) {
            TimetableStop s;
            s.stationShortCode = QString::fromLatin1(code);
            s.stopping = booked;
            s.scheduledArrivalUtc = t0.addSecs(minutes * 60);
            s.scheduledDepartureUtc = t0.addSecs(minutes * 60 + 60);
            return s;
        };
        QVector<TimetableStop> stops = {stop("HKI", 0, true), stop("PSL", 5, true),
                                        stop("XYZ", 20, false), stop("TPE", 90, true),
                                        stop("JY", 150, true)};
        stops[0].sawActual = stops[0].departed = true;
        stops[1].sawActual = stops[1].departed = true;
        stops[1].delayMinutes = 12;     // -> d10_20
        stops[4].cancelled = true;

        TrainDetailsService::applyForecasts(stops, p, QStringLiteral("Long-distance"), QStringLiteral("IC"));
        QVERIFY(stops[0].delayForecast.isEmpty());   // passed
        QVERIFY(stops[1].delayForecast.isEmpty());   // current
        QVERIFY(stops[2].delayForecast.isEmpty());   // not a booked stop
        compareDistribution(stops[3].delayForecast, Cpt[3]);
        QVERIFY(stops[4].delayForecast.isEmpty());   // cancelled

        // Before departure the current delay is unknown: the marginal.
        for (TimetableStop &s : stops)
            s.sawActual = s.departed = false;
        TrainDetailsService::applyForecasts(stops, p, QStringLiteral("Long-distance"), QStringLiteral("IC"));
        QVERIFY(stops[0].delayForecast.isEmpty() == false);
        double want[5] = {};
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 5; ++c)
                want[c] += CurPrior[r] * Cpt[r][c];
        compareDistribution(stops[3].delayForecast, want);

        // No model: every forecast cleared.
        DelayPredictor none;
        TrainDetailsService::applyForecasts(stops, none, QStringLiteral("Long-distance"), QStringLiteral("IC"));
        for (const TimetableStop &s : stops)
            QVERIFY(s.delayForecast.isEmpty());
    }

    // The committed, trained network (scripts/train_delay_model.py) must pass the
    // same contract check the app applies, and give a proper distribution.
    void shippedModelLoads()
    {
        QFile f(QStringLiteral(SHIPPED_MODEL));
        if (!f.exists())
            QSKIP("resources/models/delay.bifxml not trained yet");
        DelayPredictor p;
        QString error;
        QVERIFY2(p.loadFile(f.fileName(), &error), qPrintable(error));
        DelayEvidence ev = longDistance();
        ev.curDelayMinutes = 4;
        ev.causeCode = QStringLiteral("T1");
        const QList<double> dist = p.predict(ev);
        QCOMPARE(dist.size(), 5);
        double sum = 0;
        for (double x : dist) {
            QVERIFY(x >= 0.0);
            sum += x;
        }
        QVERIFY(qAbs(sum - 1.0) < 1e-6);
        // Missing evidence works on the real network too.
        QCOMPARE(p.predict(longDistance()).size(), 5);
    }

    void rejectsGarbage()
    {
        DelayPredictor p;
        QVERIFY(!p.load("not xml at all"));
        QVERIFY(!p.isAvailable());
    }
};

QTEST_GUILESS_MAIN(tst_DelayPredictor)
#include "tst_delaypredictor.moc"
