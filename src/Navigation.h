#pragma once

#include "Geometry.h"
#include "TileMap.h"

#include <vector>

// Finding the way through a map. Water and walls are both solid to walk through,
// but only walls block sight.

// Whether a square of `size` can slide straight from centre `from` to centre `to`
// without overlapping a solid tile. Sharing an edge is not overlapping, as in
// Geometry.h.
bool canWalkStraight(const TileMap& map, Vec2 from, Vec2 to, float size);

// Whether a thin line between two points crosses no wall. Water does not block
// sight.
bool canSee(const TileMap& map, Vec2 from, Vec2 to);

// A*: the centres of the tiles on a shortest route, from the tile holding `from`
// to the tile holding `to`, both included. Eight directions, never diagonally past
// a solid tile (both side tiles must be free). Empty if there is no route or either
// end is solid.
std::vector<Vec2> findPath(const TileMap& map, Vec2 from, Vec2 to);
