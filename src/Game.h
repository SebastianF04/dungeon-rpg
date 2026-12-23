#pragma once

#include "Campaign.h"
#include "Event.h"

#include <raylib.h>

#include <array>
#include <vector>

// Connects the campaign to raylib: keyboard and mouse in, pixels and sounds out.
// The window must exist before draw() is called.
class Game {
public:
    explicit Game(std::vector<TileMap> levels);

    // main calls these after it opens the window and before it closes it.
    // Without a working sound device the game is silent.
    void openSound();
    void closeSound();

    void handleKeys();  // and clicks, once per frame
    void update(double frameSeconds, const PlayerInput& input);
    void draw() const;

    static PlayerInput readKeyboard();
    void start() { campaign_.start(); }  // leaves the menu, like choosing "Start"
    bool wantsToQuit() const { return quit_; }
    void setDebug(bool on) { debug_ = on; }
    bool isPlayerDead() const { return campaign_.phase() == Campaign::Phase::Dead; }

private:
    const World& world() const { return campaign_.world(); }
    bool inMenu() const { return campaign_.phase() == Campaign::Phase::Menu; }

    void play(Event event) const;
    void changeScreen();
    bool choseTopOption();
    Camera2D camera() const;
    void drawMap() const;
    void drawDashWarnings() const;
    void drawEnemies() const;
    void drawEnemyAttacks() const;
    void drawShots() const;
    void drawPlayer() const;
    void drawDebugWorld() const;
    void drawHearts() const;
    void drawLevelStatus() const;
    void drawCountdown() const;
    void drawMenuScreen() const;
    void drawPauseScreen() const;
    void drawDeathScreen() const;
    void drawTimeUpScreen() const;
    void drawUpgradeScreen() const;
    void drawWinScreen() const;
    void drawDebugText() const;
    const char* muteHint() const { return muted_ ? "M: unmute" : "M: mute"; }

    Campaign campaign_;
    std::array<Sound, kEventCount> sounds_{};  // in the order of Event
    bool muted_ = false;
    bool debug_ = false;
    int marked_ = 0;  // option of the menu or the pause screen: 0 top, 1 bottom, -1 none yet
    int focusedFrames_ = 0;  // since the window came to the front, on those two screens
    bool quit_ = false;
};
