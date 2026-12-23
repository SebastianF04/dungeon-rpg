#include "Game.h"

#include "Sounds.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace {

constexpr float kZoom = 2.0f;
constexpr int kTile = TileMap::kTileSize;

constexpr Color kBackground{16, 14, 24, 255};
constexpr Color kFloorA{58, 52, 74, 255};
constexpr Color kFloorB{54, 48, 70, 255};
constexpr Color kWallTop{104, 92, 128, 255};
constexpr Color kWallFace{72, 62, 94, 255};
constexpr Color kWater{44, 98, 140, 255};
constexpr Color kPlayerBody{236, 178, 92, 255};
constexpr Color kEye{40, 30, 40, 255};
constexpr Color kHeart{222, 64, 80, 255};
constexpr Color kHeartEmpty{70, 60, 78, 255};
constexpr Color kBlade{226, 232, 240, 255};
constexpr Color kSlime{112, 190, 104, 255};
constexpr Color kSwordSlime{168, 120, 220, 255};
constexpr Color kCharger{226, 92, 64, 255};
constexpr Color kSpitter{236, 104, 172, 255};
constexpr Color kShot{255, 150, 210, 255};
constexpr Color kWarning{255, 196, 64, 255};
constexpr Color kCard{34, 30, 48, 255};

Vector2 toRaylib(Vec2 v) { return {v.x, v.y}; }

void drawOutline(Rect r, Color color) { DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, 1.0f, color); }

void drawShadow(Vec2 center, float radius) {
    DrawEllipseV({center.x, center.y + radius}, radius, radius / 3, Fade(BLACK, 0.35f));
}

// The blade sweeps 80 degrees across `facing` as progress goes from 0 to 1. What
// it hits is decided by the swordHitbox functions; a wider sweep would pass over
// targets that the box misses, which looks like a hit that did nothing.
constexpr float kHalfArc = 40.0f * DEG2RAD;
constexpr float kHilt = 9.0f;  // where the blade starts, just inside the body's edge

void drawBlade(Vec2 center, Vec2 facing, float progress, float reach, Color color) {
    const float angle = std::atan2(facing.y, facing.x) + kHalfArc * (2 * progress - 1);
    const Vec2 direction{std::cos(angle), std::sin(angle)};
    DrawLineEx(toRaylib(center + direction * kHilt), toRaylib(center + direction * reach), 3.0f, color);
}

void drawSwing(Vec2 center, Vec2 facing, float progress, float reach) {
    const float start = std::atan2(facing.y, facing.x) - kHalfArc;
    DrawRing(toRaylib(center), kHilt, reach, start * RAD2DEG,
             (start + 2 * kHalfArc * progress) * RAD2DEG, 16, Fade(kBlade, 0.25f));
    drawBlade(center, facing, progress, reach, kBlade);
}

void drawEnemySword(const Enemy& enemy, Vec2 center) {
    constexpr float kReach = Enemy::kSwordOffset + Enemy::kSwordSize / 2;
    if (enemy.isSwinging()) {
        drawSwing(center, enemy.aim(), enemy.swingProgress(), kReach);
    } else if (enemy.isWindingUp()) {
        drawBlade(center, enemy.aim(), 0.0f, kReach, kWarning);
    } else {
        drawBlade(center, enemy.aim(), 1.0f, kReach * 0.7f, kBlade);  // held low
    }
}

// An arrowhead that points along `direction`, about twice `size` long and wide.
void drawArrow(Vec2 center, Vec2 direction, float size, Color color) {
    const Vector2 tip = toRaylib(center + direction * (size * 1.3f));
    const Vector2 notch = toRaylib(center - direction * (size * 0.4f));
    const Vec2 back = center - direction * size;
    const Vec2 side = Vec2{-direction.y, direction.x} * size;
    // Counter-clockwise, or raylib does not draw them.
    DrawTriangle(tip, toRaylib(back - side), notch, color);
    DrawTriangle(tip, notch, toRaylib(back + side), color);
}

// The lane a charger is about to dash through, up to the first wall, with arrows that
// light up one by one. It dashes just after the last one.
void drawDashWarning(const Enemy& enemy, Vec2 center, const TileMap& map) {
    constexpr float kReach = Enemy::kDashSpeed * Enemy::kDash.time + Enemy::kDashTouch / 2;
    const Vec2 aim = enemy.aim();
    float length = 0.0f;
    while (length < kReach && !map.isSolid(TileMap::tileHolding(center + aim * length))) length += 2.0f;

    // As wide as what hurts. That is a square, so it sweeps a wider lane on a diagonal.
    const float width = Enemy::kDashTouch * (std::fabs(aim.x) + std::fabs(aim.y));
    DrawLineEx(toRaylib(center), toRaylib(center + aim * length), width, Fade(kWarning, 0.2f));
    for (float ahead = 24.0f; ahead < length; ahead += 16.0f) {
        const bool lit = ahead <= length * enemy.windUpProgress();
        drawArrow(center + aim * ahead, aim, 6.0f, Fade(kWarning, lit ? 0.9f : 0.35f));
    }
}

// Lines behind a charger, so that a dash never looks like walking.
void drawDashStreaks(Vec2 center, Vec2 direction) {
    const Vec2 side{-direction.y, direction.x};
    for (const float offset : {-8.0f, 0.0f, 8.0f}) {
        const Vec2 start = center - direction * 14.0f + side * offset;
        DrawLineEx(toRaylib(start), toRaylib(start - direction * 22.0f), 2.0f, Fade(kWarning, 0.7f));
    }
}

void drawShot(Vec2 center, float radius) {
    DrawCircleV(toRaylib(center), radius + 1.5f, kEye);
    DrawCircleV(toRaylib(center), radius, kShot);
    DrawCircleV(toRaylib(center), radius * 0.5f, RAYWHITE);
}

// Told apart by shape, not only by colour: a ball (with a sword or without), an arrowhead
// that points where it will dash, or a box with a snout that points where it will spit.
void drawEnemyBody(const Enemy& enemy, Vec2 center) {
    constexpr float kRadius = Enemy::kSize / 2;
    const auto color = [&](Color own) { return enemy.isHurt() ? RAYWHITE : own; };
    switch (enemy.kind()) {
        case EnemyKind::Slime: DrawCircleV(toRaylib(center), kRadius, color(kSlime)); break;
        case EnemyKind::SwordSlime: DrawCircleV(toRaylib(center), kRadius, color(kSwordSlime)); break;
        case EnemyKind::Charger:
            if (enemy.isDashing()) drawDashStreaks(center, enemy.aim());
            // In the colour of the warning during a dash, when nothing can hurt it.
            drawArrow(center, enemy.aim(), kRadius + 2,
                      color(enemy.isDashing() ? kWarning : kCharger));
            break;
        case EnemyKind::Spitter:
            DrawLineEx(toRaylib(center), toRaylib(center + enemy.aim() * Enemy::kMouthOffset), 10.0f,
                       color(kSpitter));
            DrawRectangleRec({center.x - 9, center.y - 9, 18, 18}, color(kSpitter));
            break;
    }
    DrawCircleV(toRaylib(center + Vec2{-3.5f, -1.0f}), 2.0f, kEye);
    DrawCircleV(toRaylib(center + Vec2{3.5f, -1.0f}), 2.0f, kEye);
}

// The route a slime follows and the name of its state, for the debug overlay.
void drawEnemyThoughts(const Enemy& enemy) {
    Vec2 from = enemy.center();
    for (const Vec2 point : enemy.path()) {
        DrawLineEx(toRaylib(from), toRaylib(point), 1.0f, SKYBLUE);
        DrawCircleV(toRaylib(point), 2.0f, SKYBLUE);
        from = point;
    }

    constexpr int kFontSize = 10;  // drawn at twice that, like everything in the world
    const char* const name = enemy.stateName();
    const float left = enemy.center().x - static_cast<float>(MeasureText(name, kFontSize)) / 2;
    const float top = enemy.center().y - Enemy::kSize / 2 - 40;  // clear of the "!"
    DrawTextEx(GetFontDefault(), name, {left, top}, kFontSize, 1.0f, RAYWHITE);
}

// `corner` is the top-left of a heart `size` pixels wide.
void drawHeart(Vector2 corner, float size, Color color) {
    const float r = size / 4;
    DrawCircleV({corner.x + r, corner.y + r}, r, color);
    DrawCircleV({corner.x + 3 * r, corner.y + r}, r, color);
    // Counter-clockwise, or raylib does not draw it.
    DrawTriangle({corner.x, corner.y + 1.3f * r}, {corner.x + 2 * r, corner.y + 3.8f * r},
                 {corner.x + size, corner.y + 1.3f * r}, color);
}

void drawCenteredText(const char* text, int y, int fontSize, Color color) {
    DrawText(text, (GetScreenWidth() - MeasureText(text, fontSize)) / 2, y, fontSize, color);
}

// Dims the frozen level so that the text of a screen stands out.
void drawBackdrop(Color color) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), color); }

constexpr int kCardWidth = 340;
constexpr int kCardHeight = 170;

// One choice on the upgrade screen. The two lines say what it does to each side.
void drawCard(int x, int y, const char* title, Color color, const char* you, const char* slimes) {
    DrawRectangle(x, y, kCardWidth, kCardHeight, kCard);
    DrawRectangleLinesEx({static_cast<float>(x), static_cast<float>(y), kCardWidth, kCardHeight}, 3.0f,
                         color);
    DrawText(title, x + 20, y + 20, 30, color);
    DrawText(you, x + 20, y + 78, 20, RAYWHITE);
    DrawText(slimes, x + 20, y + 116, 20, kWarning);
}

// The menu and the pause screen both have two options, one above the other. The bottom one
// closes the game. A web page can't close itself, so in a browser there is only the top one.
#ifdef __EMSCRIPTEN__
constexpr int kOptions = 1;
constexpr const char* kMenuKeys = "Enter or click to start";
constexpr const char* kLeaveKey = "Esc: menu";
#else
constexpr int kOptions = 2;
constexpr const char* kMenuKeys = "Up / Down and Enter, or the mouse";
constexpr const char* kLeaveKey = "Esc: menu or quit";
#endif

Rectangle optionBox(int option) {
    constexpr int kWidth = 380;
    constexpr int kHeight = 64;
    const int top = GetScreenHeight() / 2 - 50 + option * (kHeight + 18);
    return {static_cast<float>((GetScreenWidth() - kWidth) / 2), static_cast<float>(top), kWidth, kHeight};
}

void drawOption(int option, const char* text, bool marked) {
    const Rectangle box = optionBox(option);
    DrawRectangleRec(box, marked ? kPlayerBody : kCard);
    DrawRectangleLinesEx(box, 3.0f, marked ? kPlayerBody : kWallTop);
    drawCenteredText(text, static_cast<int>(box.y) + 17, 30, marked ? kEye : RAYWHITE);
}

// How long a click is ignored after the window came to the front: 0.2 s at 60 frames a second.
// In frames, so that one very long frame can't use it all up.
constexpr int kFocusFrames = 12;

// Keeps the view inside the map on one axis, or centres a map smaller than it.
float clampView(float target, float viewSize, float mapSize) {
    if (mapSize <= viewSize) return mapSize / 2;
    return std::clamp(target, viewSize / 2, mapSize - viewSize / 2);
}

}  // namespace

Game::Game(std::vector<TileMap> levels) : campaign_(std::move(levels)) {}

void Game::openSound() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    for (std::size_t i = 0; i < sounds_.size(); ++i) {
        std::vector<float> samples = makeSound(static_cast<Event>(i));
        // raylib copies the samples, so they can go when this ends.
        sounds_[i] = LoadSoundFromWave({.frameCount = static_cast<unsigned int>(samples.size()),
                                        .sampleRate = kSampleRate,
                                        .sampleSize = 32,  // bits: a float
                                        .channels = 1,
                                        .data = samples.data()});
    }
}

void Game::closeSound() {
    for (const Sound& sound : sounds_) UnloadSound(sound);
    CloseAudioDevice();
}

void Game::play(Event event) const {
    const Sound& sound = sounds_[static_cast<std::size_t>(event)];
    // Your own sword sounds a little higher or lower every time, because you hear it so often.
    if (event == Event::PlayerSwing || event == Event::SlimeHit) {
        SetSoundPitch(sound, static_cast<float>(GetRandomValue(92, 108)) / 100.0f);
    }
    PlaySound(sound);
}

void Game::update(double frameSeconds, const PlayerInput& input) {
    for (const Event event : campaign_.update(frameSeconds, input)) play(event);
}

PlayerInput Game::readKeyboard() {
    PlayerInput input;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) input.move.x -= 1;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) input.move.x += 1;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) input.move.y -= 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) input.move.y += 1;
    input.attack = IsKeyPressed(KEY_SPACE);
    return input;
}

// The keys and the mouse on the menu and the pause screen. The bottom option of both
// closes the game. True if the player chose the top one.
bool Game::choseTopOption() {
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) marked_ = 0;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) marked_ = std::min(marked_ + 1, kOptions - 1);

    // The click that brings the window back from behind another one must not choose anything.
    // It can come a few frames before or after the focus does.
    focusedFrames_ = IsWindowFocused() ? focusedFrames_ + 1 : 0;
    const bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && focusedFrames_ > kFocusFrames;
    bool chosen = IsKeyPressed(KEY_ENTER);
    const Vector2 moved = GetMouseDelta();
    for (int option = 0; option < kOptions; ++option) {
        if (!CheckCollisionPointRec(GetMousePosition(), optionBox(option))) continue;
        // A mouse that lies still must not take the mark back from the keys.
        if (clicked || moved.x != 0 || moved.y != 0) marked_ = option;
        if (clicked) chosen = true;
    }

    if (chosen && marked_ == 1) quit_ = true;
    return chosen && marked_ == 0;
}

void Game::handleKeys() {
    if (IsKeyPressed(KEY_TAB) && !inMenu()) debug_ = !debug_;
    if (IsKeyPressed(KEY_M)) {
        muted_ = !muted_;
        SetMasterVolume(muted_ ? 0.0f : 1.0f);
    }

    const Campaign::Phase before = campaign_.phase();
    changeScreen();
    if (campaign_.phase() != before) play(Event::ScreenChanged);
}

// The keys and clicks that lead from one phase to another.
void Game::changeScreen() {
    if (IsKeyPressed(KEY_ESCAPE)) {
        campaign_.togglePause();
        // The pause opens with nothing marked: both options end the playthrough, so a stray
        // Enter must not choose one.
        marked_ = inMenu() ? 0 : -1;
        return;
    }

    // Never Space: a player still mashing attack would skip the screen.
    const bool again = IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER);
    switch (campaign_.phase()) {
        case Campaign::Phase::Menu:
            if (choseTopOption()) campaign_.start();
            break;
        case Campaign::Phase::Paused:
            if (choseTopOption()) campaign_.backToMenu();
            break;
        case Campaign::Phase::Playing: break;
        case Campaign::Phase::Dead:
        case Campaign::Phase::TimeUp:
            if (again) campaign_.retryLevel();
            break;
        case Campaign::Phase::ChoosingUpgrade:
            if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1)) {
                campaign_.choose(Upgrade::Health);
            } else if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2)) {
                campaign_.choose(Upgrade::Damage);
            }
            break;
        case Campaign::Phase::Won:
            if (again) campaign_.newGame();
            break;
    }
}

Camera2D Game::camera() const {
    const float screenW = static_cast<float>(GetScreenWidth());
    const float screenH = static_cast<float>(GetScreenHeight());
    const Vec2 focus = world().player().renderCenter(world().alpha());

    Camera2D cam{};
    cam.zoom = kZoom;
    cam.offset = {screenW / 2, screenH / 2};
    cam.target = {clampView(focus.x, screenW / kZoom, static_cast<float>(world().map().width() * kTile)),
                  clampView(focus.y, screenH / kZoom, static_cast<float>(world().map().height() * kTile))};
    return cam;
}

void Game::draw() const {
    ClearBackground(kBackground);
    BeginMode2D(camera());
    drawMap();
    drawDashWarnings();
    drawEnemies();
    drawPlayer();
    drawEnemyAttacks();
    drawShots();
    if (debug_ && !inMenu()) drawDebugWorld();
    EndMode2D();

    if (inMenu()) {
        drawMenuScreen();  // without the hearts and the rest
        return;
    }
    drawHearts();
    drawLevelStatus();
    if (debug_) drawDebugText();
    switch (campaign_.phase()) {
        case Campaign::Phase::Menu: break;  // drawn above
        case Campaign::Phase::Paused:
            drawCountdown();
            drawPauseScreen();
            break;
        case Campaign::Phase::Playing:
            drawCountdown();
            DrawText(TextFormat("WASD / arrows: move    Space: attack    %s    Tab: debug    Esc: pause",
                                muteHint()),
                     12, GetScreenHeight() - 28, 18, Fade(RAYWHITE, 0.7f));
            break;
        case Campaign::Phase::Dead: drawDeathScreen(); break;
        case Campaign::Phase::TimeUp: drawTimeUpScreen(); break;
        case Campaign::Phase::ChoosingUpgrade: drawUpgradeScreen(); break;
        case Campaign::Phase::Won: drawWinScreen(); break;
    }
}

void Game::drawMap() const {
    for (int row = 0; row < world().map().height(); ++row) {
        for (int col = 0; col < world().map().width(); ++col) {
            const int x = col * kTile;
            const int y = row * kTile;
            switch (world().map().at(col, row)) {
                case Tile::Floor:
                    DrawRectangle(x, y, kTile, kTile, (row + col) % 2 == 0 ? kFloorA : kFloorB);
                    break;
                case Tile::Water:
                    DrawRectangle(x, y, kTile, kTile, kWater);
                    break;
                case Tile::Wall:
                    DrawRectangle(x, y, kTile, kTile, kWallTop);
                    // A darker front face where the wall meets open space below.
                    if (world().map().at(col, row + 1) != Tile::Wall) {
                        DrawRectangle(x, y + kTile / 2, kTile, kTile / 2, kWallFace);
                    }
                    break;
            }
        }
    }
}

// On the floor, so that they never hide the player they warn.
void Game::drawDashWarnings() const {
    for (const Enemy& enemy : world().enemies()) {
        if (enemy.kind() == EnemyKind::Charger && enemy.isWindingUp()) {
            drawDashWarning(enemy, enemy.renderCenter(world().alpha()), world().map());
        }
    }
}

void Game::drawEnemies() const {
    for (const Enemy& enemy : world().enemies()) {
        const Vec2 center = enemy.renderCenter(world().alpha());
        const float radius = Enemy::kSize / 2;

        drawShadow(center, radius);
        drawEnemyBody(enemy, center);

        // Health bar, once it has been hit.
        if (enemy.health() < enemy.maxHealth()) {
            const float left = static_cast<float>(enemy.health()) / static_cast<float>(enemy.maxHealth());
            const Vector2 corner{center.x - radius, center.y - radius - 7};
            DrawRectangleV(corner, {Enemy::kSize, 3}, Fade(BLACK, 0.6f));
            DrawRectangleV(corner, {Enemy::kSize * left, 3}, RED);
        }
    }
}

// After every body, so that nobody standing in front can hide a warning.
void Game::drawEnemyAttacks() const {
    for (const Enemy& enemy : world().enemies()) {
        const Vec2 center = enemy.renderCenter(world().alpha());
        if (enemy.kind() == EnemyKind::SwordSlime) drawEnemySword(enemy, center);
        if (!enemy.isWindingUp()) continue;

        if (enemy.kind() == EnemyKind::Spitter) {  // the shot swells in its mouth
            drawShot(center + enemy.aim() * Enemy::kMouthOffset,
                     enemy.windUpProgress() * Shot::kSize / 2);
        }
        // A bold "!" above the head: the player's cue to get out of the way or strike first.
        const float top = center.y - Enemy::kSize / 2 - 28;
        DrawRectangleV({center.x - 2, top}, {4, 9}, kWarning);
        DrawRectangleV({center.x - 2, top + 11}, {4, 4}, kWarning);
    }
}

void Game::drawShots() const {
    for (const Shot& shot : world().shots()) {
        drawShot(shot.renderCenter(world().alpha()), Shot::kSize / 2);
    }
}

void Game::drawPlayer() const {
    const Player& player = world().player();
    const Vec2 center = player.renderCenter(world().alpha());
    const Vec2 facing = player.facing();
    const Vec2 side{-facing.y, facing.x};
    const float radius = Player::kSize / 2;

    drawShadow(center, radius);
    if (player.isSwinging()) {
        drawSwing(center, facing, player.swingProgress(), Player::kSwordOffset + Player::kSwordSize / 2);
    }
    // Blink while unhittable, five times a second.
    const bool blink = player.isHurt() && std::fmod(player.hurtLeft(), 0.2f) > 0.1f;
    DrawCircleV(toRaylib(center), radius, blink ? RAYWHITE : kPlayerBody);
    DrawCircleV(toRaylib(center + facing * 6.0f + side * 3.5f), 2.0f, kEye);
    DrawCircleV(toRaylib(center + facing * 6.0f - side * 3.5f), 2.0f, kEye);
}

void Game::drawDebugWorld() const {
    const Player& player = world().player();
    for (int row = 0; row < world().map().height(); ++row) {
        for (int col = 0; col < world().map().width(); ++col) {
            if (world().map().isSolid(col, row)) {
                const Rectangle tile{static_cast<float>(col * kTile), static_cast<float>(row * kTile),
                                     static_cast<float>(kTile), static_cast<float>(kTile)};
                DrawRectangleLinesEx(tile, 0.5f, Fade(RED, 0.5f));
            }
        }
    }
    // The real simulated position. While moving it sits slightly ahead of the
    // drawn body, which is blended between the last two steps.
    drawOutline(player.hitbox(), GREEN);
    if (const auto sword = player.swordHitbox()) drawOutline(*sword, ORANGE);
    for (const Enemy& enemy : world().enemies()) {
        drawOutline(enemy.hitbox(), RED);
        if (const auto sword = enemy.swordHitbox()) drawOutline(*sword, ORANGE);
        if (enemy.touchBox().w < Enemy::kSize) drawOutline(enemy.touchBox(), ORANGE);
        if (enemy.isWindingUp()) {  // where the attack will go
            DrawLineV(toRaylib(enemy.center()), toRaylib(enemy.center() + enemy.aim() * 40.0f), ORANGE);
        }
        DrawCircleLinesV(toRaylib(enemy.center()), Enemy::kSightRange, Fade(RED, 0.6f));
    }
    for (const Shot& shot : world().shots()) {
        DrawCircleLinesV(toRaylib(shot.center()), Shot::kSize / 2, ORANGE);
    }
    for (const Enemy& enemy : world().enemies()) drawEnemyThoughts(enemy);
    DrawLineV(toRaylib(player.center()), toRaylib(player.center() + player.velocity() * 0.2f), YELLOW);
}

void Game::drawHearts() const {
    constexpr int kSize = 26;
    constexpr int kPerRow = 7;  // in a small window a longer row would reach the countdown
    const Player& player = world().player();
    for (int i = 0; i < player.maxHealth() / kHealthPerHeart; ++i) {
        const int left = 12 + i % kPerRow * (kSize + 6);
        const int top = 12 + i / kPerRow * (kSize + 6);
        const Vector2 corner{static_cast<float>(left), static_cast<float>(top)};
        const int filled = player.health() - i * kHealthPerHeart;  // of this heart

        drawHeart(corner, kSize, filled >= kHealthPerHeart ? kHeart : kHeartEmpty);
        if (filled == 1) {  // half: a full heart, cut off down the middle
            BeginScissorMode(left, top, kSize / 2, kSize);
            drawHeart(corner, kSize, kHeart);
            EndScissorMode();
        }
    }
}

void Game::drawLevelStatus() const {
    const auto drawRight = [](const char* text, int y) {
        DrawText(text, GetScreenWidth() - MeasureText(text, 22) - 14, y, 22, RAYWHITE);
    };
    drawRight(TextFormat("Level %d of %d", campaign_.levelNumber(), campaign_.levelCount()), 12);
    drawRight(TextFormat("Slimes left: %d", static_cast<int>(world().enemies().size())), 40);
}

// The last seconds are larger and on red, and jump a little as each one starts.
void Game::drawCountdown() const {
    if (world().map().timeLimit() == 0.0f) return;
    const float left = world().timeLeft();
    const int seconds = static_cast<int>(std::ceil(left));  // rounded up, so 0 means time is up
    const bool hurry = seconds <= World::kLastSeconds;
    const bool jump = hurry && static_cast<float>(seconds) - left < 0.15f;

    constexpr int kTop = 8;
    constexpr int kWidth = 110;
    const int fontSize = jump ? 70 : hurry ? 60 : 40;
    DrawRectangle((GetScreenWidth() - kWidth) / 2, kTop, kWidth, fontSize + 8,
                  Fade(hurry ? kHeart : BLACK, 0.6f));  // see-through: an enemy may be behind it
    drawCenteredText(hurry ? TextFormat("%d", seconds) : TextFormat("%d:%02d", seconds / 60, seconds % 60),
                     kTop + 6, fontSize, RAYWHITE);
}

void Game::drawMenuScreen() const {
    drawBackdrop({12, 10, 24, 200});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("Dungeon", middle - 180, 84, kPlayerBody);
    drawOption(0, "Start", marked_ == 0);
    if (kOptions > 1) drawOption(1, "Exit", marked_ == 1);
    drawCenteredText(TextFormat("%s    %s", kMenuKeys, muteHint()),
                     GetScreenHeight() - 40, 18, Fade(RAYWHITE, 0.7f));
}

void Game::drawPauseScreen() const {
    drawBackdrop({12, 10, 24, 200});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("Paused", middle - 162, 60, RAYWHITE);
    drawCenteredText(TextFormat("Esc: continue    %s", muteHint()), middle - 96, 24, kWarning);
    drawOption(0, "Go back to the menu", marked_ == 0);
    if (kOptions > 1) drawOption(1, "Quit", marked_ == 1);
    const int below = static_cast<int>(optionBox(kOptions).y);  // where one more option would be
    drawCenteredText("If you leave, you start again at level 1", below, 18, RAYWHITE);
}

void Game::drawDeathScreen() const {
    drawBackdrop({40, 6, 14, 190});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("You died", middle - 70, 72, kHeart);
    drawCenteredText(TextFormat("R or Enter: try again    %s", kLeaveKey), middle + 24, 24, RAYWHITE);
}

void Game::drawTimeUpScreen() const {
    drawBackdrop({48, 32, 6, 190});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("Time's up", middle - 70, 72, kWarning);
    drawCenteredText(TextFormat("R or Enter: try again    %s", kLeaveKey), middle + 24, 24, RAYWHITE);
}

void Game::drawUpgradeScreen() const {
    drawBackdrop({12, 10, 24, 200});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText(TextFormat("Level %d cleared", campaign_.levelNumber()), middle - 190, 52, RAYWHITE);
    drawCenteredText("Press 1 or 2. The slimes get the same kind of upgrade.", middle - 116, 22,
                     RAYWHITE);

    const auto hearts = [](int health) { return static_cast<double>(health) / kHealthPerHeart; };
    const Upgrades& now = campaign_.upgrades();
    const Upgrades health = now.with(Upgrade::Health);
    const Upgrades damage = now.with(Upgrade::Damage);
    constexpr int kGap = 30;
    const int left = GetScreenWidth() / 2 - kCardWidth - kGap / 2;
    const int top = middle - 60;

    drawCard(left, top, "1  More health", kHeart,
             TextFormat("You: %g -> %g hearts", hearts(now.player().maxHealth),
                        hearts(health.player().maxHealth)),
             TextFormat("Slimes: %d -> %d health", now.enemy().maxHealth, health.enemy().maxHealth));
    drawCard(left + kCardWidth + kGap, top, "2  More damage", kBlade,
             TextFormat("Your hits: %d -> %d damage", now.player().damage, damage.player().damage),
             TextFormat("Slime hits: %g -> %g hearts", hearts(now.enemy().damage),
                        hearts(damage.enemy().damage)));
}

void Game::drawWinScreen() const {
    drawBackdrop({8, 26, 22, 200});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("You won!", middle - 90, 72, kWarning);
    drawCenteredText(TextFormat("All %d levels cleared", campaign_.levelCount()), middle, 28, RAYWHITE);
    drawCenteredText(TextFormat("R or Enter: play again    %s", kLeaveKey), middle + 50, 24, RAYWHITE);
}

void Game::drawDebugText() const {
    const Player& player = world().player();
    const Vec2 pos = player.center();
    const Vec2 vel = player.velocity();
    const int top = GetScreenHeight() - 130;  // clear of every screen but the note on the pause
    DrawRectangle(8, top, 300, 96, Fade(BLACK, 0.7f));
    DrawText(TextFormat("%d fps  %.2f ms", GetFPS(), static_cast<double>(GetFrameTime()) * 1000.0),
             16, top + 8, 18, GREEN);
    const TilePos tile = TileMap::tileHolding(pos);
    DrawText(TextFormat("tile  %d, %d", tile.col, tile.row), 16, top + 36, 18, RAYWHITE);
    DrawText(TextFormat("vel   %.0f, %.0f", static_cast<double>(vel.x), static_cast<double>(vel.y)),
             16, top + 64, 18, RAYWHITE);
}
