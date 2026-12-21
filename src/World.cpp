#include "World.h"

#include <optional>
#include <utility>

// An enemy stays unhittable for kHurtTime after a hit. That must outlast the
// swing (or one swing hits twice) and end before the next one (or it is wasted).
static_assert(Enemy::kHurtTime > Player::kSwingTime);
static_assert(Enemy::kHurtTime < Player::kAttackInterval);
// Likewise, one slime swing can cost the player only one heart.
static_assert(Player::kHurtTime > Enemy::kSwingTime);

World::World(TileMap map) : map_(std::move(map)), player_(map_.playerSpawn()) {
    for (const EnemySpawn& spawn : map_.enemySpawns()) enemies_.emplace_back(spawn.center, spawn.kind);
}

void World::restart() { *this = World(map_); }

void World::update(double frameSeconds, const PlayerInput& input) {
    if (player_.isDead()) return;

    // A key press lasts one frame, but a fast frame may run no steps and a slow
    // one several. Keep the press until exactly one step has used it.
    attackQueued_ = attackQueued_ || input.attack;

    const int steps = clock_.advance(frameSeconds);
    for (int i = 0; i < steps && !player_.isDead(); ++i) {
        step({.move = input.move, .attack = attackQueued_});
        attackQueued_ = false;
    }
}

void World::step(const PlayerInput& input) {
    constexpr float dt = static_cast<float>(FixedTimestep::kStep);
    player_.update(input, map_, dt);
    for (Enemy& enemy : enemies_) enemy.update(player_.hitbox(), map_, dt);
    applySwordHits();     // first, so a slime you hit this step can't hurt you
    applyEnemyAttacks();
}

void World::applySwordHits() {
    const std::optional<Rect> sword = player_.swordHitbox();
    if (!sword) return;
    for (Enemy& enemy : enemies_) {
        if (overlaps(*sword, enemy.hitbox())) enemy.takeHit(Player::kSwordDamage, player_.facing());
    }
    std::erase_if(enemies_, [](const Enemy& enemy) { return enemy.isDead(); });
}

void World::applyEnemyAttacks() {
    for (const Enemy& enemy : enemies_) {
        const std::optional<Rect> sword = enemy.swordHitbox();
        if (sword && overlaps(*sword, player_.hitbox())) {
            player_.takeHit(Enemy::kSwordDamage, enemy.aim());
        }

        if (enemy.isHurt() || !overlaps(enemy.hitbox(), player_.hitbox())) continue;
        const Vec2 away = player_.center() - enemy.center();
        const float distance = length(away);
        player_.takeHit(Enemy::kTouchDamage, distance > 0.0f ? away * (1.0f / distance) : Vec2{});
    }
}
