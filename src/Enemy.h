#pragma once

#include "Geometry.h"
#include "Stats.h"
#include "TileMap.h"

#include <optional>

// A slime. Every slime walks straight at the player when close enough, hurts by
// touch and gets knocked back when hit. A sword slime also stops within reach
// and swings. Neither paths around walls yet.
class Enemy {
public:
    static constexpr float kSize = 20.0f;
    static constexpr float kSpeed = 70.0f;           // px/s, much slower than the player
    static constexpr float kSightRange = 180.0f;     // px, centre to centre
    static constexpr float kHurtTime = 0.2f;         // seconds stunned and unhittable
    static constexpr float kKnockbackSpeed = 260.0f; // px/s, fades out over kHurtTime

    // Sword slimes only. The attack is wind-up, swing, recover: the first is the
    // player's warning, the last is the player's opening.
    static constexpr float kAttackRange = 40.0f;  // px, centre to centre
    static constexpr float kWindUpTime = 0.45f;
    static constexpr float kSwingTime = 0.15f;
    static constexpr float kRecoverTime = 0.6f;
    static constexpr float kSwordOffset = 22.0f;  // hitbox: a square this far in front
    static constexpr float kSwordSize = 28.0f;

    explicit Enemy(Vec2 center, EnemyKind kind = EnemyKind::Slime, Stats stats = kEnemyBase);

    void update(Rect target, const TileMap& map, float dt);

    // Knocks the enemy along `direction` (a unit vector) and cancels any attack.
    // Ignored while still hurt, which is what makes one swing count as one hit.
    void takeHit(int damage, Vec2 direction);

    // Moves it aside without affecting what it is doing. Walls still stop it.
    void push(Vec2 delta, const TileMap& map);

    EnemyKind kind() const { return kind_; }
    Rect hitbox() const { return box_; }
    Vec2 center() const { return centerOf(box_); }
    Vec2 aim() const { return aim_; }  // unit vector; fixed once an attack starts
    int health() const { return health_; }
    int maxHealth() const { return stats_.maxHealth; }
    int damage() const { return stats_.damage; }  // by touch or by sword
    bool isDead() const { return health_ <= 0; }
    bool isHurt() const { return state_ == State::Hurt; }
    bool isWindingUp() const { return state_ == State::WindUp; }
    bool isSwinging() const { return state_ == State::Swing; }
    float swingProgress() const { return 1.0f - stateLeft_ / kSwingTime; }  // 0..1, for drawing
    std::optional<Rect> swordHitbox() const;  // empty unless swinging

    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center(), alpha); }

private:
    // Chase lasts until something happens; every other state runs on a timer.
    enum class State { Chase, WindUp, Swing, Recover, Hurt };

    void enter(State state, float seconds);
    void enterNextState();
    Vec2 chase(Rect target);  // returns the velocity, or starts an attack

    EnemyKind kind_;
    Stats stats_;
    Rect box_;
    Vec2 previousCenter_;
    int health_;
    State state_ = State::Chase;
    float stateLeft_ = 0.0f;  // seconds left in a timed state
    Vec2 aim_{0.0f, 1.0f};
    Vec2 knockback_;          // direction of the last hit
};
