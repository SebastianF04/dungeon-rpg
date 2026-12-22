#pragma once

#include "Geometry.h"

#include <filesystem>
#include <istream>
#include <vector>

enum class Tile { Floor, Wall, Water };

enum class EnemyKind { Slime, SwordSlime, Charger, Spitter };

// A place in the grid, counted from the top left.
struct TilePos {
    int col = 0;
    int row = 0;

    bool operator==(const TilePos&) const = default;
};

struct EnemySpawn {
    Vec2 center;
    EnemyKind kind;
};

// A grid of tiles loaded from a text file:
//   #  wall     .  floor     ~  water (blocks movement)     @  player spawn
//   s  slime    S  sword slime    c  charger    p  spitter
// The first line can be a time limit in whole seconds, like "time 90".
class TileMap {
public:
    static constexpr int kTileSize = 32;

    // Both throw std::runtime_error naming the line and column of a mistake.
    static TileMap fromFile(const std::filesystem::path& path);
    static TileMap fromStream(std::istream& in);

    // The tile holding a point. On a shared edge that is the right or lower one.
    static TilePos tileHolding(Vec2 point);
    static Vec2 tileCenter(TilePos tile);

    int width() const { return width_; }
    int height() const { return height_; }

    // Anything outside the map counts as Wall, so nothing can leave it.
    Tile at(int col, int row) const;
    bool isSolid(int col, int row) const { return at(col, row) != Tile::Floor; }
    bool isSolid(TilePos tile) const { return isSolid(tile.col, tile.row); }

    // World position of the centre of the spawn tile.
    Vec2 playerSpawn() const { return playerSpawn_; }
    const std::vector<EnemySpawn>& enemySpawns() const { return enemySpawns_; }
    float timeLimit() const { return timeLimit_; }  // seconds, 0 for no limit

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Tile> tiles_;  // row-major
    Vec2 playerSpawn_;
    std::vector<EnemySpawn> enemySpawns_;
    float timeLimit_ = 0.0f;
};
