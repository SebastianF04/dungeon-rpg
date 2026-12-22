#pragma once

#include "Stats.h"
#include "TileMap.h"
#include "World.h"

#include <cstddef>
#include <vector>

// A whole playthrough: the levels in order and the upgrades picked between them.
// World is one level at a time; Campaign decides which one and how strong
// everybody is. Knows nothing about raylib.
class Campaign {
public:
    enum class Phase { Playing, Dead, TimeUp, ChoosingUpgrade, Won };

    // Throws std::runtime_error if there are no levels or one has no enemies.
    explicit Campaign(std::vector<TileMap> levels);

    // Worked out from the world every time, so it can never disagree with it.
    Phase phase() const;

    // Runs the current level. Does nothing unless the phase is Playing.
    void update(double frameSeconds, const PlayerInput& input);

    // Each of these works only in the phase it belongs to.
    void choose(Upgrade pick);  // ChoosingUpgrade: starts the next level at full health
    void retryLevel();          // Dead or TimeUp: same level, upgrades kept
    void newGame();             // Won: back to level 1 without upgrades

    const World& world() const { return world_; }
    const Upgrades& upgrades() const { return upgrades_; }
    int levelNumber() const { return static_cast<int>(level_) + 1; }  // from 1
    int levelCount() const { return static_cast<int>(levels_.size()); }

private:
    void startLevel(std::size_t level);

    std::vector<TileMap> levels_;
    std::size_t level_ = 0;
    Upgrades upgrades_;
    World world_;
};
