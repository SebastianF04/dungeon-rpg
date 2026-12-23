#pragma once

#include "Event.h"
#include "Stats.h"
#include "TileMap.h"
#include "World.h"

#include <cstddef>
#include <vector>

// A whole playthrough: the levels in order and the upgrades picked between them,
// with the menu before it and the pause. World is one level at a time; Campaign
// decides which one, how strong everybody is and whether it runs. Knows nothing
// about raylib.
class Campaign {
public:
    enum class Phase { Menu, Paused, Playing, Dead, TimeUp, ChoosingUpgrade, Won };

    // Begins in the menu. Throws std::runtime_error if there are no levels or one has
    // no enemies.
    explicit Campaign(std::vector<TileMap> levels);

    // Behind the menu and the pause, it is worked out from the world every time, so it
    // can never disagree with it.
    Phase phase() const;

    // Runs the current level and returns what happened. Does nothing unless the phase is
    // Playing.
    std::vector<Event> update(double frameSeconds, const PlayerInput& input);

    void togglePause();  // any phase but Menu: stops everything, or goes on as before

    // Each of these works only in the phase it belongs to.
    void start();               // Menu: starts level 1
    void backToMenu();          // Paused: gives up this playthrough
    void choose(Upgrade pick);  // ChoosingUpgrade: starts the next level at full health
    void retryLevel();          // Dead or TimeUp: same level, upgrades kept
    void newGame();             // Won: back to level 1 without upgrades

    const World& world() const { return world_; }
    const Upgrades& upgrades() const { return upgrades_; }
    int levelNumber() const { return static_cast<int>(level_) + 1; }  // from 1
    int levelCount() const { return static_cast<int>(levels_.size()); }

private:
    void startLevel(std::size_t level);
    void startOver();  // level 1 without upgrades

    bool inMenu_ = true;
    bool paused_ = false;
    std::vector<TileMap> levels_;
    std::size_t level_ = 0;
    Upgrades upgrades_;
    World world_;
};
