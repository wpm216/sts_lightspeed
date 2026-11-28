#ifndef STS_LIGHTSPEED_POWERCAP_H
#define STS_LIGHTSPEED_POWERCAP_H

namespace sts {

    // StrengthPower, DexterityPower and FocusPower clamp their amount to
    // [-999, 999] whenever it changes (stackPower / reducePower). Without the
    // clamp, Limit Break played every turn doubles Strength until the int
    // overflows and goes hugely negative.
    constexpr int POWER_AMOUNT_CAP = 999;

    constexpr int capPowerAmount(int amount) {
        return amount > POWER_AMOUNT_CAP ? POWER_AMOUNT_CAP
             : amount < -POWER_AMOUNT_CAP ? -POWER_AMOUNT_CAP
             : amount;
    }

}

#endif //STS_LIGHTSPEED_POWERCAP_H
