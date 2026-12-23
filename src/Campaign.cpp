#include "Campaign.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace {

std::vector<TileMap> checked(std::vector<TileMap> levels) {
    if (levels.empty()) throw std::runtime_error("the game has no levels");
    for (std::size_t i = 0; i < levels.size(); ++i) {
        // It would count as cleared before it started.
        if (levels[i].enemySpawns().empty()) {
            throw std::runtime_error("level " + std::to_string(i + 1) + " has no enemies");
        }
    }
    return levels;
}

}  // namespace

Campaign::Campaign(std::vector<TileMap> levels)
    : levels_(checked(std::move(levels))), world_(levels_.front()) {}

Campaign::Phase Campaign::phase() const {
    if (inMenu_) return Phase::Menu;
    if (paused_) return Phase::Paused;
    // The clock comes last: a kill on the very step it runs out still counts.
    if (world_.player().isDead()) return Phase::Dead;
    if (world_.isCleared()) return level_ + 1 < levels_.size() ? Phase::ChoosingUpgrade : Phase::Won;
    return world_.isTimeUp() ? Phase::TimeUp : Phase::Playing;
}

std::vector<Event> Campaign::update(double frameSeconds, const PlayerInput& input) {
    if (phase() != Phase::Playing) return {};
    std::vector<Event> events = world_.update(frameSeconds, input);
    const Phase now = phase();
    if (now == Phase::Dead || now == Phase::TimeUp) events.push_back(Event::LevelLost);
    if (now == Phase::ChoosingUpgrade) events.push_back(Event::LevelCleared);
    if (now == Phase::Won) events.push_back(Event::GameWon);
    return events;
}

void Campaign::togglePause() {
    if (!inMenu_) paused_ = !paused_;
}

void Campaign::start() { inMenu_ = false; }

void Campaign::backToMenu() {
    if (phase() != Phase::Paused) return;
    paused_ = false;
    inMenu_ = true;
    startOver();
}

void Campaign::choose(Upgrade pick) {
    if (phase() != Phase::ChoosingUpgrade) return;
    upgrades_ = upgrades_.with(pick);
    startLevel(level_ + 1);
}

void Campaign::retryLevel() {
    if (phase() == Phase::Dead || phase() == Phase::TimeUp) startLevel(level_);
}

void Campaign::newGame() {
    if (phase() == Phase::Won) startOver();
}

void Campaign::startLevel(std::size_t level) {
    level_ = level;
    world_ = World(levels_[level_], upgrades_);
}

void Campaign::startOver() {
    upgrades_ = {};
    startLevel(0);
}
