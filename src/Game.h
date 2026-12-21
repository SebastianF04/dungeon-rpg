#pragma once

#include "World.h"

#include <raylib.h>

// Connects the world to raylib: keyboard in, pixels out.
// The window must exist before draw() is called.
class Game {
public:
    explicit Game(TileMap map);

    void handleKeys();  // once per frame
    void update(double frameSeconds, const PlayerInput& input) { world_.update(frameSeconds, input); }
    void draw() const;

    static PlayerInput readKeyboard();
    void setDebug(bool on) { debug_ = on; }
    bool isPlayerDead() const { return world_.player().isDead(); }

private:
    Camera2D camera() const;
    void drawMap() const;
    void drawEnemies() const;
    void drawEnemySwords() const;
    void drawPlayer() const;
    void drawDebugWorld() const;
    void drawHearts() const;
    void drawDeathScreen() const;
    void drawDebugText() const;

    World world_;
    bool debug_ = false;
};
