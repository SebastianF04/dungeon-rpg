#pragma once

#include "Geometry.h"
#include "Stats.h"
#include "TileMap.h"

#include <cstddef>
#include <optional>
#include <vector>

// A slime. Every slime chases a player it has seen, finding its way around walls and
// water, until it has not seen them for a while. It hurts by touch and gets knocked
// back when hit. A sword slime also stops within reach and swings.
class Enemy {
public:
    static constexpr float kSize = 20.0f;
    static constexpr float kSpeed = 70.0f;           // px/s, much slower than the player
    static constexpr float kSightRange = 180.0f;     // px, centre to centre
    static constexpr float kMemoryTime = 5.0f;       // seconds it chases after losing sight
    static constexpr float kHearRange = 80.0f;       // px, through walls, only while chasing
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

    // Knocks the enemy along `direction` (a unit vector), cancels any attack and
    // gives the player away if it had not noticed them.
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
    // Standing still because it has not seen the player, or not for a while.
    bool isIdle() const { return state_ == State::Chase && memoryLeft_ == 0.0f; }
    bool isHurt() const { return state_ == State::Hurt; }
    bool isWindingUp() const { return state_ == State::WindUp; }
    bool isSwinging() const { return state_ == State::Swing; }
    float swingProgress() const { return 1.0f - stateLeft_ / kSwingTime; }  // 0..1, for drawing
    std::optional<Rect> swordHitbox() const;  // empty unless swinging

    // For the debug overlay. The path is what is left of the route it follows: empty
    // when it walks straight at the player or is not chasing.
    std::vector<Vec2> path() const;
    const char* stateName() const;

    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center(), alpha); }

private:
    // Chase lasts until something happens; every other state runs on a timer. Without
    // a memory of the player, Chase is standing still and looking out for them.
    enum class State { Chase, WindUp, Swing, Recover, Hurt };

    void enter(State state, float seconds);
    void enterNextState();
    void lookForPlayer(Vec2 player, const TileMap& map, float dt);
    // Returns the velocity, or starts an attack.
    Vec2 chase(Rect target, const TileMap& map);
    Vec2 directionTo(Vec2 point) const;  // unit vector, or zero when already there
    // Where to walk to get to `goal`. Its own centre if there is no way.
    Vec2 nextPoint(Vec2 goal, const TileMap& map);

    EnemyKind kind_;
    Stats stats_;
    Rect box_;
    Vec2 previousCenter_;
    int health_;
    State state_ = State::Chase;
    float stateLeft_ = 0.0f;  // seconds left in a timed state
    Vec2 aim_{0.0f, 1.0f};
    Vec2 knockback_;          // direction of the last hit
    float memoryLeft_ = 0.0f; // seconds until it forgets the player

    // The last search and the two tiles it was between. The whole route is kept, also
    // the points it has skipped: after a push to the side they can be the only ones it
    // can walk straight to.
    std::vector<Vec2> route_;
    TilePos routeFrom_{-1, -1};  // no tile at first, so the first search always runs
    TilePos routeTo_{-1, -1};
    std::size_t routeStep_ = 0;  // the point of the route it is walking to
    bool followsRoute_ = false;  // false while it walks straight or stands still
};
