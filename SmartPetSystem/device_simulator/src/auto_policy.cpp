#include "auto_policy.h"

namespace smartpet {

AutoDecision AutoPolicy::evaluate(bool currentLightOn, bool currentMotorOn,
                                  double temperatureC, double humidityPct, double lightLux,
                                  const Thresholds &t)
{
    AutoDecision decision;
    decision.lightOn = currentLightOn;
    decision.motorOn = currentMotorOn;

    if (!currentLightOn && lightLux < t.lightOnBelowLux)
        decision.lightOn = true;
    else if (currentLightOn && lightLux >= t.lightOffAboveLux)
        decision.lightOn = false;

    const bool motorTrigger = temperatureC > t.tempHighC || humidityPct > t.humidityHighPct;
    const bool motorRecovered = temperatureC <= t.tempHighC - t.tempHysteresisC
        && humidityPct <= t.humidityHighPct - t.humidityHysteresisPct;

    if (!currentMotorOn && motorTrigger)
        decision.motorOn = true;
    else if (currentMotorOn && motorRecovered)
        decision.motorOn = false;

    decision.lightChanged = decision.lightOn != currentLightOn;
    decision.motorChanged = decision.motorOn != currentMotorOn;
    return decision;
}

} // namespace smartpet
