#pragma once

#include "Geometry.h"
#include "TileMap.h"

struct MoveResult {
    Rect box;           // where the box ended up
    bool hitX = false;  // stopped by a tile while moving horizontally
    bool hitY = false;  // stopped by a tile while moving vertically
};

// Moves `box` by `delta`, stopping flush against solid tiles. X is resolved
// before Y, which is what lets you slide along a wall when moving diagonally.
// Every tile crossed on each axis is checked, so fast movers cannot tunnel.
// `box` must not start inside a solid tile.
MoveResult moveAndCollide(Rect box, Vec2 delta, const TileMap& map);
