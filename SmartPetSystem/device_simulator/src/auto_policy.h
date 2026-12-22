#pragma once

#include "protocol.h"

namespace smartpet {

struct AutoDecision
{
    bool lightOn = false;
    bool motorOn = false;
    bool lightChanged = false;
    bool motorChanged = false;
};

// Device-side automatic control with hysteresis. Turning a load on happens at the
// configured trigger; turning it off requires crossing the recovery bound.
class AutoPolicy
{
public:
    static AutoDecision evaluate(bool currentLightOn, bool currentMotorOn,
                                 double temperatureC, double humidityPct, double lightLux,
                                 const Thresholds &thresholds);
};

} // namespace smartpet
