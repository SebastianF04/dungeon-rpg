#include "World.h"

#include <cstddef>
#include <optional>
#include <utility>

// An enemy stays unhittable for kHurtTime after a hit. That must outlast the
// swing (or one swing hits twice) and end before the next one (or it is wasted).
static_assert(Enemy::kHurtTime > Player::kSwingTime);
static_assert(Enemy::kHurtTime < Player::kAttackInterval);
// Likewise, one slime swing can hurt the player only once.
static_assert(Player::kHurtTime > Enemy::kSwingTime);

World::World(TileMap map, const Upgrades& upgrades)
    : map_(std::move(map)), player_(map_.playerSpawn(), upgrades.player()) {
    for (const EnemySpawn& spawn : map_.enemySpawns()) {
        enemies_.emplace_back(spawn.center, spawn.kind, upgrades.enemy());
    }
}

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
    separateEnemies();
    applySwordHits();     // first, so a slime you hit this step can't hurt you
    applyEnemyAttacks();
}

// Slimes chasing together would end up in one spot and look like a single slime.
// Treat them as circles and push one of each overlapping pair aside. Pushing both
// by half would let two slimes that want the same gap hold each other up for ever.
void World::separateEnemies() {
    for (std::size_t i = 0; i < enemies_.size(); ++i) {
        for (std::size_t j = i + 1; j < enemies_.size(); ++j) {
            const Vec2 between = enemies_[j].center() - enemies_[i].center();
            const float distance = length(between);
            if (distance >= Enemy::kSize) continue;
            const Vec2 direction = distance > 0.0f ? between * (1.0f / distance) : Vec2{1.0f, 0.0f};
            const Vec2 push = direction * (Enemy::kSize - distance);
            if (givesWay(enemies_[i], enemies_[j])) {
                enemies_[i].push(push * -1.0f, map_);
            } else {
                enemies_[j].push(push, map_);
            }
        }
    }
}

// Whether `a` moves aside for `b`: a waiting slime for a chasing one, otherwise the
// one farther from the player.
bool World::givesWay(const Enemy& a, const Enemy& b) const {
    if (a.isIdle() != b.isIdle()) return a.isIdle();
    return length(a.center() - player_.center()) > length(b.center() - player_.center());
}

void World::applySwordHits() {
    const std::optional<Rect> sword = player_.swordHitbox();
    if (!sword) return;
    for (Enemy& enemy : enemies_) {
        if (overlaps(*sword, enemy.hitbox())) enemy.takeHit(player_.damage(), player_.facing());
    }
    std::erase_if(enemies_, [](const Enemy& enemy) { return enemy.isDead(); });
}

void World::applyEnemyAttacks() {
    for (const Enemy& enemy : enemies_) {
        const std::optional<Rect> sword = enemy.swordHitbox();
        if (sword && overlaps(*sword, player_.hitbox())) {
            player_.takeHit(enemy.damage(), enemy.aim());
        }

        if (enemy.isHurt() || !overlaps(enemy.hitbox(), player_.hitbox())) continue;
        const Vec2 away = player_.center() - enemy.center();
        const float distance = length(away);
        player_.takeHit(enemy.damage(), distance > 0.0f ? away * (1.0f / distance) : Vec2{});
    }
}
