#include "TileMap.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

// Reads the seconds from a line like "time 90".
float parseTimeLimit(const std::string& line) {
    std::istringstream in(line);
    std::string word;
    std::string extra;
    int seconds = 0;
    in >> word >> seconds;
    // Reading `extra` works only if something follows the number, like the s in "90s".
    if (word != "time" || !in || seconds <= 0 || in >> extra) {
        throw std::runtime_error("bad time limit '" + line +
                                 "', expected whole seconds above zero, like 'time 90'");
    }
    return static_cast<float>(seconds);
}

}  // namespace

TileMap TileMap::fromFile(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open map " + path.string());
    try {
        return fromStream(in);
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

TileMap TileMap::fromStream(std::istream& in) {
    TileMap map;
    bool hasSpawn = false;
    std::string line;
    int lineNumber = 0;

    while (std::getline(in, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        // Above the map and only once: further down, "time" is a row of unknown tiles.
        if (map.height_ == 0 && map.timeLimit_ == 0.0f && line.starts_with("time")) {
            map.timeLimit_ = parseTimeLimit(line);
            continue;
        }

        const int row = map.height_;
        const std::string where = "map line " + std::to_string(lineNumber);
        const int lineWidth = static_cast<int>(line.size());
        if (row == 0) map.width_ = lineWidth;
        if (lineWidth != map.width_) {
            throw std::runtime_error(where + " is " + std::to_string(lineWidth) +
                                     " tiles wide, expected " + std::to_string(map.width_));
        }

        for (int col = 0; col < lineWidth; ++col) {
            const char c = line[static_cast<std::size_t>(col)];
            const Vec2 center = tileCenter({col, row});
            const auto addEnemy = [&](EnemyKind kind) {
                map.tiles_.push_back(Tile::Floor);
                map.enemySpawns_.push_back({center, kind});
            };
            switch (c) {
                case '#': map.tiles_.push_back(Tile::Wall); break;
                case '~': map.tiles_.push_back(Tile::Water); break;
                case '.': map.tiles_.push_back(Tile::Floor); break;
                case '@':
                    if (hasSpawn) throw std::runtime_error(where + " has a second player spawn '@'");
                    hasSpawn = true;
                    map.tiles_.push_back(Tile::Floor);
                    map.playerSpawn_ = center;
                    break;
                case 's': addEnemy(EnemyKind::Slime); break;
                case 'S': addEnemy(EnemyKind::SwordSlime); break;
                case 'c': addEnemy(EnemyKind::Charger); break;
                case 'p': addEnemy(EnemyKind::Spitter); break;
                default:
                    throw std::runtime_error(where + ", column " + std::to_string(col + 1) +
                                             ": unknown tile '" + c + "'");
            }
        }
        ++map.height_;
    }

    if (map.height_ == 0) throw std::runtime_error("map is empty");
    if (!hasSpawn) throw std::runtime_error("map has no player spawn '@'");
    return map;
}

TilePos TileMap::tileHolding(Vec2 point) {
    return {static_cast<int>(std::floor(point.x / kTileSize)),
            static_cast<int>(std::floor(point.y / kTileSize))};
}

Vec2 TileMap::tileCenter(TilePos tile) {
    return {(static_cast<float>(tile.col) + 0.5f) * kTileSize,
            (static_cast<float>(tile.row) + 0.5f) * kTileSize};
}

Tile TileMap::at(int col, int row) const {
    if (col < 0 || row < 0 || col >= width_ || row >= height_) return Tile::Wall;
    return tiles_[static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) +
                  static_cast<std::size_t>(col)];
}
