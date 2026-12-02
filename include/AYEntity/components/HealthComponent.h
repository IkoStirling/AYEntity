#pragma once
// AYHealth.h - health component

#include <AYCore.h>
#include <AYEntity/IEntity.h>

#include <algorithm>
#include <functional>

namespace ayt::entity
{

#define AY_CURRENT_CLASS HealthComponent
class HealthComponent : public IComponent {
public:
    const char* getName() const override { return "Health"; }

    HealthComponent()
    {
        currentHp = 100;
        maxHp     = 100;
    }

    AY_PROPERTY(Int32, currentHp, kAttrSerializeNetReplicate)
    AY_PROPERTY(Int32, maxHp, kAttrSerialize)

    void onStart() override
    {
        if (currentHp <= 0) {
            setHp(maxHp);
        }
    }

    Int32 getHp() const { return currentHp; }
    Int32 getMaxHp() const { return maxHp; }
    float getHpPercent() const
    {
        return (maxHp > 0)
            ? static_cast<float>(std::clamp(currentHp, 0, maxHp)) / static_cast<float>(maxHp)
            : 0.0f;
    }

    void setHp(Int32 hp) { updateHp(hp); }
    void setMaxHp(Int32 hpMax)
    {
        maxHp = std::max(1, hpMax);
        updateHp(currentHp);
    }

    bool isDead() const { return currentHp <= 0; }
    bool isFull() const { return currentHp >= maxHp; }

    void heal(Int32 amount)
    {
        if (amount > 0) {
            updateHp(static_cast<Int64>(currentHp) + amount);
        }
    }

    void damage(Int32 amount)
    {
        if (amount > 0) {
            updateHp(static_cast<Int64>(currentHp) - amount);
        }
    }

    void healPercent(float percent)
    {
        if (percent > 0.0f)
            heal(static_cast<Int32>(maxHp * static_cast<double>(std::min(1.0f, percent))));
    }

    void damagePercent(float percent)
    {
        if (percent > 0.0f)
            damage(static_cast<Int32>(maxHp * static_cast<double>(std::min(1.0f, percent))));
    }

    void restore() { setHp(maxHp); }
    void kill() { setHp(0); }

    /// Fires after a mutation method changes currentHp.
    std::function<void(HealthComponent*, Int32 oldHp, Int32 newHp)> onHpChanged;
    /// Fires once when a mutation changes positive HP to zero.
    std::function<void(HealthComponent*)> onDeath;

private:
    void updateHp(Int64 requested)
    {
        const Int32 oldHp = currentHp;
        const auto newHp = static_cast<Int32>(std::clamp<Int64>(requested, 0, std::max(0, maxHp)));
        if (oldHp == newHp) return;
        currentHp = newHp;
        if (onHpChanged) onHpChanged(this, oldHp, newHp);
        if (oldHp > 0 && newHp == 0 && onDeath) onDeath(this);
    }
};
#undef AY_CURRENT_CLASS

} // namespace ayt::entity
