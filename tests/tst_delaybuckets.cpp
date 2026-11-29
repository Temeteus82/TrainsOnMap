// Pins the delay-forecast discretisation (DelayBuckets.h). The trainer
// (scripts/train_delay_model.py) buckets its samples with the same table; if a
// boundary moves on only one side, the app sets evidence the network was never
// trained on and the forecasts silently skew. Runs on every build, including
// those without aGrUM.
#include "DelayBuckets.h"

#include <QTest>

using namespace delaybuckets;

class tst_DelayBuckets : public QObject
{
    Q_OBJECT

private slots:
    void delayBoundaries_data()
    {
        QTest::addColumn<int>("minutes");
        QTest::addColumn<QString>("label");
        QTest::newRow("early") << -1 << "early";
        QTest::newRow("zero") << 0 << "d0_3";
        QTest::newRow("2") << 2 << "d0_3";
        QTest::newRow("3") << 3 << "d3_10";
        QTest::newRow("9") << 9 << "d3_10";
        QTest::newRow("10") << 10 << "d10_20";
        QTest::newRow("19") << 19 << "d10_20";
        QTest::newRow("20") << 20 << "d20p";
        QTest::newRow("300") << 300 << "d20p";
    }
    void delayBoundaries()
    {
        QFETCH(int, minutes);
        QFETCH(QString, label);
        QCOMPARE(delayLabel(minutes), label);
        QCOMPARE(QString::fromLatin1(DelayLabels[delayIndex(minutes)]), label);
    }

    void aheadBoundaries()
    {
        QCOMPARE(aheadLabel(0), QStringLiteral("m0_15"));
        QCOMPARE(aheadLabel(14), QStringLiteral("m0_15"));
        QCOMPARE(aheadLabel(15), QStringLiteral("m15_45"));
        QCOMPARE(aheadLabel(45), QStringLiteral("m45_90"));
        QCOMPARE(aheadLabel(90), QStringLiteral("m90_180"));
        QCOMPARE(aheadLabel(179), QStringLiteral("m90_180"));
        QCOMPARE(aheadLabel(180), QStringLiteral("m180p"));
    }

    void categoryAndType()
    {
        QCOMPARE(categoryLabel("Commuter"), QStringLiteral("commuter"));
        QCOMPARE(categoryLabel("Long-distance"), QStringLiteral("long_distance"));
        QVERIFY(categoryLabel("Cargo").isEmpty());
        QCOMPARE(trainTypeLabel("Commuter", "HL"), QStringLiteral("commuter"));
        QCOMPARE(trainTypeLabel("Long-distance", "IC"), QStringLiteral("IC"));
        QCOMPARE(trainTypeLabel("Long-distance", "S"), QStringLiteral("S"));
        QCOMPARE(trainTypeLabel("Long-distance", "PYO"), QStringLiteral("PYO"));
        QCOMPARE(trainTypeLabel("Long-distance", "HDM"), QStringLiteral("HDM"));
        QCOMPARE(trainTypeLabel("Long-distance", "P"), QStringLiteral("other"));
    }

    void timeOfDayUsesHelsinkiTime()
    {
        // 05:30 UTC in winter is 07:30 in Helsinki (UTC+2): morning peak, not night.
        const QDateTime winter = QDateTime(QDate(2026, 1, 14), QTime(5, 30), QTimeZone::UTC);
        QCOMPARE(hourLabel(winter), QStringLiteral("morning_peak"));
        // 21:30 UTC on Friday 2026-07-24 is 00:30 Saturday in Helsinki (UTC+3).
        const QDateTime summer = QDateTime(QDate(2026, 7, 24), QTime(21, 30), QTimeZone::UTC);
        QCOMPARE(hourLabel(summer), QStringLiteral("night"));
        QCOMPARE(daytypeLabel(summer), QStringLiteral("weekend"));
        QCOMPARE(daytypeLabel(winter), QStringLiteral("weekday"));
    }

    void seasons()
    {
        auto at = [](int month) {
            return QDateTime(QDate(2026, month, 15), QTime(12, 0), QTimeZone::UTC);
        };
        QCOMPARE(seasonLabel(at(12)), QStringLiteral("winter"));
        QCOMPARE(seasonLabel(at(2)), QStringLiteral("winter"));
        QCOMPARE(seasonLabel(at(3)), QStringLiteral("spring"));
        QCOMPARE(seasonLabel(at(6)), QStringLiteral("summer"));
        QCOMPARE(seasonLabel(at(9)), QStringLiteral("autumn"));
        QCOMPARE(seasonLabel(at(11)), QStringLiteral("autumn"));
    }

    void cause()
    {
        QCOMPARE(causeLabel(QString()), QStringLiteral("none"));
        QCOMPARE(causeLabel("E"), QStringLiteral("E"));
        QCOMPARE(causeLabel("e1"), QStringLiteral("E"));
    }
};

QTEST_GUILESS_MAIN(tst_DelayBuckets)
#include "tst_delaybuckets.moc"
