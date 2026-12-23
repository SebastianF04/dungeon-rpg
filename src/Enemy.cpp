#include "Enemy.h"

#include "Collision.h"
#include "Navigation.h"

#include <algorithm>

Enemy::Enemy(Vec2 center, EnemyKind kind, Stats stats)
    : kind_(kind),
      attack_(attackOf(kind)),
      stats_(stats),
      box_(squareAt(center, kSize)),
      previousCenter_(center),
      health_(stats.maxHealth) {}

Enemy::Attack Enemy::attackOf(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Slime: break;
        case EnemyKind::SwordSlime: return kSwing;
        case EnemyKind::Charger: return kDash;
        case EnemyKind::Spitter: return kSpit;
    }
    return {};
}

void Enemy::update(Rect target, const TileMap& map, float dt) {
    previousCenter_ = this->center();
    previousState_ = state_;
    lookForPlayer(centerOf(target), map, dt);

    if (state_ == State::Chase) {
        box_ = moveAndCollide(box_, chase(target, map) * dt, map).box;
        return;
    }

    if (state_ == State::Hurt) {
        const float speed = kKnockbackSpeed * stateLeft_ / kHurtTime;
        box_ = moveAndCollide(box_, knockback_ * (speed * dt), map).box;
    }
    if (isDashing()) dash(map, dt);
    if (state_ == State::Recover && kind_ == EnemyKind::Spitter) {
        backAway(centerOf(target), map, dt);
    }
    stateLeft_ = std::max(0.0f, stateLeft_ - dt);
    if (stateLeft_ == 0.0f) enterNextState();
}

// Runs in every state, so a long attack does not make it forget a player in plain sight.
void Enemy::lookForPlayer(Vec2 player, const TileMap& map, float dt) {
    const float distance = length(player - center());
    seesPlayer_ = distance <= kSightRange && canSee(map, center(), player);
    // Without this it would give up on a player who keeps circling the same pillar.
    const bool hears = memoryLeft_ > 0.0f && distance <= kHearRange;
    memoryLeft_ = seesPlayer_ || hears ? kMemoryTime : std::max(0.0f, memoryLeft_ - dt);
}

Vec2 Enemy::chase(Rect target, const TileMap& map) {
    followsRoute_ = false;
    const Vec2 goal = centerOf(target);
    const float distance = length(goal - center());
    if (memoryLeft_ == 0.0f) return {};
    if (distance > 0.0f) aim_ = directionTo(goal);

    if (canAttack(goal, map)) {
        enter(State::WindUp, attack_.windUp);
        return {};
    }
    if (overlaps(box_, target)) return {};  // touching: close enough
    return directionTo(nextPoint(goal, map)) * kSpeed;
}

bool Enemy::canAttack(Vec2 player, const TileMap& map) const {
    if (length(player - center()) > attack_.range) return false;
    switch (kind_) {
        case EnemyKind::Slime: return false;
        case EnemyKind::SwordSlime: return true;
        case EnemyKind::Charger: return canWalkStraight(map, center(), player, kSize);
        case EnemyKind::Spitter: return seesPlayer_;
    }
    return false;
}

void Enemy::dash(const TileMap& map, float dt) {
    const Vec2 step = aim_ * (kDashSpeed * dt);
    // moveAndCollide goes sideways first and then up or down. At this speed that detour
    // would catch on a corner that the straight line just misses.
    if (canWalkStraight(map, center(), center() + step, kSize)) {
        box_ = squareAt(center() + step, kSize);
    } else {
        push(step, map);
        stateLeft_ = 0.0f;  // ran into something: the dash is over
    }
}

// Only while it rests, so it always shoots first. Backing away before the shot made it step
// behind a corner and out again for ever. It is slower than the player and walks backwards
// into walls, so it can always be caught.
void Enemy::backAway(Vec2 player, const TileMap& map, float dt) {
    if (length(player - center()) < kKeepAway) push(directionTo(player) * (-kSpeed * dt), map);
}

Vec2 Enemy::directionTo(Vec2 point) const {
    const Vec2 way = point - center();
    const float distance = length(way);
    return distance > 0.0f ? way * (1.0f / distance) : Vec2{};
}

Vec2 Enemy::nextPoint(Vec2 goal, const TileMap& map) {
    if (canWalkStraight(map, center(), goal, kSize)) return goal;

    // A route is from tile to tile, so it stays right until one of them changes.
    const TilePos from = TileMap::tileHolding(center());
    const TilePos to = TileMap::tileHolding(goal);
    if (from != routeFrom_ || to != routeTo_) {
        route_ = findPath(map, center(), goal);
        routeFrom_ = from;
        routeTo_ = to;
    }
    if (route_.empty()) return center();

    // Skip ahead to the furthest point in a straight line, or it would zigzag from tile
    // to tile. The first point, the middle of its own tile, is always safe to walk to.
    routeStep_ = route_.size() - 1;
    while (routeStep_ > 0 && !canWalkStraight(map, center(), route_[routeStep_], kSize)) {
        --routeStep_;
    }
    followsRoute_ = true;
    return route_[routeStep_];
}

void Enemy::enter(State state, float seconds) {
    state_ = state;
    stateLeft_ = seconds;
    followsRoute_ = false;
}

void Enemy::enterNextState() {
    switch (state_) {
        case State::WindUp:
            if (kind_ == EnemyKind::Spitter && !seesPlayer_) {
                enter(State::Chase, 0.0f);  // the player got behind a wall: no shot
            } else {
                enter(State::Attack, attack_.time);
            }
            break;
        case State::Attack: enter(State::Recover, attack_.rest); break;
        case State::Recover:
        case State::Hurt:
        case State::Chase: enter(State::Chase, 0.0f); break;
    }
}

void Enemy::takeHit(int damage, Vec2 direction) {
    if (isHurt() || isDashing()) return;
    health_ = std::max(0, health_ - damage);
    knockback_ = direction;
    memoryLeft_ = kMemoryTime;
    enter(State::Hurt, kHurtTime);
}

void Enemy::push(Vec2 delta, const TileMap& map) { box_ = moveAndCollide(box_, delta, map).box; }

Rect Enemy::touchBox() const {
    const bool rests = kind_ == EnemyKind::Charger && state_ == State::Recover;
    return isDashing() || rests ? squareAt(center(), kDashTouch) : box_;
}

std::optional<Rect> Enemy::swordHitbox() const {
    if (!isSwinging()) return std::nullopt;
    return squareAt(center() + aim_ * kSwordOffset, kSwordSize);
}

std::vector<Vec2> Enemy::path() const {
    if (!followsRoute_) return {};
    return {route_.begin() + static_cast<std::ptrdiff_t>(routeStep_), route_.end()};
}

const char* Enemy::stateName() const {
    switch (state_) {
        case State::Chase: return isIdle() ? "idle" : "chase";
        case State::WindUp: return "wind-up";
        case State::Attack: return isDashing() ? "dash" : isSpitting() ? "spit" : "swing";
        case State::Recover: return "recover";
        case State::Hurt: return "hurt";
    }
    return "";
}
