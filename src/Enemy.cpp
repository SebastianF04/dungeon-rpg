#include "Enemy.h"

#include "Collision.h"

#include <algorithm>

Enemy::Enemy(Vec2 center, EnemyKind kind, Stats stats)
    : kind_(kind),
      stats_(stats),
      box_(squareAt(center, kSize)),
      previousCenter_(center),
      health_(stats.maxHealth) {}

void Enemy::update(Rect target, const TileMap& map, float dt) {
    previousCenter_ = this->center();

    if (state_ == State::Chase) {
        box_ = moveAndCollide(box_, chase(target) * dt, map).box;
        return;
    }

    if (state_ == State::Hurt) {
        const float speed = kKnockbackSpeed * stateLeft_ / kHurtTime;
        box_ = moveAndCollide(box_, knockback_ * (speed * dt), map).box;
    }
    stateLeft_ = std::max(0.0f, stateLeft_ - dt);
    if (stateLeft_ == 0.0f) enterNextState();
}

Vec2 Enemy::chase(Rect target) {
    const Vec2 toTarget = centerOf(target) - center();
    const float distance = length(toTarget);
    if (distance > kSightRange) return {};
    if (distance > 0.0f) aim_ = toTarget * (1.0f / distance);

    if (kind_ == EnemyKind::SwordSlime && distance <= kAttackRange) {
        enter(State::WindUp, kWindUpTime);
        return {};
    }
    if (overlaps(box_, target)) return {};  // touching: close enough
    return aim_ * kSpeed;
}

void Enemy::enter(State state, float seconds) {
    state_ = state;
    stateLeft_ = seconds;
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
    enter(State::Hurt, kHurtTime);
}

void Enemy::push(Vec2 delta, const TileMap& map) { box_ = moveAndCollide(box_, delta, map).box; }

std::optional<Rect> Enemy::swordHitbox() const {
    if (!isSwinging()) return std::nullopt;
    return squareAt(center() + aim_ * kSwordOffset, kSwordSize);
}
