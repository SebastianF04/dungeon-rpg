#include "World.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

// An enemy stays unhittable for kHurtTime after a hit. That must outlast the
// swing (or one swing hits twice) and end before the next one (or it is wasted).
static_assert(Enemy::kHurtTime > Player::kSwingTime);
static_assert(Enemy::kHurtTime < Player::kAttackInterval);
// Likewise, one slime swing can hurt the player only once.
static_assert(Player::kHurtTime > Enemy::kSwing.time);
// A dash gets past a player who stands still, from wherever it starts.
static_assert(Enemy::kDashSpeed * Enemy::kDash.time > Enemy::kDash.range);

World::World(TileMap map, const Upgrades& upgrades)
    : map_(std::move(map)),
      player_(map_.playerSpawn(), upgrades.player()),
      stepsLeft_(std::lround(map_.timeLimit() / FixedTimestep::kStep)) {
    for (const EnemySpawn& spawn : map_.enemySpawns()) {
        enemies_.emplace_back(spawn.center, spawn.kind, upgrades.enemy());
    }
}

float World::timeLeft() const {
    return static_cast<float>(static_cast<double>(stepsLeft_) * FixedTimestep::kStep);
}

std::vector<Event> World::update(double frameSeconds, const PlayerInput& input) {
    if (isFrozen()) return {};

    // A key press lasts one frame, but a fast frame may run no steps and a slow
    // one several. Keep the press until exactly one step has used it.
    attackQueued_ = attackQueued_ || input.attack;

    const int steps = clock_.advance(frameSeconds);
    for (int i = 0; i < steps && !isFrozen(); ++i) {
        step({.move = input.move, .attack = attackQueued_});
        attackQueued_ = false;
    }
    return std::exchange(events_, {});
}

void World::step(const PlayerInput& input) {
    constexpr float dt = static_cast<float>(FixedTimestep::kStep);
    const int health = player_.health();
    const bool wasSwinging = player_.isSwinging();
    player_.update(input, map_, dt);
    if (player_.isSwinging() && !wasSwinging) events_.push_back(Event::PlayerSwing);

    for (Enemy& enemy : enemies_) enemy.update(player_.hitbox(), map_, dt);
    separateEnemies();
    moveShots(dt);
    applySwordHits();     // first, so a slime you hit this step can't hurt you
    applyEnemyAttacks();
    reportEnemyAttacks();
    if (player_.health() < health) events_.push_back(Event::PlayerHurt);
    countDown();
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

// Whether `a` moves aside for `b`: anyone for a dash, so that it goes where it was
// aimed, a waiting slime for a chasing one, otherwise the one farther from the player.
bool World::givesWay(const Enemy& a, const Enemy& b) const {
    if (a.isDashing() != b.isDashing()) return b.isDashing();
    if (a.isIdle() != b.isIdle()) return a.isIdle();
    return length(a.center() - player_.center()) > length(b.center() - player_.center());
}

void World::moveShots(float dt) {
    for (Shot& shot : shots_) shot.update(dt);
    // Walls first, so that nobody is hit by a shot that a wall has just stopped.
    std::erase_if(shots_, [&](const Shot& shot) { return shot.isInWall(map_); });

    const auto hitsPlayer = [&](const Shot& shot) {
        return shot.touches(player_.center(), Player::kSize);
    };
    for (const Shot& shot : shots_) {
        if (hitsPlayer(shot)) player_.takeHit(shot.damage(), shot.direction());
    }
    std::erase_if(shots_, hitsPlayer);
}

void World::applySwordHits() {
    const std::optional<Rect> sword = player_.swordHitbox();
    if (!sword) return;
    for (Enemy& enemy : enemies_) {
        if (!overlaps(*sword, enemy.hitbox())) continue;
        const int health = enemy.health();
        enemy.takeHit(player_.damage(), player_.facing());
        if (enemy.health() < health) {
            events_.push_back(enemy.isDead() ? Event::SlimeKilled : Event::SlimeHit);
        }
    }
    std::erase_if(enemies_, [](const Enemy& enemy) { return enemy.isDead(); });
    if (enemies_.empty()) shots_.clear();  // or one could still kill you after you have won
}

void World::applyEnemyAttacks() {
    for (const Enemy& enemy : enemies_) {
        const std::optional<Rect> sword = enemy.swordHitbox();
        if (sword && overlaps(*sword, player_.hitbox())) {
            player_.takeHit(enemy.damage(), enemy.aim());
        }

        if (enemy.isSpitting()) {
            const Vec2 mouth = enemy.center() + enemy.aim() * Enemy::kMouthOffset;
            shots_.emplace_back(mouth, enemy.aim(), enemy.damage());
        }

        if (enemy.isHurt() || !overlaps(enemy.touchBox(), player_.hitbox())) continue;
        const Vec2 away = player_.center() - enemy.center();
        const float distance = length(away);
        player_.takeHit(enemy.damage(), distance > 0.0f ? away * (1.0f / distance) : Vec2{});
    }
}

// After the sword: an attack that you stop on its very first step makes no sound.
void World::reportEnemyAttacks() {
    for (const Enemy& enemy : enemies_) {
        if (!enemy.changedState()) continue;
        if (enemy.isWindingUp()) events_.push_back(Event::Warning);
        if (enemy.isSwinging()) events_.push_back(Event::SlimeSwing);
        if (enemy.isDashing()) events_.push_back(Event::Dash);
        if (enemy.isSpitting()) events_.push_back(Event::Spit);
    }
}

void World::countDown() {
    if (stepsLeft_ == 0) return;  // no time limit
    --stepsLeft_;
    const bool newSecond = stepsLeft_ % FixedTimestep::kStepsPerSecond == 0;
    const long seconds = stepsLeft_ / FixedTimestep::kStepsPerSecond;
    if (newSecond && seconds > 0 && seconds <= kLastSeconds) events_.push_back(Event::Tick);
}
