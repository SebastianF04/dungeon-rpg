#include "Enemy.h"

#include "Collision.h"

#include <algorithm>

Enemy::Enemy(Vec2 center) : box_(squareAt(center, kSize)), previousCenter_(center) {}

void Enemy::update(Rect target, const TileMap& map, float dt) {
    previousCenter_ = this->center();

    const Vec2 velocity = isHurt() ? knockback_ * (kKnockbackSpeed * hurtLeft_ / kHurtTime)
                                   : chaseVelocity(target);
    hurtLeft_ = std::max(0.0f, hurtLeft_ - dt);
    box_ = moveAndCollide(box_, velocity * dt, map).box;
}

Vec2 Enemy::chaseVelocity(Rect target) const {
    if (overlaps(box_, target)) return {};  // touching: close enough
    const Vec2 toTarget = centerOf(target) - center();
    const float distance = length(toTarget);
    if (distance > kSightRange) return {};
    return toTarget * (kSpeed / distance);  // not zero: the boxes don't overlap
}

void Enemy::takeHit(int damage, Vec2 direction) {
    if (isHurt()) return;
    health_ -= damage;
    hurtLeft_ = kHurtTime;
    knockback_ = direction;
}
