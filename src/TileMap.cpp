#include "TileMap.h"

#include <fstream>
#include <stdexcept>
#include <string>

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

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        const int row = map.height_;
        const std::string where = "map row " + std::to_string(row + 1);
        const int lineWidth = static_cast<int>(line.size());
        if (row == 0) map.width_ = lineWidth;
        if (lineWidth != map.width_) {
            throw std::runtime_error(where + " is " + std::to_string(lineWidth) +
                                     " tiles wide, expected " + std::to_string(map.width_));
        }

        for (int col = 0; col < lineWidth; ++col) {
            const char c = line[static_cast<std::size_t>(col)];
            const Vec2 tileCenter{(static_cast<float>(col) + 0.5f) * kTileSize,
                                  (static_cast<float>(row) + 0.5f) * kTileSize};
            switch (c) {
                case '#': map.tiles_.push_back(Tile::Wall); break;
                case '~': map.tiles_.push_back(Tile::Water); break;
                case '.': map.tiles_.push_back(Tile::Floor); break;
                case '@':
                    if (hasSpawn) throw std::runtime_error(where + " has a second player spawn '@'");
                    hasSpawn = true;
                    map.tiles_.push_back(Tile::Floor);
                    map.playerSpawn_ = tileCenter;
                    break;
                case 's':
                case 'S':
                    map.tiles_.push_back(Tile::Floor);
                    map.enemySpawns_.push_back(
                        {tileCenter, c == 'S' ? EnemyKind::SwordSlime : EnemyKind::Slime});
                    break;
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

Tile TileMap::at(int col, int row) const {
    if (col < 0 || row < 0 || col >= width_ || row >= height_) return Tile::Wall;
    return tiles_[static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) +
                  static_cast<std::size_t>(col)];
}
