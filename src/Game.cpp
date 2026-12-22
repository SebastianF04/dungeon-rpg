#include "Game.h"

#include <algorithm>
#include <cmath>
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
constexpr Color kWarning{255, 196, 64, 255};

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
        // A bold "!" above the head: the player's cue to back off or strike first.
        const float top = center.y - Enemy::kSize / 2 - 24;
        DrawRectangleV({center.x - 2, top}, {4, 9}, kWarning);
        DrawRectangleV({center.x - 2, top + 11}, {4, 4}, kWarning);
    } else {
        drawBlade(center, enemy.aim(), 1.0f, kReach * 0.7f, kBlade);  // held low
    }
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
    const float top = enemy.center().y - Enemy::kSize / 2 - 36;  // clear of the "!"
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
    DrawRectangle(x, y, kCardWidth, kCardHeight, Color{34, 30, 48, 255});
    DrawRectangleLinesEx({static_cast<float>(x), static_cast<float>(y), kCardWidth, kCardHeight}, 3.0f,
                         color);
    DrawText(title, x + 20, y + 20, 30, color);
    DrawText(you, x + 20, y + 78, 20, RAYWHITE);
    DrawText(slimes, x + 20, y + 116, 20, kWarning);
}

// Keeps the view inside the map on one axis, or centres a map smaller than it.
float clampView(float target, float viewSize, float mapSize) {
    if (mapSize <= viewSize) return mapSize / 2;
    return std::clamp(target, viewSize / 2, mapSize - viewSize / 2);
}

}  // namespace

Game::Game(std::vector<TileMap> levels) : campaign_(std::move(levels)) {}

PlayerInput Game::readKeyboard() {
    PlayerInput input;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) input.move.x -= 1;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) input.move.x += 1;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) input.move.y -= 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) input.move.y += 1;
    input.attack = IsKeyPressed(KEY_SPACE);
    return input;
}

void Game::handleKeys() {
    if (IsKeyPressed(KEY_TAB)) debug_ = !debug_;

    // Never Space: a player still mashing attack would skip the screen.
    const bool again = IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER);
    switch (campaign_.phase()) {
        case Campaign::Phase::Playing: break;
        case Campaign::Phase::Dead:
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
    drawEnemies();
    drawPlayer();
    drawEnemySwords();
    if (debug_) drawDebugWorld();
    EndMode2D();

    drawHearts();
    drawLevelStatus();
    if (debug_) drawDebugText();
    switch (campaign_.phase()) {
        case Campaign::Phase::Playing:
            DrawText("WASD / arrows: move    Space: attack    Tab: debug    Esc: quit", 12,
                     GetScreenHeight() - 28, 18, Fade(RAYWHITE, 0.7f));
            break;
        case Campaign::Phase::Dead: drawDeathScreen(); break;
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

void Game::drawEnemies() const {
    for (const Enemy& enemy : world().enemies()) {
        const Vec2 center = enemy.renderCenter(world().alpha());
        const float radius = Enemy::kSize / 2;

        const bool hasSword = enemy.kind() == EnemyKind::SwordSlime;

        drawShadow(center, radius);
        DrawCircleV(toRaylib(center), radius,
                    enemy.isHurt() ? RAYWHITE : hasSword ? kSwordSlime : kSlime);
        DrawCircleV(toRaylib(center + Vec2{-3.5f, -1.0f}), 2.0f, kEye);
        DrawCircleV(toRaylib(center + Vec2{3.5f, -1.0f}), 2.0f, kEye);

        // Health bar, once it has been hit.
        if (enemy.health() < enemy.maxHealth()) {
            const float left = static_cast<float>(enemy.health()) / static_cast<float>(enemy.maxHealth());
            const Vector2 corner{center.x - radius, center.y - radius - 7};
            DrawRectangleV(corner, {Enemy::kSize, 3}, Fade(BLACK, 0.6f));
            DrawRectangleV(corner, {Enemy::kSize * left, 3}, RED);
        }
    }
}

// After every body, so that nobody standing in front can hide the warning.
void Game::drawEnemySwords() const {
    for (const Enemy& enemy : world().enemies()) {
        if (enemy.kind() == EnemyKind::SwordSlime) {
            drawEnemySword(enemy, enemy.renderCenter(world().alpha()));
        }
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
        DrawCircleLinesV(toRaylib(enemy.center()), Enemy::kSightRange, Fade(RED, 0.6f));
    }
    for (const Enemy& enemy : world().enemies()) drawEnemyThoughts(enemy);
    DrawLineV(toRaylib(player.center()), toRaylib(player.center() + player.velocity() * 0.2f), YELLOW);
}

void Game::drawHearts() const {
    constexpr int kSize = 26;
    constexpr int kTop = 12;
    const Player& player = world().player();
    for (int i = 0; i < player.maxHealth() / kHealthPerHeart; ++i) {
        const int left = 12 + i * (kSize + 6);
        const Vector2 corner{static_cast<float>(left), static_cast<float>(kTop)};
        const int filled = player.health() - i * kHealthPerHeart;  // of this heart

        drawHeart(corner, kSize, filled >= kHealthPerHeart ? kHeart : kHeartEmpty);
        if (filled == 1) {  // half: a full heart, cut off down the middle
            BeginScissorMode(left, kTop, kSize / 2, kSize);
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

void Game::drawDeathScreen() const {
    drawBackdrop({40, 6, 14, 190});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("You died", middle - 70, 72, kHeart);
    drawCenteredText("R or Enter: try again    Esc: quit", middle + 24, 24, RAYWHITE);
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
    drawCenteredText("R or Enter: play again    Esc: quit", middle + 50, 24, RAYWHITE);
}

void Game::drawDebugText() const {
    const Player& player = world().player();
    const Vec2 pos = player.center();
    const Vec2 vel = player.velocity();
    DrawRectangle(8, 48, 300, 96, Fade(BLACK, 0.7f));
    DrawText(TextFormat("%d fps  %.2f ms", GetFPS(), static_cast<double>(GetFrameTime()) * 1000.0),
             16, 56, 18, GREEN);
    const TilePos tile = TileMap::tileHolding(pos);
    DrawText(TextFormat("tile  %d, %d", tile.col, tile.row), 16, 84, 18, RAYWHITE);
    DrawText(TextFormat("vel   %.0f, %.0f", static_cast<double>(vel.x), static_cast<double>(vel.y)),
             16, 112, 18, RAYWHITE);
}
