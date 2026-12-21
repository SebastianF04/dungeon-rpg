#pragma once

// Health and damage are counted in half hearts, so upgrades can be small steps.
inline constexpr int kHealthPerHeart = 2;

// Numbers that upgrades change.
struct Stats {
    int maxHealth;
    int damage;  // health taken by one hit
};

inline constexpr Stats kPlayerBase{.maxHealth = 14, .damage = 2};
inline constexpr Stats kEnemyBase{.maxHealth = 7, .damage = 2};

enum class Upgrade { Health, Damage };

// The upgrades picked so far. Every pick makes both sides stronger in the same
// way, so it changes how a fight plays rather than just making it easier.
//
// Careful when tuning: what matters is hits to kill, which is health / damage
// rounded up. If slimes gained only 2 health per pick, picking damage and then
// health would leave them at three hits (7 / 3 and 9 / 3), so that health would
// be free. testEveryPickCutsBothWays checks every path.
class Upgrades {
public:
    // A copy with one more pick, so the menu can show a choice before it is made.
    Upgrades with(Upgrade pick) const {
        Upgrades result = *this;
        ++(pick == Upgrade::Health ? result.health_ : result.damage_);
        return result;
    }

    Stats player() const {
        return {kPlayerBase.maxHealth + 6 * health_, kPlayerBase.damage + damage_};
    }
    Stats enemy() const { return {kEnemyBase.maxHealth + 3 * health_, kEnemyBase.damage + damage_}; }

private:
    int health_ = 0;
    int damage_ = 0;
};
