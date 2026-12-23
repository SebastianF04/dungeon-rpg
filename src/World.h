#pragma once

#include "Enemy.h"
#include "Event.h"
#include "FixedTimestep.h"
#include "Player.h"
#include "Shot.h"
#include "TileMap.h"

#include <vector>

// Everything that exists in one level and the rules between them. Knows nothing
// about raylib, so whole fights can be tested without a window.
class World {
public:
    static constexpr int kLastSeconds = 10;  // the end of the time limit, when every second ticks

    explicit World(TileMap map, const Upgrades& upgrades = {});

    // Adds one frame of real time and runs the fixed steps that are due.
    // Does nothing once the player is dead or time is up: the world stays as it was.
    // Returns what happened in those steps.
    std::vector<Event> update(double frameSeconds, const PlayerInput& input);

    bool isCleared() const { return enemies_.empty(); }
    // Without a time limit, timeLeft() is 0 and time is never up.
    float timeLeft() const;  // seconds
    bool isTimeUp() const { return map_.timeLimit() > 0.0f && stepsLeft_ == 0; }

    const TileMap& map() const { return map_; }
    const Player& player() const { return player_; }
    const std::vector<Enemy>& enemies() const { return enemies_; }
    const std::vector<Shot>& shots() const { return shots_; }

    // How far we are into the next step, 0..1, for smooth drawing.
    float alpha() const { return clock_.alpha(); }

private:
    bool isFrozen() const { return player_.isDead() || isTimeUp(); }
    void step(const PlayerInput& input);
    void separateEnemies();
    bool givesWay(const Enemy& a, const Enemy& b) const;
    void moveShots(float dt);
    void applySwordHits();
    void applyEnemyAttacks();
    void reportEnemyAttacks();
    void countDown();

    TileMap map_;
    Player player_;
    std::vector<Enemy> enemies_;
    std::vector<Shot> shots_;
    FixedTimestep clock_;
    // What is left of the time limit, in whole steps. Taking 1/60 s off a float every step
    // would add up rounding errors, and the time could end a step early or late.
    long stepsLeft_;
    bool attackQueued_ = false;  // pressed, but no step has seen it yet
    std::vector<Event> events_;  // of the update that is running
};
