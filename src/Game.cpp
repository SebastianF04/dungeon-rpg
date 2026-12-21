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

// Keeps the view inside the map on one axis, or centres a map smaller than it.
float clampView(float target, float viewSize, float mapSize) {
    if (mapSize <= viewSize) return mapSize / 2;
    return std::clamp(target, viewSize / 2, mapSize - viewSize / 2);
}

}  // namespace

Game::Game(TileMap map) : world_(std::move(map)) {}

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
    // Not Space: a player mashing attack would skip the death screen.
    if (isPlayerDead() && (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER))) world_.restart();
}

Camera2D Game::camera() const {
    const float screenW = static_cast<float>(GetScreenWidth());
    const float screenH = static_cast<float>(GetScreenHeight());
    const Vec2 focus = world_.player().renderCenter(world_.alpha());

    Camera2D cam{};
    cam.zoom = kZoom;
    cam.offset = {screenW / 2, screenH / 2};
    cam.target = {clampView(focus.x, screenW / kZoom, static_cast<float>(world_.map().width() * kTile)),
                  clampView(focus.y, screenH / kZoom, static_cast<float>(world_.map().height() * kTile))};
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
    if (debug_) drawDebugText();
    if (isPlayerDead()) {
        drawDeathScreen();
    } else {
        DrawText("WASD / arrows: move    Space: attack    Tab: debug    Esc: quit", 12,
                 GetScreenHeight() - 28, 18, Fade(RAYWHITE, 0.7f));
    }
}

void Game::drawMap() const {
    for (int row = 0; row < world_.map().height(); ++row) {
        for (int col = 0; col < world_.map().width(); ++col) {
            const int x = col * kTile;
            const int y = row * kTile;
            switch (world_.map().at(col, row)) {
                case Tile::Floor:
                    DrawRectangle(x, y, kTile, kTile, (row + col) % 2 == 0 ? kFloorA : kFloorB);
                    break;
                case Tile::Water:
                    DrawRectangle(x, y, kTile, kTile, kWater);
                    break;
                case Tile::Wall:
                    DrawRectangle(x, y, kTile, kTile, kWallTop);
                    // A darker front face where the wall meets open space below.
                    if (world_.map().at(col, row + 1) != Tile::Wall) {
                        DrawRectangle(x, y + kTile / 2, kTile, kTile / 2, kWallFace);
                    }
                    break;
            }
        }
    }
}

void Game::drawEnemies() const {
    for (const Enemy& enemy : world_.enemies()) {
        const Vec2 center = enemy.renderCenter(world_.alpha());
        const float radius = Enemy::kSize / 2;

        const bool hasSword = enemy.kind() == EnemyKind::SwordSlime;

        drawShadow(center, radius);
        DrawCircleV(toRaylib(center), radius,
                    enemy.isHurt() ? RAYWHITE : hasSword ? kSwordSlime : kSlime);
        DrawCircleV(toRaylib(center + Vec2{-3.5f, -1.0f}), 2.0f, kEye);
        DrawCircleV(toRaylib(center + Vec2{3.5f, -1.0f}), 2.0f, kEye);

        // Health bar, once it has been hit.
        if (enemy.health() < Enemy::kMaxHealth) {
            const float left = static_cast<float>(enemy.health()) / Enemy::kMaxHealth;
            const Vector2 corner{center.x - radius, center.y - radius - 7};
            DrawRectangleV(corner, {Enemy::kSize, 3}, Fade(BLACK, 0.6f));
            DrawRectangleV(corner, {Enemy::kSize * left, 3}, RED);
        }
    }
}

// After every body, so that nobody standing in front can hide the warning.
void Game::drawEnemySwords() const {
    for (const Enemy& enemy : world_.enemies()) {
        if (enemy.kind() == EnemyKind::SwordSlime) {
            drawEnemySword(enemy, enemy.renderCenter(world_.alpha()));
        }
    }
}

void Game::drawPlayer() const {
    const Player& player = world_.player();
    const Vec2 center = player.renderCenter(world_.alpha());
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
    const Player& player = world_.player();
    for (int row = 0; row < world_.map().height(); ++row) {
        for (int col = 0; col < world_.map().width(); ++col) {
            if (world_.map().isSolid(col, row)) {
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
    for (const Enemy& enemy : world_.enemies()) {
        drawOutline(enemy.hitbox(), RED);
        if (const auto sword = enemy.swordHitbox()) drawOutline(*sword, ORANGE);
        DrawCircleLinesV(toRaylib(enemy.center()), Enemy::kSightRange, Fade(RED, 0.6f));
    }
    DrawLineV(toRaylib(player.center()), toRaylib(player.center() + player.velocity() * 0.2f), YELLOW);
}

void Game::drawHearts() const {
    constexpr float kSize = 26.0f;
    for (int i = 0; i < Player::kMaxHealth; ++i) {
        const Vector2 corner{12.0f + static_cast<float>(i) * (kSize + 6), 12.0f};
        drawHeart(corner, kSize, i < world_.player().health() ? kHeart : kHeartEmpty);
    }
}

void Game::drawDeathScreen() const {
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{40, 6, 14, 190});
    const int middle = GetScreenHeight() / 2;
    drawCenteredText("You died", middle - 70, 72, kHeart);
    drawCenteredText("R or Enter: try again    Esc: quit", middle + 24, 24, RAYWHITE);
}

void Game::drawDebugText() const {
    const Player& player = world_.player();
    const Vec2 pos = player.center();
    const Vec2 vel = player.velocity();
    DrawRectangle(8, 48, 300, 124, Fade(BLACK, 0.7f));
    DrawText(TextFormat("%d fps  %.2f ms", GetFPS(), static_cast<double>(GetFrameTime()) * 1000.0),
             16, 56, 18, GREEN);
    DrawText(TextFormat("tile  %d, %d", static_cast<int>(std::floor(pos.x / kTile)),
                        static_cast<int>(std::floor(pos.y / kTile))),
             16, 84, 18, RAYWHITE);
    DrawText(TextFormat("vel   %.0f, %.0f", static_cast<double>(vel.x), static_cast<double>(vel.y)),
             16, 112, 18, RAYWHITE);
    DrawText(TextFormat("enemies  %d", static_cast<int>(world_.enemies().size())), 16, 140, 18,
             RAYWHITE);
}
