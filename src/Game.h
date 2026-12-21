#pragma once

#include "Campaign.h"

#include <raylib.h>

#include <vector>

// Connects the campaign to raylib: keyboard in, pixels out.
// The window must exist before draw() is called.
class Game {
public:
    explicit Game(std::vector<TileMap> levels);

    void handleKeys();  // once per frame
    void update(double frameSeconds, const PlayerInput& input) {
        campaign_.update(frameSeconds, input);
    }
    void draw() const;

    static PlayerInput readKeyboard();
    void setDebug(bool on) { debug_ = on; }
    bool isPlayerDead() const { return campaign_.phase() == Campaign::Phase::Dead; }

private:
    const World& world() const { return campaign_.world(); }

    Camera2D camera() const;
    void drawMap() const;
    void drawEnemies() const;
    void drawEnemySwords() const;
    void drawPlayer() const;
    void drawDebugWorld() const;
    void drawHearts() const;
    void drawLevelStatus() const;
    void drawDeathScreen() const;
    void drawUpgradeScreen() const;
    void drawWinScreen() const;
    void drawDebugText() const;

    Campaign campaign_;
    bool debug_ = false;
};
