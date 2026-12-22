#include "Enemy.h"

#include "Collision.h"
#include "Navigation.h"

#include <algorithm>

Enemy::Enemy(Vec2 center, EnemyKind kind, Stats stats)
    : kind_(kind),
      stats_(stats),
      box_(squareAt(center, kSize)),
      previousCenter_(center),
      health_(stats.maxHealth) {}

void Enemy::update(Rect target, const TileMap& map, float dt) {
    previousCenter_ = this->center();
    lookForPlayer(centerOf(target), map, dt);

    if (state_ == State::Chase) {
        box_ = moveAndCollide(box_, chase(target, map) * dt, map).box;
        return;
    }

    if (state_ == State::Hurt) {
        const float speed = kKnockbackSpeed * stateLeft_ / kHurtTime;
        box_ = moveAndCollide(box_, knockback_ * (speed * dt), map).box;
    }
    stateLeft_ = std::max(0.0f, stateLeft_ - dt);
    if (stateLeft_ == 0.0f) enterNextState();
}

// Runs in every state, so a long attack does not make it forget a player in plain sight.
void Enemy::lookForPlayer(Vec2 player, const TileMap& map, float dt) {
    const float distance = length(player - center());
    const bool sees = distance <= kSightRange && canSee(map, center(), player);
    // Without this it would give up on a player who keeps circling the same pillar.
    const bool hears = memoryLeft_ > 0.0f && distance <= kHearRange;
    memoryLeft_ = sees || hears ? kMemoryTime : std::max(0.0f, memoryLeft_ - dt);
}

Vec2 Enemy::chase(Rect target, const TileMap& map) {
    followsRoute_ = false;
    const Vec2 goal = centerOf(target);
    const float distance = length(goal - center());
    if (memoryLeft_ == 0.0f) return {};
    if (distance > 0.0f) aim_ = directionTo(goal);

    if (kind_ == EnemyKind::SwordSlime && distance <= kAttackRange) {
        enter(State::WindUp, kWindUpTime);
        return {};
    }
    if (overlaps(box_, target)) return {};  // touching: close enough
    return directionTo(nextPoint(goal, map)) * kSpeed;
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
        case State::WindUp: enter(State::Swing, kSwingTime); break;
        case State::Swing: enter(State::Recover, kRecoverTime); break;
        case State::Recover:
        case State::Hurt:
        case State::Chase: enter(State::Chase, 0.0f); break;
    }
}

void Enemy::takeHit(int damage, Vec2 direction) {
    if (isHurt()) return;
    health_ = std::max(0, health_ - damage);
    knockback_ = direction;
    memoryLeft_ = kMemoryTime;
    enter(State::Hurt, kHurtTime);
}

void Enemy::push(Vec2 delta, const TileMap& map) { box_ = moveAndCollide(box_, delta, map).box; }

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
        case State::Swing: return "swing";
        case State::Recover: return "recover";
        case State::Hurt: return "hurt";
    }
    return "";
}
