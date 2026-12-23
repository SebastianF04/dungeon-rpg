#pragma once

#include "Geometry.h"
#include "Stats.h"
#include "TileMap.h"

#include <cstddef>
#include <optional>
#include <vector>

// A slime. Every slime chases a player it has seen, finding its way around walls and
// water, until it has not seen them for a while. It hurts by touch and gets knocked
// back when hit. All but the plain slime also have an attack of their own:
//   sword slime  swings at a player within reach
//   charger      dashes in a straight line, and hurts by touch on the way
//   spitter      spits a slow shot at a player it can see, and backs away while it rests
class Enemy {
public:
    static constexpr float kSize = 20.0f;
    static constexpr float kSpeed = 70.0f;           // px/s, much slower than the player
    static constexpr float kSightRange = 180.0f;     // px, centre to centre
    static constexpr float kMemoryTime = 5.0f;       // seconds it chases after losing sight
    static constexpr float kHearRange = 80.0f;       // px, through walls, only while chasing
    static constexpr float kHurtTime = 0.2f;         // seconds stunned and unhittable
    static constexpr float kKnockbackSpeed = 260.0f; // px/s, fades out over kHurtTime

    // An attack is a wind-up, the attack itself and a rest: the first is the player's
    // warning, the last is the player's opening. The aim is fixed from the start.
    struct Attack {
        float range;   // px, centre to centre: how close the player must be
        float windUp;  // seconds, like the next two
        float time;
        float rest;
    };
    static constexpr Attack kSwing{.range = 40.0f, .windUp = 0.45f, .time = 0.15f, .rest = 0.6f};
    static constexpr Attack kDash{.range = 130.0f, .windUp = 0.7f, .time = 0.45f, .rest = 1.0f};
    // No time of its own: it lasts a single step, in which World adds the shot.
    static constexpr Attack kSpit{.range = 160.0f, .windUp = 0.6f, .time = 0.0f, .rest = 1.2f};

    static constexpr float kSwordOffset = 22.0f;  // hitbox: a square this far in front
    static constexpr float kSwordSize = 28.0f;
    static constexpr float kDashSpeed = 380.0f;   // px/s, twice as fast as the player
    static constexpr float kDashTouch = 12.0f;    // px, the part of it that hurts then
    static constexpr float kKeepAway = 100.0f;    // px, a resting spitter wants to be this far off
    static constexpr float kMouthOffset = 15.0f;  // a shot starts this far in front

    explicit Enemy(Vec2 center, EnemyKind kind = EnemyKind::Slime, Stats stats = kEnemyBase);

    void update(Rect target, const TileMap& map, float dt);

    // Knocks the enemy along `direction` (a unit vector), cancels any attack and
    // gives the player away if it had not noticed them.
    // Ignored while still hurt, which is what makes one swing count as one hit, and
    // during a dash. Otherwise a player could stand in a corridor and stop every dash by
    // tapping attack.
    void takeHit(int damage, Vec2 direction);

    // Moves it aside without affecting what it is doing. Walls still stop it.
    void push(Vec2 delta, const TileMap& map);

    EnemyKind kind() const { return kind_; }
    Rect hitbox() const { return box_; }
    // What hurts by touch: the whole body, but only the middle of a charger that dashes or
    // rests from it. In a corridor two tiles wide there would not always be room to step
    // aside for all of it, and it may stop right beside a player who has just done so.
    Rect touchBox() const;
    Vec2 center() const { return centerOf(box_); }
    Vec2 aim() const { return aim_; }  // unit vector; fixed once an attack starts
    int health() const { return health_; }
    int maxHealth() const { return stats_.maxHealth; }
    int damage() const { return stats_.damage; }  // by touch, by sword or by shot
    bool isDead() const { return health_ <= 0; }
    // Standing still because it has not seen the player, or not for a while.
    bool isIdle() const { return state_ == State::Chase && memoryLeft_ == 0.0f; }
    bool isHurt() const { return state_ == State::Hurt; }
    bool isWindingUp() const { return state_ == State::WindUp; }
    bool isSwinging() const { return isAttacking(EnemyKind::SwordSlime); }
    bool isDashing() const { return isAttacking(EnemyKind::Charger); }
    bool isSpitting() const { return isAttacking(EnemyKind::Spitter); }  // for one step
    bool changedState() const { return state_ != previousState_; }  // in the last step
    std::optional<Rect> swordHitbox() const;  // empty unless swinging

    // 0..1, for drawing.
    float windUpProgress() const { return 1.0f - stateLeft_ / attack_.windUp; }
    float swingProgress() const { return 1.0f - stateLeft_ / kSwing.time; }

    // For the debug overlay. The path is what is left of the route it follows: empty
    // when it walks straight at the player or is not chasing.
    std::vector<Vec2> path() const;
    const char* stateName() const;

    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center(), alpha); }

private:
    // Chase lasts until something happens; every other state runs on a timer. Without
    // a memory of the player, Chase is standing still and looking out for them.
    enum class State { Chase, WindUp, Attack, Recover, Hurt };

    static Attack attackOf(EnemyKind kind);  // all zero for a plain slime, which has none

    bool isAttacking(EnemyKind kind) const { return state_ == State::Attack && kind_ == kind; }
    void enter(State state, float seconds);
    void enterNextState();
    void lookForPlayer(Vec2 player, const TileMap& map, float dt);
    // Returns the velocity, or starts an attack.
    Vec2 chase(Rect target, const TileMap& map);
    bool canAttack(Vec2 player, const TileMap& map) const;
    void dash(const TileMap& map, float dt);
    void backAway(Vec2 player, const TileMap& map, float dt);
    Vec2 directionTo(Vec2 point) const;  // unit vector, or zero when already there
    // Where to walk to get to `goal`. Its own centre if there is no way.
    Vec2 nextPoint(Vec2 goal, const TileMap& map);

    EnemyKind kind_;
    Attack attack_;
    Stats stats_;
    Rect box_;
    Vec2 previousCenter_;
    int health_;
    State state_ = State::Chase;
    State previousState_ = State::Chase;
    float stateLeft_ = 0.0f;  // seconds left in a timed state
    Vec2 aim_{0.0f, 1.0f};
    Vec2 knockback_;          // direction of the last hit
    bool seesPlayer_ = false;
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
