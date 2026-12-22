#include "Navigation.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <queue>
#include <tuple>

namespace {

constexpr float kTile = static_cast<float>(TileMap::kTileSize);

// ---- Straight lines ----

// Whether the line passes through the inside of `box`. Running along an edge or
// touching a corner does not count.
bool passesThrough(Vec2 from, Vec2 to, Rect box) {
    // The part of the line inside the box, where 0 is its start and 1 is its end.
    // Each axis cuts it down to the part between the box's two sides.
    float enter = 0.0f;
    float leave = 1.0f;
    const auto cut = [&](float start, float end, float low, float high) {
        const float delta = end - start;
        if (delta == 0.0f) {  // never crosses a side: always between them or never
            if (start <= low || start >= high) leave = 0.0f;
            return;
        }
        const float atLow = (low - start) / delta;
        const float atHigh = (high - start) / delta;
        enter = std::max(enter, std::min(atLow, atHigh));
        leave = std::min(leave, std::max(atLow, atHigh));
    };
    cut(from.x, to.x, box.x, box.x + box.w);
    cut(from.y, to.y, box.y, box.y + box.h);
    return enter < leave;
}

// Whether the line misses every tile for which blocks(col, row) is true, each
// grown by `margin` on all four sides.
//
// Growing the tiles is the same as sliding a square of twice the margin: the
// square overlaps a tile exactly when its centre is inside the grown tile.
template <typename BlocksFn>
bool isLineClear(Vec2 from, Vec2 to, float margin, BlocksFn blocks) {
    const TilePos first = TileMap::tileHolding(
        {std::min(from.x, to.x) - margin, std::min(from.y, to.y) - margin});
    const TilePos last = TileMap::tileHolding(
        {std::max(from.x, to.x) + margin, std::max(from.y, to.y) + margin});

    for (int row = first.row; row <= last.row; ++row) {
        for (int col = first.col; col <= last.col; ++col) {
            if (!blocks(col, row)) continue;
            const Rect tile = squareAt(TileMap::tileCenter({col, row}), kTile + 2 * margin);

            // Joined to a blocking tile on the left or above. Otherwise a line
            // exactly along the edge they share would be inside neither of them.
            Rect wide = tile;
            Rect tall = tile;
            if (blocks(col - 1, row)) wide = {tile.x - kTile, tile.y, tile.w + kTile, tile.h};
            if (blocks(col, row - 1)) tall = {tile.x, tile.y - kTile, tile.w, tile.h + kTile};
            if (passesThrough(from, to, wide) || passesThrough(from, to, tall)) return false;
        }
    }
    return true;
}

// ---- Search ----

constexpr int kStraightCost = 10;
constexpr int kDiagonalCost = 14;  // 10 times the square root of 2, rounded
constexpr int kNotReached = std::numeric_limits<int>::max();

constexpr TilePos kSteps[] = {{1, 0}, {-1, 0}, {0, 1},  {0, -1},
                              {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

// What the way would cost on open floor: diagonal until lined up, then straight.
// Never more than the real cost, which is what makes the route A* finds a shortest one.
int estimateCost(TilePos from, TilePos to) {
    const int cols = std::abs(from.col - to.col);
    const int rows = std::abs(from.row - to.row);
    return kDiagonalCost * std::min(cols, rows) + kStraightCost * std::abs(cols - rows);
}

// A diagonal step needs both tiles beside it free, or the body would cut the
// corner. For a straight step those two are the ends of the step itself.
bool canStep(const TileMap& map, TilePos tile, TilePos step) {
    return !map.isSolid(tile.col + step.col, tile.row + step.row) &&
           !map.isSolid(tile.col + step.col, tile.row) &&
           !map.isSolid(tile.col, tile.row + step.row);
}

}  // namespace

bool canWalkStraight(const TileMap& map, Vec2 from, Vec2 to, float size) {
    return isLineClear(from, to, size / 2, [&](int col, int row) { return map.isSolid(col, row); });
}

bool canSee(const TileMap& map, Vec2 from, Vec2 to) {
    return isLineClear(from, to, 0.0f,
                       [&](int col, int row) { return map.at(col, row) == Tile::Wall; });
}

std::vector<Vec2> findPath(const TileMap& map, Vec2 from, Vec2 to) {
    const TilePos start = TileMap::tileHolding(from);
    const TilePos goal = TileMap::tileHolding(to);
    if (map.isSolid(start) || map.isSolid(goal)) return {};

    const auto index = [&](TilePos tile) {
        return static_cast<std::size_t>(tile.row * map.width() + tile.col);
    };
    const auto tileCount = static_cast<std::size_t>(map.width() * map.height());
    std::vector<int> cost(tileCount, kNotReached);  // cheapest way found from the start
    std::vector<TilePos> cameFrom(tileCount);       // the tile before it on that way

    // Tiles to look at, the most promising first: total cost if the estimate is
    // right, then row and column, so that ties always go the same way. A tile can be
    // in here twice. The entry with the higher cost comes out later and changes nothing.
    using Candidate = std::tuple<int, int, int>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> open;
    cost[index(start)] = 0;
    open.emplace(estimateCost(start, goal), start.row, start.col);

    while (!open.empty()) {
        const auto [total, row, col] = open.top();
        open.pop();
        const TilePos tile{col, row};
        if (tile == goal) break;

        for (const TilePos step : kSteps) {
            if (!canStep(map, tile, step)) continue;
            const TilePos next{tile.col + step.col, tile.row + step.row};
            const bool diagonal = step.col != 0 && step.row != 0;
            const int nextCost = cost[index(tile)] + (diagonal ? kDiagonalCost : kStraightCost);
            if (nextCost >= cost[index(next)]) continue;
            cost[index(next)] = nextCost;
            cameFrom[index(next)] = tile;
            open.emplace(nextCost + estimateCost(next, goal), next.row, next.col);
        }
    }
    if (cost[index(goal)] == kNotReached) return {};

    // Walk back from the goal, then turn it around.
    std::vector<Vec2> path{TileMap::tileCenter(goal)};
    TilePos tile = goal;
    while (tile != start) {
        tile = cameFrom[index(tile)];
        path.push_back(TileMap::tileCenter(tile));
    }
    std::reverse(path.begin(), path.end());
    return path;
}
