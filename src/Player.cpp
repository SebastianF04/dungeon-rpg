#include "Player.h"

#include "Collision.h"

#include <algorithm>

namespace {

// Moves `from` toward `to` by at most `maxStep`, without overshooting.
Vec2 approach(Vec2 from, Vec2 to, float maxStep) {
    const Vec2 diff = to - from;
    const float distance = length(diff);
    if (distance <= maxStep) return to;
    return from + diff * (maxStep / distance);
}

}  // namespace

Player::Player(Vec2 center, Stats stats)
    : stats_(stats),
      box_(squareAt(center, kSize)),
      previousCenter_(center),
      health_(stats.maxHealth) {}

void Player::update(const PlayerInput& input, const TileMap& map, float dt) {
    previousCenter_ = this->center();
    hurtLeft_ = std::max(0.0f, hurtLeft_ - dt);
    swingLeft_ = std::max(0.0f, swingLeft_ - dt);
    cooldownLeft_ = std::max(0.0f, cooldownLeft_ - dt);

    // Cap the length at 1 so that diagonals are not faster than straight lines.
    Vec2 direction = input.move;
    const float amount = length(direction);
    if (amount > 1.0f) direction = direction * (1.0f / amount);

    // You can move during a swing but not turn, so the sword can't sweep around.
    if (amount > 0.0f && !isSwinging()) facing_ = input.move * (1.0f / amount);

    if (input.attack && cooldownLeft_ == 0.0f) {
        swingLeft_ = kSwingTime;
        cooldownLeft_ = kAttackInterval;
    }

    velocity_ = approach(velocity_, direction * kMaxSpeed, kAcceleration * dt);

    const MoveResult moved = moveAndCollide(box_, velocity_ * dt, map);
    box_ = moved.box;
    if (moved.hitX) velocity_.x = 0.0f;
    if (moved.hitY) velocity_.y = 0.0f;
}

void Player::takeHit(int damage, Vec2 direction) {
    if (isHurt()) return;
    health_ = std::max(0, health_ - damage);
    hurtLeft_ = kHurtTime;
    velocity_ = direction * kKnockbackSpeed;
}

std::optional<Rect> Player::swordHitbox() const {
    if (!isSwinging()) return std::nullopt;
    return squareAt(center() + facing_ * kSwordOffset, kSwordSize);
}
