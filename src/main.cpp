#include "Game.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string_view>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace {

// Found relative to the executable, so any working directory is fine: beside it
// in a release folder, or one level up when running from build/.
std::filesystem::path assetDir() {
    const std::filesystem::path exeDir = GetApplicationDirectory();
    const std::filesystem::path beside = exeDir / "assets";
    return std::filesystem::exists(beside) ? beside : exeDir / ".." / "assets";
}

void drawFrame(const Game& game) {
    BeginDrawing();
    game.draw();
    EndDrawing();
}

std::vector<TileMap> loadLevels() {
    std::vector<TileMap> levels;
    for (const char* name : {"level1.txt", "level2.txt", "level3.txt"}) {
        levels.push_back(TileMap::fromFile(assetDir() / "maps" / name));
    }
    return levels;
}

// Walks right into the first slime and swings, then stands still until it kills
// the player. Saves smoke-swing.png and smoke-death.png in the working directory
// and exits. A quick check that the real window works.
void runSmokeTest(Game& game) {
    game.start();
    game.setDebug(true);
    for (int frame = 0; frame < 52; ++frame) {
        game.update(FixedTimestep::kStep, PlayerInput{.move = {1.0f, 0.0f}, .attack = frame == 46});
        drawFrame(game);
    }
    TakeScreenshot("smoke-swing.png");

    // Not drawn, so it takes no time. The limit is a minute of game time.
    for (int step = 0; step < 3600 && !game.isPlayerDead(); ++step) {
        game.update(FixedTimestep::kStep, PlayerInput{});
    }
    // Twice, because TakeScreenshot can return the frame before the last one.
    drawFrame(game);
    drawFrame(game);
    TakeScreenshot("smoke-death.png");
}

void runFrame(Game& game) {
    game.handleKeys();
    game.update(static_cast<double>(GetFrameTime()), Game::readKeyboard());
    drawFrame(game);
}

void runGame(Game& game) {
#ifdef __EMSCRIPTEN__
    // A loop that never ends would freeze the web page, so the browser calls runFrame itself,
    // once for every picture it shows. This call does not come back. It leaves main by throwing
    // a JavaScript exception, which skips all C++ clean-up, so `game` stays alive.
    emscripten_set_main_loop_arg([](void* data) { runFrame(*static_cast<Game*>(data)); }, &game, 0, true);
#else
    while (!WindowShouldClose() && !game.wantsToQuit()) runFrame(game);
#endif
}

}  // namespace

int main(int argc, char** argv) {
    const bool smokeTest = argc > 1 && std::string_view(argv[1]) == "--smoke-test";

    try {
        // Load before opening the window, so a bad map fails with a clear message.
        Game game(loadLevels());

        SetTraceLogLevel(LOG_WARNING);
        // No FLAG_WINDOW_HIGHDPI: on Retina screens raylib 6.2 drops the display
        // scale inside BeginMode2D, which draws the world at half size.
        SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
        InitWindow(1280, 720, "Dungeon");
        if (!IsWindowReady()) {
            std::fprintf(stderr, "error: could not open a window\n");
            return 1;
        }
        SetExitKey(KEY_NULL);  // Esc pauses; without this it would close the window
        SetWindowMinSize(760, 480);  // the upgrade screen needs this much
        game.openSound();
        smokeTest ? runSmokeTest(game) : runGame(game);
        game.closeSound();
        CloseWindow();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
