#pragma once

#include "Geometry.h"
#include "Stats.h"
#include "TileMap.h"

#include <optional>

// What the player is asking for this step. Game fills it from the keyboard and
// tests fill it by hand, so Player never needs to know about raylib.
struct PlayerInput {
    Vec2 move;            // each axis -1..1
    bool attack = false;  // pressed, not held
};

class Player {
public:
    static constexpr float kSize = 22.0f;           // hitbox, smaller than a tile
    static constexpr float kMaxSpeed = 190.0f;      // px/s
    static constexpr float kAcceleration = 1600.0f; // px/s^2, also used to stop

    static constexpr float kSwingTime = 0.15f;       // seconds the sword can hit
    static constexpr float kAttackInterval = 0.35f;  // from one swing to the next
    // The sword's hitbox is a square centred this far in front of the player.
    // It ends 25 px past the body, less than a tile, so it can't reach through a
    // straight wall. It can reach past two solid tiles that only touch at a corner;
    // avoid that shape in maps, or add a wall check to World::applySwordHits.
    static constexpr float kSwordOffset = 22.0f;
    static constexpr float kSwordSize = 28.0f;

    static constexpr float kHurtTime = 1.0f;         // seconds unhittable after a hit
    static constexpr float kKnockbackSpeed = 320.0f; // px/s, steering then cancels it

    explicit Player(Vec2 center, Stats stats = kPlayerBase);

    void update(const PlayerInput& input, const TileMap& map, float dt);

    // Pushes the player along `direction` (a unit vector, or zero for no push).
    // Ignored while still hurt, so standing in a slime hurts once a second.
    void takeHit(int damage, Vec2 direction);

    int health() const { return health_; }
    int maxHealth() const { return stats_.maxHealth; }
    int damage() const { return stats_.damage; }
    bool isDead() const { return health_ <= 0; }
    bool isHurt() const { return hurtLeft_ > 0.0f; }
    float hurtLeft() const { return hurtLeft_; }  // seconds, for blinking

    Rect hitbox() const { return box_; }
    Vec2 center() const { return centerOf(box_); }
    Vec2 velocity() const { return velocity_; }
    Vec2 facing() const { return facing_; }  // unit vector, never zero

    bool isSwinging() const { return swingLeft_ > 0.0f; }
    float swingProgress() const { return 1.0f - swingLeft_ / kSwingTime; }  // 0..1, for drawing
    std::optional<Rect> swordHitbox() const;  // empty unless swinging

    // Centre blended between the last two steps, for drawing. alpha is 0..1.
    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center(), alpha); }

private:
    Stats stats_;
    Rect box_;
    Vec2 previousCenter_;
    Vec2 velocity_;
    Vec2 facing_{0.0f, 1.0f};
    int health_;
    float hurtLeft_ = 0.0f;
    float swingLeft_ = 0.0f;     // seconds until the sword stops hitting
    float cooldownLeft_ = 0.0f;  // seconds until the next swing is allowed
};
