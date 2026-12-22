#pragma once

#include "Enemy.h"
#include "FixedTimestep.h"
#include "Player.h"
#include "TileMap.h"

#include <vector>

// Everything that exists in one level and the rules between them. Knows nothing
// about raylib, so whole fights can be tested without a window.
class World {
public:
    explicit World(TileMap map, const Upgrades& upgrades = {});

    // Adds one frame of real time and runs the fixed steps that are due.
    // Does nothing once the player is dead: the world stays as it was.
    void update(double frameSeconds, const PlayerInput& input);

    bool isCleared() const { return enemies_.empty(); }

    const TileMap& map() const { return map_; }
    const Player& player() const { return player_; }
    const std::vector<Enemy>& enemies() const { return enemies_; }

    // How far we are into the next step, 0..1, for smooth drawing.
    float alpha() const { return clock_.alpha(); }

private:
    void step(const PlayerInput& input);
    void separateEnemies();
    bool givesWay(const Enemy& a, const Enemy& b) const;
    void applySwordHits();
    void applyEnemyAttacks();

    TileMap map_;
    Player player_;
    std::vector<Enemy> enemies_;
    FixedTimestep clock_;
    bool attackQueued_ = false;  // pressed, but no step has seen it yet
};
