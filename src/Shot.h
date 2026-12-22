#pragma once

#include "Geometry.h"
#include "TileMap.h"

// What a spitter spits. Flies in a straight line until it hits a wall or the player.
// Water does not stop it, just as it does not block sight.
class Shot {
public:
    static constexpr float kSize = 10.0f;    // px across
    static constexpr float kSpeed = 130.0f;  // px/s, slower than the player

    // `direction` is a unit vector.
    Shot(Vec2 center, Vec2 direction, int damage)
        : center_(center), previousCenter_(center), direction_(direction), damage_(damage) {}

    void update(float dt) {
        previousCenter_ = center_;
        center_ = center_ + velocity() * dt;
    }

    // A shot is spent once its middle is inside a wall. It moves about 2 px per step, so
    // it cannot skip one.
    bool isInWall(const TileMap& map) const {
        const TilePos tile = TileMap::tileHolding(center_);
        return map.at(tile.col, tile.row) == Tile::Wall;
    }

    Vec2 center() const { return center_; }
    // Whether it touches a body `size` across. Both count as round, the way they are drawn:
    // as squares they would meet at the corners while there is still air between them.
    bool touches(Vec2 body, float size) const {
        return length(body - center_) < (kSize + size) / 2;
    }
    Vec2 velocity() const { return direction_ * kSpeed; }
    Vec2 direction() const { return direction_; }
    int damage() const { return damage_; }

    Vec2 renderCenter(float alpha) const { return lerp(previousCenter_, center_, alpha); }

private:
    Vec2 center_;
    Vec2 previousCenter_;
    Vec2 direction_;
    int damage_;
};
