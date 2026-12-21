#pragma once

#include "Geometry.h"
#include "TileMap.h"

// A slime. It walks straight at the player when close enough, and gets knocked
// back when hit. It does not path around walls yet.
class Enemy {
public:
    static constexpr float kSize = 20.0f;
    static constexpr float kSpeed = 70.0f;           // px/s, much slower than the player
    static constexpr float kSightRange = 180.0f;     // px, centre to centre
    static constexpr int kMaxHealth = 3;
    static constexpr int kTouchDamage = 1;
    static constexpr float kHurtTime = 0.2f;         // seconds stunned and unhittable
    static constexpr float kKnockbackSpeed = 260.0f; // px/s, fades out over kHurtTime

    explicit Enemy(Vec2 center);

    void update(Rect target, const TileMap& map, float dt);

    // Knocks the enemy along `direction` (a unit vector). Ignored while still
    // hurt, which is what makes one swing count as one hit.
    void takeHit(int damage, Vec2 direction);

    Rect hitbox() const { return box_; }
    Vec2 center() const { return centerOf(box_); }
    int health() const { return health_; }
    bool isDead() const { return health_ <= 0; }
    bool isHurt() const { return hurtLeft_ > 0.0f; }

    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center(), alpha); }

private:
    Vec2 chaseVelocity(Rect target) const;

    Rect box_;
    Vec2 previousCenter_;
    int health_ = kMaxHealth;
    float hurtLeft_ = 0.0f;
    Vec2 knockback_;  // direction of the last hit
};
