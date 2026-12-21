#include "Collision.h"

#include <cmath>

namespace {

constexpr float kTile = static_cast<float>(TileMap::kTileSize);

// First and last tile covered by the span [lo, hi] on one axis.
int firstTile(float lo) { return static_cast<int>(std::floor(lo / kTile)); }
int lastTile(float hi) { return static_cast<int>(std::ceil(hi / kTile)) - 1; }

// Slides the span [pos, pos + size] by `delta` along one axis, through the
// lanes (rows or columns) crossFirst..crossLast. solid(along, cross) looks up
// a tile. Returns true if a tile stopped it.
template <typename SolidFn>
bool sweepAxis(float& pos, float size, float delta, int crossFirst, int crossLast, SolidFn solid) {
    auto blocked = [&](int along) {
        for (int cross = crossFirst; cross <= crossLast; ++cross) {
            if (solid(along, cross)) return true;
        }
        return false;
    };

    // Find the end tile from the exact value we store. Adding in another order
    // rounds differently, so a box could end up inside a wall it never "hit".
    const float next = pos + delta;

    if (delta > 0.0f) {
        const int end = lastTile(next + size);
        for (int tile = lastTile(pos + size) + 1; tile <= end; ++tile) {
            if (blocked(tile)) {
                pos = static_cast<float>(tile) * kTile - size;
                return true;
            }
        }
    } else if (delta < 0.0f) {
        const int end = firstTile(next);
        for (int tile = firstTile(pos) - 1; tile >= end; --tile) {
            if (blocked(tile)) {
                pos = static_cast<float>(tile + 1) * kTile;
                return true;
            }
        }
    }
    pos = next;
    return false;
}

}  // namespace

MoveResult moveAndCollide(Rect box, Vec2 delta, const TileMap& map) {
    MoveResult result{.box = box};
    Rect& b = result.box;

    result.hitX = sweepAxis(b.x, b.w, delta.x, firstTile(b.y), lastTile(b.y + b.h),
                            [&](int col, int row) { return map.isSolid(col, row); });
    result.hitY = sweepAxis(b.y, b.h, delta.y, firstTile(b.x), lastTile(b.x + b.w),
                            [&](int row, int col) { return map.isSolid(col, row); });
    return result;
}
