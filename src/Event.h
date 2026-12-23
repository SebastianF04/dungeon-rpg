#pragma once

// Something that just happened and can be heard. World and Campaign report events and Game
// plays a sound for each, so the rules of the game know nothing about sound.
enum class Event {
    PlayerSwing,
    PlayerHurt,
    SlimeHit,
    SlimeKilled,
    Warning,  // a slime starts to wind up for its attack
    SlimeSwing,
    Dash,
    Spit,
    Tick,  // one of the last seconds of the time limit begins
    LevelCleared,
    LevelLost,  // died or ran out of time
    GameWon,
    ScreenChanged,  // the player paused, went on or chose something; comes from Game itself
};
// Counts up to the last one, so a new event goes above it.
inline constexpr int kEventCount = static_cast<int>(Event::ScreenChanged) + 1;
