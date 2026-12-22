#include <QtTest>

#include "auto_policy.h"

using namespace smartpet;

class AutoPolicyTest : public QObject
{
    Q_OBJECT
private slots:
    void lightUsesHysteresis();
    void motorTriggersOnTemperatureOrHumidity();
    void motorRequiresBothRecovered();
};

void AutoPolicyTest::lightUsesHysteresis()
{
    const Thresholds t;
    AutoDecision d = AutoPolicy::evaluate(false, false, 24.0, 50.0, t.lightOnBelowLux - 1.0, t);
    QVERIFY(d.lightOn);
    QVERIFY(d.lightChanged);
    QVERIFY(!d.motorChanged);

    // Between on and off thresholds the previous state is held.
    d = AutoPolicy::evaluate(true, false, 24.0, 50.0, (t.lightOnBelowLux + t.lightOffAboveLux) / 2.0, t);
    QVERIFY(d.lightOn);
    QVERIFY(!d.lightChanged);

    d = AutoPolicy::evaluate(false, false, 24.0, 50.0, (t.lightOnBelowLux + t.lightOffAboveLux) / 2.0, t);
    QVERIFY(!d.lightOn);
    QVERIFY(!d.lightChanged);

    d = AutoPolicy::evaluate(true, false, 24.0, 50.0, t.lightOffAboveLux, t);
    QVERIFY(!d.lightOn);
    QVERIFY(d.lightChanged);
}

void AutoPolicyTest::motorTriggersOnTemperatureOrHumidity()
{
    const Thresholds t;
    AutoDecision d = AutoPolicy::evaluate(false, false, t.tempHighC + 0.1, 40.0, 500.0, t);
    QVERIFY(d.motorOn);
    QVERIFY(d.motorChanged);

    d = AutoPolicy::evaluate(false, false, 24.0, t.humidityHighPct + 0.1, 500.0, t);
    QVERIFY(d.motorOn);
    QVERIFY(d.motorChanged);

    // Exactly at the high bound is not an exceedance.
    d = AutoPolicy::evaluate(false, false, t.tempHighC, t.humidityHighPct, 500.0, t);
    QVERIFY(!d.motorOn);
}

void AutoPolicyTest::motorRequiresBothRecovered()
{
    const Thresholds t;
    // Temperature has recovered, humidity has not: motor stays on.
    AutoDecision d = AutoPolicy::evaluate(false, true, t.tempHighC - t.tempHysteresisC - 0.1,
                                         t.humidityHighPct - 1.0, 500.0, t);
    QVERIFY(d.motorOn);
    QVERIFY(!d.motorChanged);

    // Inside the hysteresis band for temperature, even though humidity is low: still on.
    d = AutoPolicy::evaluate(false, true, t.tempHighC - t.tempHysteresisC + 0.1, 40.0, 500.0, t);
    QVERIFY(d.motorOn);
    QVERIFY(!d.motorChanged);

    // Both below their recovery bounds: motor turns off.
    d = AutoPolicy::evaluate(false, true, t.tempHighC - t.tempHysteresisC, t.humidityHighPct - t.humidityHysteresisPct, 500.0, t);
    QVERIFY(!d.motorOn);
    QVERIFY(d.motorChanged);

    // Off state stays off while values are below recovery but above high? Not possible; below high does not trigger.
    d = AutoPolicy::evaluate(false, false, t.tempHighC - 0.1, t.humidityHighPct - 0.1, 500.0, t);
    QVERIFY(!d.motorOn);
}

QTEST_APPLESS_MAIN(AutoPolicyTest)
#include "tst_auto_policy.moc"
