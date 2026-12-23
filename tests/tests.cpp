// Logic tests. No framework: CHECK records a failure and carries on.
#include "Campaign.h"
#include "Collision.h"
#include "Enemy.h"
#include "Event.h"
#include "FixedTimestep.h"
#include "Navigation.h"
#include "Player.h"
#include "Sounds.h"
#include "TileMap.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        ++checks;                                                         \
        if (!(cond)) {                                                    \
            ++failures;                                                   \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                 \
    } while (0)

bool near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

TileMap parse(const std::string& text) {
    std::istringstream in(text);
    return TileMap::fromStream(in);
}

std::string parseError(const std::string& text) {
    try {
        parse(text);
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return "";
}

constexpr float kDt = 1.0f / 60.0f;

// 5x5 tiles, open 3x3 middle: free space runs from 32 to 128 on both axes.
const char* const kBoxRoom =
    "#####\n"
    "#...#\n"
    "#.@.#\n"
    "#...#\n"
    "#####\n";

const char* const kWallBetween =
    "#########\n"
    "#.......#\n"
    "#...#...#\n"
    "#.s.#.@.#\n"
    "#########\n";

void testMapLoading() {
    const TileMap map = parse("####\r\n#@~#\r\n####\r\n");  // Windows line endings
    CHECK(map.width() == 4);
    CHECK(map.height() == 3);
    CHECK(map.at(1, 1) == Tile::Floor);
    CHECK(map.at(2, 1) == Tile::Water);
    CHECK(map.isSolid(2, 1));
    CHECK(near(map.playerSpawn().x, 48) && near(map.playerSpawn().y, 48));
    CHECK(map.at(-1, 0) == Tile::Wall);
    CHECK(map.at(0, 99) == Tile::Wall);

    // Exactly one past each edge, on a map with no border walls.
    const TileMap open = parse("@.\n..\n");
    CHECK(open.at(2, 0) == Tile::Wall);
    CHECK(open.at(0, 2) == Tile::Wall);
}

void testMapErrors() {
    CHECK(parseError("") == "map is empty");
    CHECK(parseError("...\n") == "map has no player spawn '@'");
    CHECK(parseError("@.@\n") == "map line 1 has a second player spawn '@'");
    CHECK(parseError("@..\n..\n") == "map line 2 is 2 tiles wide, expected 3");
    CHECK(parseError("@.\n.x\n") == "map line 2, column 2: unknown tile 'x'");
}

void testEnemySpawns() {
    const TileMap map = parse("@.s\nScp\n");
    CHECK(map.enemySpawns().size() == 4);
    const EnemySpawn first = map.enemySpawns()[0];
    const EnemySpawn second = map.enemySpawns()[1];
    CHECK(near(first.center.x, 80) && near(first.center.y, 16) && first.kind == EnemyKind::Slime);
    CHECK(near(second.center.x, 16) && near(second.center.y, 48));
    CHECK(second.kind == EnemyKind::SwordSlime);
    CHECK(map.enemySpawns()[2].kind == EnemyKind::Charger);
    CHECK(map.enemySpawns()[3].kind == EnemyKind::Spitter);
    CHECK(map.at(2, 0) == Tile::Floor && map.at(1, 1) == Tile::Floor && map.at(2, 1) == Tile::Floor);
}

void testMapTimeLimit() {
    const TileMap map = parse("time 90\r\n@.s\r\n");
    CHECK(near(map.timeLimit(), 90));
    CHECK(map.height() == 1 && near(map.playerSpawn().y, 16));  // not a row of the map
    CHECK(near(parse("@.s\n").timeLimit(), 0));

    for (const std::string bad : {"time", "time 0", "time -5", "time 1.5", "time 90s", "time 9 0",
                                  "timer 90", "time 99999999999"}) {
        CHECK(parseError(bad + "\n@.s\n") ==
              "bad time limit '" + bad + "', expected whole seconds above zero, like 'time 90'");
    }
    // Only once, and only above the map.
    CHECK(parseError("time 90\ntime 80\n@.s\n") == "map line 2, column 1: unknown tile 't'");
    CHECK(parseError("@.s....\ntime 90\n") == "map line 2, column 1: unknown tile 't'");
}

void testOverlaps() {
    const Rect box{10, 10, 10, 10};
    CHECK(overlaps(box, {19, 19, 5, 5}) && overlaps({19, 19, 5, 5}, box));
    CHECK(overlaps(box, {12, 12, 2, 2}));    // fully inside
    CHECK(!overlaps(box, {20, 10, 5, 5}));   // sharing an edge
    CHECK(!overlaps(box, {10, 0, 10, 10}));
    CHECK(!overlaps(box, {12, 40, 5, 5}));   // lined up on one axis only
}

void testStopsFlushInEveryDirection() {
    const TileMap map = parse(kBoxRoom);
    const Rect box{70, 70, 20, 20};

    MoveResult r = moveAndCollide(box, {100, 0}, map);
    CHECK(r.hitX && !r.hitY && near(r.box.x, 108) && near(r.box.y, 70));
    r = moveAndCollide(box, {-100, 0}, map);
    CHECK(r.hitX && !r.hitY && near(r.box.x, 32));
    r = moveAndCollide(box, {0, 100}, map);
    CHECK(r.hitY && !r.hitX && near(r.box.y, 108));
    r = moveAndCollide(box, {0, -100}, map);
    CHECK(r.hitY && !r.hitX && near(r.box.y, 32));
}

void testFreeMoveIsExact() {
    const TileMap map = parse(kBoxRoom);
    const MoveResult r = moveAndCollide({70, 70, 20, 20}, {5, -7}, map);
    CHECK(!r.hitX && !r.hitY && near(r.box.x, 75) && near(r.box.y, 63));
}

void testNoTunnelling() {
    const TileMap map = parse("#######\n#@.#..#\n#######\n");
    const MoveResult r = moveAndCollide({40, 40, 16, 16}, {120, 0}, map);  // clears the wall
    CHECK(r.hitX && near(r.box.x, 96 - 16));
}

void testSlidesAlongWall() {
    const TileMap map = parse(kBoxRoom);
    Rect box{128 - 21.7f, 33, 21.7f, 21.7f};
    for (int i = 0; i < 50; ++i) {
        const MoveResult r = moveAndCollide(box, {3, 1}, map);
        CHECK(r.hitX && !r.hitY);
        box = r.box;
    }
    CHECK(near(box.y, 83));
    CHECK(near(box.x + box.w, 128));
}

// Y must be resolved from where X ended up, not from where the box started.
void testDiagonalMoveOntoCorner() {
    const TileMap map = parse("@....\n.....\n..#..\n.....\n");
    const MoveResult r = moveAndCollide({40, 40, 20, 20}, {10, 10}, map);
    CHECK(!r.hitX && r.hitY && near(r.box.x, 50) && near(r.box.y, 44));
}

// Regression: x + size + delta rounds to exactly 96, the wall's edge, but
// (x + delta) + size rounds to just past it. If the sweep uses the first and
// stores the second, the box is inside the wall: it snags, or walks through.
void testRoundingAtWallEdge() {
    const TileMap wide = parse("@..#..\n...#..\n...#..\n...#..\n");
    const TileMap tall = parse("@...\n....\n....\n####\n....\n....\n");
    const float size = 29.6005325f;
    const float start = 63.9013786f;
    const float step = 2.49809289f;

    Rect right = moveAndCollide({start, 30, size, size}, {step, 0}, wide).box;
    Rect down = moveAndCollide({30, start, size, size}, {0, step}, tall).box;
    const MoveResult slideDown = moveAndCollide(right, {0, 9}, wide);
    const MoveResult slideRight = moveAndCollide(down, {9, 0}, tall);
    CHECK(!slideDown.hitY && near(slideDown.box.y, 39));
    CHECK(!slideRight.hitX && near(slideRight.box.x, 39));

    for (int i = 0; i < 30; ++i) {
        right = moveAndCollide(right, {3, 0}, wide).box;
        down = moveAndCollide(down, {0, 3}, tall).box;
    }
    CHECK(near(right.x + right.w, 96));
    CHECK(near(down.y + down.h, 96));
}

void testTinyPushesNeverLeakIntoWall() {
    const TileMap map = parse(kBoxRoom);
    Rect box{108, 70, 20, 20};
    for (int i = 0; i < 5000; ++i) box = moveAndCollide(box, {0.01f, 0}, map).box;
    CHECK(near(box.x, 108));
}

void testPlayerSpeed() {
    const TileMap map = parse(
        "............\n............\n............\n............\n"
        "@...........\n............\n............\n............\n"
        "............\n............\n............\n............\n");
    Player straight(map.playerSpawn());
    Player diagonal(map.playerSpawn());
    for (int i = 0; i < 30; ++i) {
        straight.update({.move = {1, 0}}, map, kDt);
        diagonal.update({.move = {1, 1}}, map, kDt);
    }
    CHECK(near(straight.velocity().x, Player::kMaxSpeed));
    const Vec2 v = diagonal.velocity();
    CHECK(near(std::sqrt(v.x * v.x + v.y * v.y), Player::kMaxSpeed));

    for (int i = 0; i < 30; ++i) straight.update({}, map, kDt);
    CHECK(near(straight.velocity().x, 0));
    CHECK(near(straight.facing().x, 1) && near(straight.facing().y, 0));  // kept after stopping
}

void testPlayerStopsAtWall() {
    const TileMap map = parse(kBoxRoom);
    Player player(map.playerSpawn());
    for (int i = 0; i < 120; ++i) player.update({.move = {-1, 0}}, map, kDt);
    CHECK(near(player.hitbox().x, 32));
    CHECK(near(player.velocity().x, 0));

    for (int i = 0; i < 120; ++i) player.update({.move = {0, 1}}, map, kDt);
    CHECK(near(player.hitbox().y, 128 - Player::kSize));
    CHECK(near(player.velocity().y, 0));
}

// ---- Sword and enemies ----

constexpr double kStep = FixedTimestep::kStep;

// Presses attack for one step, then lets the swing and its cooldown finish.
void swingOnce(World& world) {
    world.update(kStep, {.attack = true});
    for (int i = 0; i < 24; ++i) world.update(kStep, {});
}

void testSwordFollowsFacingAndEnds() {
    const TileMap map = parse(kBoxRoom);
    Player player(map.playerSpawn());
    CHECK(!player.swordHitbox());

    player.update({.move = {-1, 0}, .attack = true}, map, kDt);
    CHECK(player.swordHitbox().has_value());
    if (const auto sword = player.swordHitbox()) {
        CHECK(near(centerOf(*sword).x, player.center().x - Player::kSwordOffset));
        CHECK(near(centerOf(*sword).y, player.center().y));
    }

    player.update({.move = {0, 1}}, map, kDt);  // turning waits for the swing to end
    CHECK(near(player.facing().x, -1));

    int activeSteps = 2;
    while (player.isSwinging() && activeSteps < 60) {
        player.update({.move = {0, 1}}, map, kDt);
        if (player.isSwinging()) ++activeSteps;
    }
    CHECK(activeSteps >= 9 && activeSteps <= 10);  // 0.15 s
    CHECK(near(player.facing().y, 1));
}

void testAttackCooldown() {
    const TileMap map = parse(kBoxRoom);
    Player player(map.playerSpawn());
    int swings = 0;
    for (int i = 0; i < 60; ++i) {  // mash every step for a second
        const bool before = player.isSwinging();
        player.update({.attack = true}, map, kDt);
        if (!before && player.isSwinging()) ++swings;
    }
    CHECK(swings == 3);  // at 0, 0.35 and 0.7 s
}

void testQuickPressIsNotLostOrRepeated() {
    World world(parse(kBoxRoom));
    world.update(kStep / 4, {.attack = true});  // too short a frame to run a step
    CHECK(!world.player().isSwinging());
    world.update(kStep, {});
    CHECK(world.player().isSwinging());

    for (int i = 0; i < 30; ++i) world.update(kStep, {});
    CHECK(!world.player().isSwinging());  // one press, one swing
}

void testEnemyChasesOnlyInSight() {
    const TileMap map = parse("@..............\n");
    const float y = 16;
    const Rect target = squareAt({16, y}, Player::kSize);

    Enemy inSight({16 + Enemy::kSightRange - 1, y});
    Enemy beyond({16 + Enemy::kSightRange + 1, y});
    for (int i = 0; i < 60; ++i) {
        inSight.update(target, map, kDt);
        beyond.update(target, map, kDt);
    }
    CHECK(near(inSight.center().x, 16 + Enemy::kSightRange - 1 - Enemy::kSpeed, 0.1f));
    CHECK(near(beyond.center().x, 16 + Enemy::kSightRange + 1));

    for (int i = 0; i < 300; ++i) inSight.update(target, map, kDt);
    CHECK(overlaps(inSight.hitbox(), target));  // reaches the player and stays there
    CHECK(inSight.center().x > target.x + target.w);
}

void testOneSwingHitsOnce() {
    World world(parse("#######\n#@s...#\n#######\n"));  // the player faces down at first
    world.update(kStep, {.move = {1, 0}});
    const float before = world.enemies()[0].center().x;
    swingOnce(world);
    CHECK(world.enemies().size() == 1);
    if (world.enemies().empty()) return;  // the checks below would read past the end
    CHECK(world.enemies()[0].health() == kEnemyBase.maxHealth - kPlayerBase.damage);
    CHECK(world.enemies()[0].center().x > before + 5);  // knocked away
}

int hitsNeeded(int health, int damage) { return (health + damage - 1) / damage; }

int hitsToKill(const Upgrades& upgrades) {
    return hitsNeeded(upgrades.enemy().maxHealth, upgrades.player().damage);
}

int hitsToDie(const Upgrades& upgrades) {
    return hitsNeeded(upgrades.player().maxHealth, upgrades.enemy().damage);
}

void testSlimeDiesAfterEnoughHits() {
    World world(parse("#######\n#@s...#\n#######\n"));
    world.update(kStep, {.move = {1, 0}});
    int swings = 0;
    while (!world.enemies().empty() && swings < 20) {
        for (int i = 0; i < 60; ++i) world.update(kStep, {});  // let it walk back
        swingOnce(world);
        ++swings;
    }
    CHECK(swings == hitsToKill({}));
}

void testSwordMissesBehind() {
    World world(parse("#######\n#..s@.#\n#######\n"));
    world.update(kStep, {.move = {1, 0}});
    swingOnce(world);
    CHECK(world.enemies()[0].health() == kEnemyBase.maxHealth);
}

void testSwordDoesNotReachThroughWall() {
    const TileMap map = parse("#####\n#@#.#\n#####\n");
    Player player(map.playerSpawn());
    Enemy slime({112, 48});
    // Both pressed against the wall between them.
    for (int i = 0; i < 60; ++i) player.update({.move = {1, 0}}, map, kDt);
    slime.push({-100, 0}, map);
    CHECK(near(player.hitbox().x + Player::kSize, 64));
    CHECK(near(slime.hitbox().x, 96));

    player.update({.attack = true}, map, kDt);
    CHECK(player.swordHitbox().has_value());
    if (const auto sword = player.swordHitbox()) CHECK(!overlaps(*sword, slime.hitbox()));
}

void testKnockbackStopsAtWall() {
    const TileMap map = parse(kBoxRoom);
    const Rect farAway{5000, 5000, 1, 1};
    Enemy enemy({110, 80});
    enemy.takeHit(1, {1, 0});
    for (int i = 0; i < 30; ++i) enemy.update(farAway, map, kDt);
    CHECK(near(enemy.hitbox().x + Enemy::kSize, 128));
    CHECK(!enemy.isHurt());
}

// ---- Player health, death and restart ----

// Stands still for `seconds` of game time.
void waitFor(World& world, double seconds) {
    const int steps = static_cast<int>(std::lround(seconds / kStep));
    for (int i = 0; i < steps; ++i) world.update(kStep, {});
}

const char* const kSlimeNextDoor = "########\n#@.s...#\n########\n";

void testPlayerHitIsBrieflyUnhittable() {
    const TileMap map = parse(kBoxRoom);
    Player player(map.playerSpawn());
    player.takeHit(1, {1, 0});
    player.takeHit(1, {1, 0});
    CHECK(player.health() == kPlayerBase.maxHealth - 1);
    CHECK(near(player.velocity().x, Player::kKnockbackSpeed));

    for (int i = 0; i < 50; ++i) player.update({}, map, kDt);
    player.takeHit(1, {});
    CHECK(player.health() == kPlayerBase.maxHealth - 1);  // 0.83 s: too soon
    for (int i = 0; i < 12; ++i) player.update({}, map, kDt);
    player.takeHit(1, {});
    CHECK(player.health() == kPlayerBase.maxHealth - 2);  // 1.03 s
}

void testSlimeTouchHurtsAndPushesAway() {
    World world(parse("########\n#..@.s.#\n########\n"));
    const float startX = world.player().center().x;
    CHECK(world.player().health() == kPlayerBase.maxHealth);
    for (int i = 0; i < 120 && !world.player().isHurt(); ++i) world.update(kStep, {});
    CHECK(world.player().health() == kPlayerBase.maxHealth - kEnemyBase.damage);
    waitFor(world, 0.3);
    CHECK(world.player().center().x < startX - 5);  // away from the slime on the right
}

void testStunnedSlimeCannotHurt() {
    World world(parse("####\n#@s#\n####\n"));  // the wall limits the knockback
    world.update(kStep, {.move = {1, 0}, .attack = true});  // hits before they touch
    CHECK(world.enemies().size() == 1 && world.enemies()[0].isHurt());
    for (int i = 0; i < 9; ++i) world.update(kStep, {.move = {1, 0}});  // run into it
    CHECK(world.enemies()[0].isHurt());
    CHECK(overlaps(world.enemies()[0].hitbox(), world.player().hitbox()));
    CHECK(world.player().health() == kPlayerBase.maxHealth);
}

// You swing at every moment before and after it arrives. When both would hit on the same
// step, only you do.
void testYourHitCountsFirst() {
    for (int wait = 0; wait < 20; ++wait) {
        World world(parse("#####\n#@s.#\n#####\n"));
        world.update(kStep, {.move = {1, 0}});
        for (int i = 0; i < wait; ++i) world.update(kStep, {});
        const bool tooLate = world.player().isHurt();
        world.update(kStep, {.attack = true});
        CHECK(world.enemies()[0].isHurt() || tooLate);
        CHECK(world.player().isHurt() == tooLate);
    }
}

void testDeathFreezesTheWorld() {
    World world(parse(kSlimeNextDoor));
    int steps = 0;
    while (!world.player().isDead() && steps < 3600) {
        world.update(kStep, {});
        ++steps;
    }
    CHECK(world.player().isDead());
    CHECK(world.player().health() == 0);
    CHECK(steps > 240);  // several hits at least a second apart

    const Vec2 player = world.player().center();
    const Vec2 enemy = world.enemies()[0].center();
    const float alpha = world.alpha();
    world.update(kStep / 3, {});
    CHECK(near(world.alpha(), alpha));  // or the frozen picture would tremble
    for (int i = 0; i < 60; ++i) world.update(kStep, {.move = {1, 0}, .attack = true});
    CHECK(near(world.player().center().x, player.x) && near(world.enemies()[0].center().x, enemy.x));
    CHECK(!world.player().isSwinging());
}

// ---- Sword slime ----

bool isInState(const Enemy& slime, const std::string& name) { return slime.stateName() == name; }

const char* const kSwordRoom = "##########\n#........#\n#@..S....#\n#........#\n##########\n";

// Runs until the slime raises its sword. False if it never does.
bool waitForWindUp(World& world) {
    for (int i = 0; i < 600; ++i) {
        if (world.enemies().empty()) return false;
        if (world.enemies()[0].isWindingUp()) return true;
        world.update(kStep, {});
    }
    return false;
}

void testSwordSlimeAttackCycle() {
    World world(parse(kSwordRoom));
    CHECK(waitForWindUp(world));
    const Enemy& slime = world.enemies()[0];
    const Vec2 stopped = slime.center();
    CHECK(!overlaps(slime.hitbox(), world.player().hitbox()));  // stops short of touching

    int windUp = 0, swing = 0, recover = 0;
    for (; slime.isWindingUp() && windUp < 100; ++windUp) {
        CHECK(!slime.swordHitbox() && world.player().health() == kPlayerBase.maxHealth);
        world.update(kStep, {});
    }
    for (; slime.isSwinging() && swing < 100; ++swing) world.update(kStep, {});
    CHECK(near(slime.center().x, stopped.x) && near(slime.center().y, stopped.y));
    CHECK(world.player().health() == kPlayerBase.maxHealth - kEnemyBase.damage);  // hit once
    CHECK(world.player().center().x < 48);                     // pushed away from it

    // The player was pushed back, so wait for the slime to start walking again.
    while (near(slime.center().x, stopped.x) && recover < 100) {
        world.update(kStep, {});
        ++recover;
    }
    CHECK(windUp >= 26 && windUp <= 28);    // 0.45 s
    CHECK(swing >= 8 && swing <= 10);       // 0.15 s
    CHECK(recover >= 35 && recover <= 39);  // 0.6 s
}

void testSteppingBackDodgesSwing() {
    World world(parse("############\n#...@..S...#\n############\n"));
    CHECK(waitForWindUp(world));
    for (int i = 0; i < 40; ++i) world.update(kStep, {.move = {-1, 0}});
    CHECK(world.player().health() == kPlayerBase.maxHealth);
}

void testSwordSlimeAimIsFixedDuringAttack() {
    World world(parse(kSwordRoom));
    CHECK(waitForWindUp(world));
    const Vec2 aim = world.enemies()[0].aim();
    for (int i = 0; i < 20; ++i) world.update(kStep, {.move = {0, 1}});
    CHECK(near(world.enemies()[0].aim().x, aim.x) && near(world.enemies()[0].aim().y, aim.y));
}

void testHittingCancelsAttack() {
    World world(parse(kSwordRoom));
    world.update(kStep, {.move = {1, 0}});  // face the slime
    CHECK(waitForWindUp(world));
    world.update(kStep, {.attack = true});
    CHECK(world.enemies()[0].isHurt() && !world.enemies()[0].isWindingUp());
    for (int i = 0; i < 40; ++i) {  // longer than the rest of the wind-up and swing
        world.update(kStep, {});
        CHECK(!world.enemies()[0].isSwinging());
    }
    CHECK(world.player().health() == kPlayerBase.maxHealth);
}

void testHitDuringSwing() {
    const TileMap map = parse(kBoxRoom);
    const Rect player = squareAt({96, 80}, Player::kSize);
    Enemy slime({64, 80}, EnemyKind::SwordSlime);
    for (int i = 0; i < 60 && !slime.isSwinging(); ++i) slime.update(player, map, kDt);
    CHECK(slime.isSwinging());
    slime.takeHit(1, {-1, 0});  // only a dash cannot be stopped
    CHECK(slime.isHurt() && slime.health() == slime.maxHealth() - 1);
}

void testPlainSlimeNeverSwings() {
    World world(parse(kSlimeNextDoor));
    for (int i = 0; i < 600; ++i) {
        world.update(kStep, {});
        CHECK(!world.enemies()[0].isWindingUp() && !world.enemies()[0].isSwinging());
    }
}

void testSwordSlimeDoesNotAttackThroughWall() {
    const TileMap map = parse("########\n#@#...S#\n########\n");
    Enemy slime(map.enemySpawns()[0].center, EnemyKind::SwordSlime);
    slime.update(squareAt({112, 48}, Player::kSize), map, kDt);  // sees the player on its side

    // Now both are pressed against the wall between them.
    slime.push({-200, 0}, map);
    CHECK(near(slime.hitbox().x, 96));
    const Rect player{64 - Player::kSize, 48 - Player::kSize / 2, Player::kSize, Player::kSize};
    for (int i = 0; i < 120; ++i) {
        slime.update(player, map, kDt);
        CHECK(!slime.isWindingUp());
    }
    CHECK(isInState(slime, "chase"));  // it had not just forgotten
}

// ---- Charger ----

constexpr Vec2 kDirections[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

const char* const kLongHall = "################\n#..............#\n#@.c...........#\n#..............#\n"
                              "################\n";

void testChargerAttackCycle() {
    // Dashes to the right, where there is room, over a player who stands still.
    const TileMap map = parse(kLongHall);
    const Rect player = squareAt({200, 85}, Player::kSize);
    Enemy charger(map.enemySpawns()[0].center, EnemyKind::Charger);
    const Vec2 start = charger.center();

    charger.update(player, map, kDt);
    CHECK(charger.isWindingUp() && isInState(charger, "wind-up"));
    const Vec2 aim = charger.aim();
    const Vec2 way = centerOf(player) - start;
    CHECK(near(aim.x, way.x / length(way)) && near(aim.y, way.y / length(way)));

    // The player walks away during the warning: the aim stays where it was.
    const Rect gone = squareAt({200, 50}, Player::kSize);
    int warning = 0, dash = 0, rest = 0;
    for (; charger.isWindingUp() && warning < 100; ++warning) charger.update(gone, map, kDt);
    CHECK(near(charger.center().x, start.x) && near(charger.center().y, start.y));
    CHECK(charger.isDashing() && isInState(charger, "dash"));
    CHECK(near(charger.touchBox().w, Enemy::kDashTouch));
    for (; charger.isDashing() && dash < 100; ++dash) charger.update(gone, map, kDt);
    CHECK(near(charger.touchBox().w, Enemy::kDashTouch));  // still, until it has rested
    const Vec2 end = charger.center();
    CHECK(near(end.x - start.x, aim.x * Enemy::kDashSpeed * Enemy::kDash.time, 7.0f));  // one step
    CHECK(near(end.y - start.y, (end.x - start.x) * aim.y / aim.x));  // in a straight line
    for (; isInState(charger, "recover") && rest < 100; ++rest) charger.update(gone, map, kDt);
    CHECK(near(charger.center().x, end.x) && near(charger.center().y, end.y));
    CHECK(near(charger.touchBox().w, Enemy::kSize));

    CHECK(warning >= 41 && warning <= 43);  // 0.7 s
    CHECK(dash >= 26 && dash <= 28);        // 0.45 s
    CHECK(rest >= 59 && rest <= 61);        // 1 s
}

void testChargerNeedsClearRun() {
    // It sees the player across the pool, but it has to walk around it first.
    const TileMap map = parse("########\n#......#\n#.c~.@.#\n#......#\n########\n");
    const Rect player = squareAt(map.playerSpawn(), Player::kSize);
    Enemy charger(map.enemySpawns()[0].center, EnemyKind::Charger);
    charger.update(player, map, kDt);
    CHECK(isInState(charger, "chase") && !charger.path().empty());
    for (int i = 0; i < 300 && !charger.isWindingUp(); ++i) charger.update(player, map, kDt);
    CHECK(charger.isWindingUp());
    CHECK(canWalkStraight(map, charger.center(), centerOf(player), Enemy::kSize));

    const TileMap hall = parse(kLongHall);
    const float x = 48 + Enemy::kDash.range;
    for (const float beyond : {1.0f, -1.0f}) {  // too far away to dash, then just near enough
        Enemy other({x + beyond, 80}, EnemyKind::Charger);
        other.update(squareAt({48, 80}, Player::kSize), hall, kDt);
        CHECK(other.isWindingUp() == (beyond < 0));
    }
}

// Runs the attack against a player who starts to walk a while after the warning.
bool dashHits(const TileMap& map, Vec2 chargerAt, Vec2 playerAt, Vec2 direction, float reaction) {
    Enemy charger(chargerAt, EnemyKind::Charger);
    Player player(playerAt);
    charger.update(player.hitbox(), map, kDt);
    CHECK(charger.isWindingUp());
    for (float time = 0.0f; charger.isWindingUp() || charger.isDashing(); time += kDt) {
        player.update({.move = time < reaction ? Vec2{} : direction}, map, kDt);
        charger.update(player.hitbox(), map, kDt);
        if (overlaps(charger.touchBox(), player.hitbox())) return true;
    }
    return false;
}

void testSteppingAsideAvoidsDash() {
    // A corridor two tiles wide, where there is only just room, and a room with corners.
    // The bodies start at every free place, from wall to wall.
    for (const char* text : {"##########\n#@.......#\n#........#\n##########\n",
                             "#######\n#@....#\n#.....#\n#.....#\n#.....#\n#######\n"}) {
        const TileMap map = parse(text);
        const float bottom = static_cast<float>((map.height() - 1) * TileMap::kTileSize);
        for (float chargerY = 42; chargerY <= bottom - 10; chargerY += 5.5f) {
            for (float playerY = 43; playerY <= bottom - 11; playerY += 5.25f) {
                for (const float playerX : {43.0f, 70.0f, 100.0f, 130.0f}) {
                    const Vec2 from{160, chargerY};
                    const Vec2 player{playerX, playerY};
                    if (length(player - from) > Enemy::kDash.range) continue;
                    if (overlaps(squareAt(from, Enemy::kSize), squareAt(player, Player::kSize))) continue;
                    CHECK(dashHits(map, from, player, {}, 0.0f));  // standing still never does
                    bool avoided = false;
                    for (const Vec2 direction : kDirections) {
                        avoided = avoided || !dashHits(map, from, player, direction, 0.35f);
                    }
                    CHECK(avoided);
                }
            }
        }
    }
}

// In a corridor two tiles wide, a plain step to the side with more room is enough. From
// closer than this the dash can come in at such a slant that it takes another key.
void testSteppingAsideInCorridor() {
    const TileMap map = parse("##########\n#@.......#\n#........#\n##########\n");
    for (float chargerY = 42; chargerY <= 86; chargerY += 4) {
        for (float playerY = 43; playerY <= 85; playerY += 3) {
            for (const float distance : {80.0f, 100.0f, 120.0f}) {
                const Vec2 side{0, playerY > 64 ? -1.0f : 1.0f};  // the middle is at 64
                CHECK(!dashHits(map, {70 + distance, chargerY}, {70, playerY}, side, 0.25f));
            }
        }
    }
}

void testDashHurtsOnceAndGoesThrough() {
    World world(parse("################\n#..............#\n#......c..@....#\n#..............#\n"
                      "################\n"));
    CHECK(waitForWindUp(world));
    const Enemy& charger = world.enemies()[0];
    while (charger.isWindingUp()) world.update(kStep, {});
    CHECK(world.player().health() == kPlayerBase.maxHealth);
    while (charger.isDashing()) world.update(kStep, {});
    CHECK(world.player().health() == kPlayerBase.maxHealth - kEnemyBase.damage);
    CHECK(charger.center().x > world.player().center().x);  // out of a camper's reach
}

// It warns as soon as its body fits past the corner, so it often only just misses it.
void testDashGetsPastCorner() {
    const TileMap map = parse("#######\n#.....#\n#.....#\n#..#..#\n#c.#.@#\n#######\n");
    for (float x = 139; x <= 181; x += 3) {
        for (float y = 43; y <= 85; y += 3) {
            const Rect player = squareAt({x, y}, Player::kSize);
            Enemy charger(map.enemySpawns()[0].center, EnemyKind::Charger);
            charger.takeHit(1, {});  // now it knows where the player is
            for (int i = 0; i < 600 && !charger.isDashing(); ++i) charger.update(player, map, kDt);
            CHECK(charger.isDashing());
            bool hit = false;
            while (charger.isDashing()) {
                charger.update(player, map, kDt);
                hit = hit || overlaps(charger.touchBox(), player);
                // The whole body stays out of the walls, not only its middle.
                CHECK(canWalkStraight(map, charger.center(), charger.center(), Enemy::kSize));
            }
            CHECK(hit);  // standing still never helps
        }
    }
}

void testWallsAndWaterStopDash() {
    // To the left, up, and up into water, with the player right at the end.
    for (const char* text : {"#####\n#.@c#\n#####\n", "###\n#.#\n#@#\n#c#\n###\n",
                             "~~~\n~.~\n~@~\n~c~\n~~~\n"}) {
        const TileMap map = parse(text);
        Enemy charger(map.enemySpawns()[0].center, EnemyKind::Charger);
        const Rect player = squareAt(map.playerSpawn(), Player::kSize);
        charger.update(player, map, kDt);
        while (charger.isWindingUp()) charger.update(player, map, kDt);
        int steps = 0;
        for (; charger.isDashing() && steps < 100; ++steps) charger.update(player, map, kDt);
        CHECK(steps < 15);  // rests at once instead of pushing against it
        CHECK(isInState(charger, "recover"));
        CHECK(near(charger.hitbox().x, map.width() > 3 ? 32.0f : 38.0f));
        CHECK(near(charger.hitbox().y, map.width() > 3 ? 38.0f : 32.0f));
    }
}

void testHitCancelsDashOnlyDuringWarning() {
    const TileMap map = parse(kLongHall);
    const Rect player = squareAt({48, 80}, Player::kSize);
    Enemy charger(map.enemySpawns()[0].center, EnemyKind::Charger);
    charger.update(player, map, kDt);
    CHECK(charger.isWindingUp());
    charger.takeHit(1, {1, 0});
    CHECK(charger.isHurt() && charger.health() == charger.maxHealth() - 1);
    while (charger.isHurt()) charger.update(player, map, kDt);
    CHECK(!charger.isDashing());

    for (int i = 0; i < 100 && !charger.isDashing(); ++i) charger.update(player, map, kDt);
    CHECK(charger.isDashing());
    charger.takeHit(1, {1, 0});
    CHECK(charger.isDashing() && charger.health() == charger.maxHealth() - 1);
}

// Another slime stands exactly in the way: it is pushed along, and the dash goes as far,
// whichever of the two comes first in the list of enemies.
void testNobodyHoldsUpDash() {
    for (const std::string row : {"#.@.s.c..........#\n", "#..........c.s.@.#\n"}) {
        World world(parse("##################\n#................#\n" + row +
                          "#................#\n##################\n"));
        const std::size_t index = world.enemies()[0].kind() == EnemyKind::Charger ? 0 : 1;
        const Enemy& charger = world.enemies()[index];
        for (int i = 0; i < 300 && !charger.isDashing(); ++i) world.update(kStep, {});
        CHECK(charger.isDashing());
        const Vec2 start = charger.center();
        for (int i = 0; i < 24; ++i) world.update(kStep, {});
        const Vec2 moved = charger.center() - start;
        CHECK(near(moved.x, charger.aim().x * Enemy::kDashSpeed * 0.4f, 0.5f));
        CHECK(near(moved.y, charger.aim().y * Enemy::kDashSpeed * 0.4f, 0.5f));
    }
}

// Taps attack without ever moving, in the middle of a corridor two tiles wide.
void testTappingInCorridorLosesToCharger() {
    World world(parse("####################\n#..................#\n#.......@.c........#\n"
                      "####################\n"));
    for (int i = 0; i < 5; ++i) world.update(kStep, {.move = {0, -1}});  // to the middle
    world.update(kStep, {.move = {1, 0}});                               // facing it
    for (int i = 0; i < 3600 && !world.player().isDead(); ++i) world.update(kStep, {.attack = true});
    CHECK(world.player().isDead());
}

// The arrows of a charger and the swelling shot of a spitter are drawn from it.
void testWarningProgress() {
    const TileMap map = parse(kLongHall);
    const Rect player = squareAt({232, 80}, Player::kSize);
    for (const EnemyKind kind : {EnemyKind::SwordSlime, EnemyKind::Charger, EnemyKind::Spitter}) {
        Enemy enemy({200, 80}, kind);
        enemy.update(player, map, kDt);
        CHECK(enemy.isWindingUp() && near(enemy.windUpProgress(), 0));
        float last = 0.0f;
        while (enemy.isWindingUp()) {
            CHECK(enemy.windUpProgress() >= last);
            last = enemy.windUpProgress();
            enemy.update(player, map, kDt);
        }
        CHECK(last > 0.95f);
    }
}

void testRestIsTheOpening() {
    for (const EnemyKind kind : {EnemyKind::SwordSlime, EnemyKind::Charger, EnemyKind::Spitter}) {
        const TileMap map = parse(kLongHall);
        const Rect player = squareAt({200, 80}, Player::kSize);
        Enemy enemy({232, 80}, kind);
        for (int i = 0; i < 200 && !isInState(enemy, "recover"); ++i) enemy.update(player, map, kDt);
        CHECK(isInState(enemy, "recover"));
        enemy.takeHit(1, {1, 0});
        CHECK(enemy.isHurt() && enemy.health() == enemy.maxHealth() - 1);
    }
}

// ---- Spitter and its shots ----

const char* const kSpitterHall = "################\n#..............#\n#..@....p......#\n#..............#\n"
                                 "################\n";

// Runs until there is a shot in the air. False if there never is.
bool waitForShot(World& world) {
    for (int i = 0; i < 600 && world.shots().empty(); ++i) world.update(kStep, {});
    return !world.shots().empty();
}

void testSpitterAttackCycle() {
    World world(parse(kSpitterHall));
    const Enemy& spitter = world.enemies()[0];
    std::vector<std::string> names{spitter.stateName()};
    int warning = 0;
    std::size_t mostShots = 0;
    for (int i = 0; i < 300 && names.size() < 6; ++i) {
        world.update(kStep, {});
        if (spitter.isWindingUp()) ++warning;
        mostShots = std::max(mostShots, world.shots().size());
        if (spitter.stateName() != names.back()) names.push_back(spitter.stateName());
        if (isInState(spitter, "spit")) {  // for one step, and the shot is there at once
            CHECK(world.shots().size() == 1);
            const Shot& shot = world.shots()[0];
            CHECK(near(shot.center().x, spitter.center().x - Enemy::kMouthOffset));
            CHECK(near(length(shot.velocity()), Shot::kSpeed) && shot.velocity().x < 0);
        }
    }
    const std::vector<std::string> expected{"idle",    "wind-up", "spit",
                                            "recover", "chase",   "wind-up"};
    CHECK(names == expected);
    CHECK(warning >= 36 && warning <= 38);  // 0.6 s, and the first step of the next one
    CHECK(mostShots == 1);
}

void testShotHurtsAndIsSpent() {
    const Upgrades stronger = Upgrades{}.with(Upgrade::Damage);
    World world(parse(kSpitterHall), stronger);
    CHECK(waitForShot(world));
    const float x = world.player().center().x;
    const float before = world.shots()[0].center().x;
    waitFor(world, 0.5);
    CHECK(near(before - world.shots()[0].center().x, Shot::kSpeed * 0.5f, 0.1f));
    CHECK(world.player().health() == stronger.player().maxHealth);

    for (int i = 0; i < 120 && !world.player().isHurt(); ++i) world.update(kStep, {});
    CHECK(world.player().health() == stronger.player().maxHealth - stronger.enemy().damage);
    CHECK(world.shots().empty());
    waitFor(world, 0.2);
    CHECK(world.player().center().x < x - 5);  // pushed the way the shot was flying
}

void testShotsFlyOverWaterButNotThroughWalls() {
    // The same place with a pool or a wall between them. Nobody can walk around it.
    World water(parse("########\n#@.~.p.#\n########\n"));
    CHECK(waitForShot(water));
    for (int i = 0; i < 120 && !water.player().isHurt(); ++i) water.update(kStep, {});
    CHECK(water.player().isHurt());

    World wall(parse("########\n#@.#.p.#\n########\n"));
    waitFor(wall, 5);
    CHECK(wall.shots().empty() && !wall.enemies()[0].isWindingUp());
}

void testWallStopsShot() {
    World world(parse("############\n#..........#\n#....#@...p#\n#..........#\n############\n"));
    CHECK(waitForShot(world));
    // Around the block and behind it, where the shot would arrive if it flew on.
    const Player& player = world.player();
    while (player.center().y > 50) world.update(kStep, {.move = {0, -1}});
    while (player.center().x > 140) world.update(kStep, {.move = {-1, 0}});
    while (player.center().y < 75) world.update(kStep, {.move = {0, 1}});
    CHECK(world.shots().size() == 1);
    int steps = 0;
    float x = 0;
    for (; !world.shots().empty() && steps < 300; ++steps) {
        x = world.shots()[0].center().x;
        world.update(kStep, {});
    }
    CHECK(near(x, 192, 2.5f));  // the side of the block
    CHECK(player.health() == kPlayerBase.maxHealth);
}

// Runs the attack against a player who starts to walk a while after the warning.
bool shotHits(const TileMap& map, Vec2 spitterAt, Vec2 playerAt, Vec2 direction, float reaction) {
    Enemy spitter(spitterAt, EnemyKind::Spitter);
    Player player(playerAt);
    std::vector<Shot> shots;
    spitter.update(player.hitbox(), map, kDt);
    CHECK(spitter.isWindingUp());
    for (float time = 0.0f; shots.empty() || !shots[0].isInWall(map); time += kDt) {
        player.update({.move = time < reaction ? Vec2{} : direction}, map, kDt);
        for (Shot& shot : shots) shot.update(kDt);
        if (!shots.empty() && shots[0].touches(player.center(), Player::kSize)) return true;
        if (!shots.empty()) continue;
        spitter.update(player.hitbox(), map, kDt);
        if (spitter.isSpitting()) {
            shots.emplace_back(spitter.center() + spitter.aim() * Enemy::kMouthOffset, spitter.aim(), 1);
        }
    }
    return false;
}

void testEveryShotCanBeDodged() {
    // From next to the spitter to as far as it shoots, in a corridor two tiles wide.
    const TileMap map = parse("############\n#@.........#\n#..........#\n############\n");
    for (float spitterY = 42; spitterY <= 86; spitterY += 5.5f) {
        for (float playerY = 43; playerY <= 85; playerY += 5.25f) {
            for (const float distance : {22.0f, 50.0f, 100.0f, 150.0f}) {
                const Vec2 player{150, playerY};
                const Vec2 spitter{150 + distance, spitterY};
                CHECK(shotHits(map, spitter, player, {}, 0.0f));  // standing still never does
                bool avoided = false;
                for (const Vec2 direction : kDirections) {
                    avoided = avoided || !shotHits(map, spitter, player, direction, 0.35f);
                }
                CHECK(avoided);
            }
        }
    }
}

void testShotIsRound() {
    const Shot shot({100, 100}, {1, 0}, 1);
    CHECK(shot.touches({115.9f, 100}, Player::kSize));  // 5 + 11 px apart
    CHECK(!shot.touches({116.1f, 100}, Player::kSize));
    CHECK(shot.touches({111, 111}, Player::kSize));
    CHECK(!shot.touches({112, 112}, Player::kSize));  // as squares they would overlap
}

void testShotIsBlendedForDrawing() {
    Shot shot({100, 100}, {1, 0}, 1);
    for (int i = 0; i < 10; ++i) shot.update(kDt);
    CHECK(near(shot.renderCenter(1).x, shot.center().x));
    CHECK(near(shot.renderCenter(0).x, shot.center().x - Shot::kSpeed * kDt));
}

// Two shots at once: each flies on its own, whatever happens to the other.
void testTwoShotsInTheAir() {
    const char* const kText = "###########\n#.........#\n#p.@...p..#\n#.........#\n###########\n";
    World hit(parse(kText));
    CHECK(waitForShot(hit));
    CHECK(hit.shots().size() == 2);
    const float x0 = hit.shots()[0].center().x;
    const float x1 = hit.shots()[1].center().x;
    hit.update(kStep, {});
    CHECK(!near(hit.shots()[0].center().x, x0) && !near(hit.shots()[1].center().x, x1));
    while (!hit.player().isHurt()) hit.update(kStep, {});
    CHECK(hit.shots().size() == 1);  // the near one is spent, the far one is still coming

    World missed(parse(kText));
    CHECK(waitForShot(missed));
    while (missed.shots().size() == 2) missed.update(kStep, {.move = {0, -1}});
    CHECK(missed.shots().size() == 1);  // one has met its wall, the other has not
}

void testSpitterKeepsItsDistance() {
    const TileMap map = parse("@.............................\n");
    const Rect player = squareAt({400, 16}, Player::kSize);
    const auto restAt = [&](float distance) {  // where it is after its shot and its rest
        Enemy spitter({400 + distance, 16}, EnemyKind::Spitter);
        for (int i = 0; i < 100 && !isInState(spitter, "recover"); ++i) spitter.update(player, map, kDt);
        CHECK(near(spitter.center().x, 400 + distance));
        while (isInState(spitter, "recover")) spitter.update(player, map, kDt);
        return spitter.center().x - 400;
    };
    CHECK(near(restAt(12), 12 + Enemy::kSpeed * Enemy::kSpit.rest, 1.3f));  // backs away
    CHECK(near(restAt(40), Enemy::kKeepAway, 1.3f));                        // until it is far enough
    CHECK(near(restAt(Enemy::kKeepAway + 5), Enemy::kKeepAway + 5));

    // Against a wall it stays where it is.
    const TileMap room = parse(kBoxRoom);
    Enemy cornered({118, 118}, EnemyKind::Spitter);
    for (int i = 0; i < 100; ++i) cornered.update(squareAt({60, 60}, Player::kSize), room, kDt);
    CHECK(near(cornered.center().x, 118) && near(cornered.center().y, 118));

    Enemy tooFar({400 + Enemy::kSpit.range + 10, 16}, EnemyKind::Spitter);
    for (int i = 0; i < 20 && !tooFar.isWindingUp(); ++i) tooFar.update(player, map, kDt);
    CHECK(tooFar.isWindingUp());  // came closer
    CHECK(near(tooFar.center().x, 400 + Enemy::kSpit.range, 1.3f));
}

// Regression: it used to back away before it shot. A player close to a corner made it step
// out of sight and back again for ever, and it never shot.
void testSpitterDoesNotDitherAtCorner() {
    const TileMap map = parse(kWallBetween);
    const Rect player = squareAt(map.playerSpawn(), Player::kSize);
    Enemy spitter(map.enemySpawns()[0].center, EnemyKind::Spitter);
    spitter.takeHit(1, {0, -1});  // now it knows where the player is
    int shots = 0;
    int turns = 0;
    Vec2 before;
    for (int i = 0; i < 600; ++i) {
        const Vec2 from = spitter.center();
        spitter.update(player, map, kDt);
        const Vec2 move = spitter.center() - from;
        if (move.x * before.x + move.y * before.y < 0) ++turns;
        before = move;
        if (spitter.isSpitting()) ++shots;
    }
    CHECK(shots >= 3);
    CHECK(turns <= shots);
}

void testSpitterLooksForPlayerBehindWall() {
    // Near enough to shoot, but it cannot see the player: it comes around the wall first.
    const TileMap map = parse(kWallBetween);
    const Rect player = squareAt(map.playerSpawn(), Player::kSize);
    Enemy spitter(map.enemySpawns()[0].center, EnemyKind::Spitter);
    spitter.takeHit(1, {-1, 0});  // now it knows where the player is
    while (spitter.isHurt()) spitter.update(player, map, kDt);
    CHECK(length(spitter.center() - centerOf(player)) < Enemy::kSpit.range);
    spitter.update(player, map, kDt);
    CHECK(isInState(spitter, "chase") && !spitter.path().empty());
    for (int i = 0; i < 300 && !spitter.isWindingUp(); ++i) spitter.update(player, map, kDt);
    CHECK(spitter.isWindingUp() && canSee(map, spitter.center(), centerOf(player)));
}

void testHitCancelsShot() {
    // Hit on every step of the warning, also the very last one before the shot.
    for (int delay = 0; delay < 36; ++delay) {
        const TileMap map = parse(kSpitterHall);
        const Rect player = squareAt(map.playerSpawn(), Player::kSize);
        Enemy spitter(map.enemySpawns()[0].center, EnemyKind::Spitter);
        spitter.update(player, map, kDt);
        for (int i = 0; i < delay; ++i) spitter.update(player, map, kDt);
        CHECK(spitter.isWindingUp());
        spitter.takeHit(1, {1, 0});
        CHECK(spitter.isHurt() && spitter.health() == spitter.maxHealth() - 1);
        while (spitter.isHurt()) {
            CHECK(!spitter.isSpitting());
            spitter.update(player, map, kDt);
        }
        CHECK(!spitter.isSpitting());
    }
}

// The player leaves during the warning. Only where they are at the end of it matters.
void testSpitterHoldsShotWithoutSight() {
    const TileMap map = parse(kWallBetween);
    const Rect inSight = squareAt({190, 48}, Player::kSize);
    const Rect behindWall = squareAt({240, 112}, Player::kSize);
    const auto stateAfterWarning = [&](EnemyKind kind, bool comesBack) -> std::string {
        Enemy enemy({80, 48}, kind);
        enemy.update(inSight, map, kDt);
        for (int i = 0; i < 20; ++i) enemy.update(behindWall, map, kDt);
        CHECK(enemy.isWindingUp());
        while (enemy.isWindingUp()) enemy.update(comesBack ? inSight : behindWall, map, kDt);
        return enemy.stateName();
    };
    CHECK(stateAfterWarning(EnemyKind::Spitter, false) == "chase");
    CHECK(stateAfterWarning(EnemyKind::Spitter, true) == "spit");
    CHECK(stateAfterWarning(EnemyKind::Charger, false) == "dash");  // a charger does not care

    // Near enough to hear the player behind the wall, but hearing is not seeing.
    Enemy close({112, 112}, EnemyKind::Spitter);
    close.update(squareAt({80, 48}, Player::kSize), map, kDt);
    while (close.isWindingUp()) close.update(squareAt({176, 112}, Player::kSize), map, kDt);
    CHECK(isInState(close, "chase"));
}

// A slow frame runs several steps, also after the kill that ends the level.
void testNoShotHitsAfterTheLastKill() {
    Upgrades strong;
    for (int i = 0; i < 6; ++i) strong = strong.with(Upgrade::Damage);
    CHECK(hitsToKill(strong) == 1);
    for (const bool last : {true, false}) {
        World world(parse(last ? "########\n#@.p...#\n########\n" : "########\n#@.p..s#\n########\n"),
                    strong);
        const Enemy& spitter = world.enemies()[0];
        while (spitter.center().x - world.player().center().x > 52) {
            world.update(kStep, {.move = {1, 0}});
        }
        CHECK(waitForShot(world));
        world.update(0.25, {.attack = true});
        CHECK(world.isCleared() == last);
        CHECK((world.player().health() == strong.player().maxHealth) == last);
    }
}

// A player who only ever walks straight at it. It ends up against a wall.
void testSpitterCanAlwaysBeCaught() {
    World world(parse("##############\n#............#\n#..~~....#...#\n#..~~........#\n"
                      "#.....@....p.#\n#............#\n#..#.....~...#\n#............#\n##############\n"));
    int steps = 0;
    for (; !world.enemies().empty() && !world.player().isDead() && steps < 1200; ++steps) {
        const Vec2 way = world.enemies()[0].center() - world.player().center();
        const bool inReach = length(way) < 40;
        world.update(kStep, {.move = way * (1.0f / length(way)), .attack = inReach});
    }
    CHECK(world.isCleared());
    CHECK(steps < 600);  // within ten seconds
}

// ---- Groups of slimes ----

void testSlimesDoNotStack() {
    World world(parse("############\n#@..s.s.s..#\n############\n"));
    for (int i = 0; i < 180; ++i) world.update(kStep, {});
    const std::vector<Enemy>& slimes = world.enemies();
    CHECK(slimes.size() == 3);
    for (std::size_t i = 0; i < slimes.size(); ++i) {
        for (std::size_t j = i + 1; j < slimes.size(); ++j) {
            CHECK(length(slimes[i].center() - slimes[j].center()) > Enemy::kSize * 0.75f);
        }
    }
}

void testPushingApartRespectsWalls() {
    // One tile for two slimes: they cannot separate fully, and must not leave it.
    const TileMap map = parse("####\n#@##\n####\n");
    Enemy a({48, 48});
    Enemy b({48, 48});
    for (int i = 0; i < 20; ++i) {
        a.push({-10, 0}, map);
        b.push({10, 0}, map);
    }
    CHECK(near(a.hitbox().x, 32));
    CHECK(near(b.hitbox().x + Enemy::kSize, 64));
}

// Two slimes that want to go through a gap of one tile at the same time.
void testSlimesDoNotBlockEachOther() {
    const auto playerGetsHurt = [](const char* text, float walkSeconds) {
        World world(parse(text));
        for (float time = 0.0f; time < 12.0f && !world.player().isHurt(); time += kDt) {
            world.update(kStep, {.move = {time < walkSeconds ? 1.0f : 0.0f, 0}});
        }
        return world.player().isHurt();
    };
    // The player goes through the door and waits in plain sight behind it.
    CHECK(playerGetsHurt("############\n#.s...#....#\n#.....#....#\n#...@......#\n"
                         "#.....#....#\n#.s...#....#\n############\n", 0.85f));
    // The first slime waits in the only way through, and the second one is hunting.
    CHECK(playerGetsHurt("#######\n#...@.#\n#.#~~##\n#s~~~##\n#.~~~##\n#s~~~##\n#######\n", 0.0f));
    // They meet above the player's corridor, each coming around its own pool.
    CHECK(playerGetsHurt("###########\n#.........#\n#...~.~...#\n#.s.~@~.s.#\n#...~.~...#\n"
                         "###########\n", 0.0f));
}

void testEveryKindTouchesAndIsPushedApart() {
    for (const std::string kind : {"s", "S", "c", "p"}) {
        World touch(parse("######\n#@" + kind + "..#\n######\n"));
        touch.update(kStep, {.move = {1, 0}});
        for (int i = 0; i < 30 && !touch.player().isHurt(); ++i) touch.update(kStep, {.move = {1, 0}});
        CHECK(touch.player().isHurt());

        // Two of a kind walk after a player who leaves, and both want the same place.
        const std::string row = "#....@..." + kind + kind + "....#\n";
        World pair(parse("################\n" + row + "################\n"));
        for (int i = 0; i < 480 && !pair.player().isDead(); ++i) pair.update(kStep, {.move = {-1, 0}});
        CHECK(length(pair.enemies()[0].center() - pair.enemies()[1].center()) > Enemy::kSize * 0.75f);
    }
}

// ---- Finding the way ----

void testTilePositions() {
    CHECK((TileMap::tileHolding({31.9f, 0}) == TilePos{0, 0}));
    CHECK((TileMap::tileHolding({32, 64}) == TilePos{1, 2}));  // on an edge: right and down
    CHECK((TileMap::tileHolding({-0.1f, 5}) == TilePos{-1, 0}));
    CHECK(near(TileMap::tileCenter({2, 1}).x, 80) && near(TileMap::tileCenter({2, 1}).y, 48));
}

// One solid tile from 64 to 96 on both axes, in the middle of open floor. A square
// of 20 touches it when its centre is at 54 or 106.
const char* const kOneWall = ".....\n.....\n..#..\n.....\n@....\n";
const char* const kOnePool = ".....\n.....\n..~..\n.....\n@....\n";

void testCanWalkStraight() {
    for (const char* text : {kOneWall, kOnePool}) {  // nobody walks through water either
        const TileMap map = parse(text);
        CHECK(!canWalkStraight(map, {20, 80}, {140, 80}, 20));

        // Along each side of the tile: sharing an edge is fine, one pixel closer is not.
        CHECK(canWalkStraight(map, {20, 54}, {140, 54}, 20));
        CHECK(!canWalkStraight(map, {20, 55}, {140, 55}, 20));
        CHECK(canWalkStraight(map, {140, 106}, {20, 106}, 20));
        CHECK(!canWalkStraight(map, {140, 105}, {20, 105}, 20));
        CHECK(canWalkStraight(map, {54, 20}, {54, 140}, 20));
        CHECK(!canWalkStraight(map, {55, 20}, {55, 140}, 20));
        CHECK(canWalkStraight(map, {106, 140}, {106, 20}, 20));
        CHECK(!canWalkStraight(map, {105, 140}, {105, 20}, 20));

        // Diagonally past a corner: touching it, then one pixel closer.
        CHECK(canWalkStraight(map, {76, 24}, {136, 84}, 20));
        CHECK(!canWalkStraight(map, {75, 24}, {135, 84}, 20));
        CHECK(canWalkStraight(map, {24, 84}, {84, 24}, 20));
        CHECK(!canWalkStraight(map, {25, 84}, {85, 24}, 20));

        CHECK(canWalkStraight(map, {20, 55}, {140, 55}, 10));  // a smaller square fits
        CHECK(canWalkStraight(map, {20, 80}, {54, 80}, 20));   // up to the tile
        CHECK(canWalkStraight(map, {54, 80}, {20, 80}, 20));   // and away from it
        CHECK(canWalkStraight(map, {54, 80}, {54, 80}, 20));   // no way to go at all
        CHECK(!canWalkStraight(map, {80, 80}, {80, 80}, 20));

        // The edge of the map is a wall.
        CHECK(canWalkStraight(map, {10, 20}, {10, 140}, 20));
        CHECK(!canWalkStraight(map, {9, 20}, {9, 140}, 20));
    }
}

void testCanSee() {
    const TileMap wall = parse(kOneWall);
    CHECK(!canSee(wall, {20, 80}, {140, 80}));
    CHECK(!canSee(wall, {140, 90}, {20, 70}));
    CHECK(canSee(wall, {20, 80}, {60, 80}));    // stops in front of it
    CHECK(canSee(wall, {20, 64}, {140, 64}));   // along its edge
    CHECK(canSee(wall, {80, 48}, {112, 80}));   // touching its corner
    CHECK(!canSee(wall, {79, 48}, {111, 80}));  // just inside the corner
    CHECK(canSee(parse(kOnePool), {20, 80}, {140, 80}));

    // Exactly along the edge that two walls share: there is no gap between them.
    CHECK(!canSee(parse("@...\n....\n.##.\n....\n"), {64, 16}, {64, 112}));
    CHECK(!canSee(parse("@...\n..#.\n..#.\n....\n"), {16, 64}, {112, 64}));
}

float routeLength(const std::vector<Vec2>& route) {
    float total = 0.0f;
    for (std::size_t i = 1; i < route.size(); ++i) total += length(route[i] - route[i - 1]);
    return total;
}

void testFindPathIsShortest() {
    const TileMap open = parse("@...\n....\n....\n....\n");
    const std::vector<Vec2> diagonal = findPath(open, {1, 1}, {127, 127});
    CHECK(diagonal.size() == 4);
    for (std::size_t i = 0; i < diagonal.size(); ++i) {  // tile centres, both ends included
        const float expected = 16 + 32 * static_cast<float>(i);
        CHECK(near(diagonal[i].x, expected) && near(diagonal[i].y, expected));
    }
    CHECK(findPath(open, {40, 40}, {60, 60}).size() == 1);  // the same tile

    // Down, under the wall and up again: two diagonal steps and four straight ones.
    const TileMap wall = parse("@.#..\n..#..\n.....\n.....\n");
    const std::vector<Vec2> around = findPath(wall, {16, 16}, {144, 16});
    CHECK(around.size() == 7);
    CHECK(near(routeLength(around), 32 * (4 + 2 * std::sqrt(2.0f)), 0.1f));

    // The top looks just as good, but the wall there rules out the last diagonal step.
    const TileMap corner = parse("@..#\n.#..\n....\n");
    const std::vector<Vec2> bottom = findPath(corner, {16, 48}, {112, 48});
    CHECK(near(routeLength(bottom), 32 * (3 + std::sqrt(2.0f)), 0.1f));
}

void testFindPathDoesNotCutCorners() {
    // Diagonal neighbours with a solid tile beside the step: go through the free one.
    for (const char* text : {"@#\n..\n", "@~\n..\n"}) {
        const std::vector<Vec2> route = findPath(parse(text), {16, 16}, {48, 48});
        CHECK(route.size() == 3);
        if (route.size() == 3) CHECK(near(route[1].x, 16) && near(route[1].y, 48));
    }
    CHECK(findPath(parse("@#\n#.\n"), {16, 16}, {48, 48}).empty());
}

void testFindPathWithoutRoute() {
    const TileMap map = parse("@.#..\n..~..\n..#..\n");
    CHECK(findPath(map, {16, 16}, {144, 16}).empty());
    CHECK(findPath(map, {16, 16}, {80, 16}).empty());  // ends in a wall
    CHECK(findPath(map, {80, 48}, {16, 16}).empty());  // starts in water
    CHECK(findPath(map, {16, 16}, {-16, 16}).empty());  // ends outside the map
}

// Walks until the slime attacks a player who stands still, or is within a sword's reach.
bool reaches(Enemy& slime, Rect player, const TileMap& map, float seconds) {
    for (float time = 0.0f; time < seconds; time += kDt) {
        if (length(slime.center() - centerOf(player)) <= Enemy::kSwing.range) return true;
        if (slime.isWindingUp()) return true;
        slime.update(player, map, kDt);
    }
    return false;
}

void testSlimeNoticesOnlyWhatItSees() {
    const TileMap wall = parse(kWallBetween);
    const Rect behindWall = squareAt(wall.playerSpawn(), Player::kSize);
    Enemy blind(wall.enemySpawns()[0].center);
    for (int i = 0; i < 60; ++i) blind.update(behindWall, wall, kDt);
    CHECK(isInState(blind, "idle"));
    CHECK(near(blind.center().x, wall.enemySpawns()[0].center.x));

    // It sees across water, but here there is no way to the other side.
    const TileMap water = parse("#######\n#@.~.s#\n#######\n");
    const Rect acrossWater = squareAt(water.playerSpawn(), Player::kSize);
    Enemy waiting(water.enemySpawns()[0].center);
    for (int i = 0; i < 60; ++i) waiting.update(acrossWater, water, kDt);
    CHECK(isInState(waiting, "chase"));
    CHECK(near(waiting.center().x, water.enemySpawns()[0].center.x));
    CHECK(waiting.path().empty());
}

void testSlimeGetsAroundWall() {
    const TileMap map = parse(kWallBetween);
    const Rect player = squareAt(map.playerSpawn(), Player::kSize);
    Enemy slime(map.enemySpawns()[0].center);
    slime.update(squareAt({48, 48}, Player::kSize), map, kDt);  // sees the player on its side
    CHECK(slime.path().empty());                                // and walks straight at them

    slime.update(player, map, kDt);
    CHECK(!slime.path().empty());
    if (slime.path().empty()) return;
    CHECK(near(slime.path().back().x, map.playerSpawn().x));
    CHECK(near(slime.path().back().y, map.playerSpawn().y));

    CHECK(reaches(slime, player, map, Enemy::kMemoryTime));
    CHECK(slime.path().empty());  // walks straight again at the end
}

void testSlimeSkipsAheadAndGoesBack() {
    // The slime starts at the top right and the player is at the bottom, behind the wall.
    const TileMap map = parse("@..\n.#.\n...\n");
    const Rect player = squareAt({48, 80}, Player::kSize);
    Enemy slime({80, 16});
    slime.update(squareAt({80, 80}, Player::kSize), map, kDt);

    slime.update(player, map, kDt);
    CHECK(slime.path().size() == 2);  // straight to the corner, not tile by tile
    if (slime.path().empty()) return;
    CHECK(near(slime.path().front().x, 80) && near(slime.path().front().y, 80));

    // Pushed above the wall: now it has to go back to the middle of its own tile first.
    slime.push({-14, 0}, map);
    slime.update(player, map, kDt);
    CHECK(slime.path().size() == 4);
    if (slime.path().empty()) return;
    CHECK(near(slime.path().front().x, 80) && near(slime.path().front().y, 16));
    CHECK(reaches(slime, player, map, 2.0f));
}

void testRouteChangesWithBothTiles() {
    // Two ways up: on the far left and on the far right.
    const TileMap map = parse("#########\n#...@...#\n#.#####.#\n#s......#\n#########\n");
    Enemy slime(map.enemySpawns()[0].center);
    slime.update(squareAt({200, 112}, Player::kSize), map, kDt);

    slime.update(squareAt({112, 48}, Player::kSize), map, kDt);
    CHECK(!slime.path().empty());
    if (slime.path().empty()) return;
    CHECK(near(slime.path().front().x, 48));   // up on the left
    CHECK(near(slime.path().back().x, 112));

    slime.update(squareAt({144, 48}, Player::kSize), map, kDt);  // the player walks one tile
    CHECK(!slime.path().empty());
    if (slime.path().empty()) return;
    CHECK(near(slime.path().back().x, 144));

    slime.push({300, 0}, map);  // the slime ends up on the right
    slime.update(squareAt({144, 48}, Player::kSize), map, kDt);
    CHECK(!slime.path().empty());
    if (slime.path().empty()) return;
    CHECK(near(slime.path().front().x, 240));  // up on the right

    slime.takeHit(1, {1, 0});
    CHECK(slime.path().empty());  // not chasing now
}

void testSlimeGetsAroundPool() {
    World world(parse(
        "##########\n#........#\n#...~~...#\n#.s.~~.@.#\n#...~~...#\n#........#\n##########\n"));
    world.update(kStep, {});
    CHECK(!world.enemies()[0].path().empty());  // sees the player at once, across the water
    for (int i = 0; i < 300 && !world.player().isHurt(); ++i) world.update(kStep, {});
    CHECK(world.player().isHurt());
}

// Steps until it has forgotten a player who went far away after being seen once.
int stepsUntilIdle(Enemy& slime, const TileMap& map, Vec2 farAway) {
    int steps = 0;
    while (!isInState(slime, "idle") && steps < 1000) {
        slime.update(squareAt(farAway, Player::kSize), map, kDt);
        ++steps;
    }
    return steps;
}

void testSlimeForgetsPlayer() {
    const TileMap map = parse("@.............................\n");
    const Rect near100 = squareAt({116, 16}, Player::kSize);
    const Vec2 farAway{940, 16};

    Enemy slime({16, 16});
    CHECK(isInState(slime, "idle"));
    slime.update(near100, map, kDt);
    CHECK(isInState(slime, "chase"));
    int steps = stepsUntilIdle(slime, map, farAway);
    CHECK(steps >= 299 && steps <= 301);  // 5 s
    const float x = slime.center().x;
    CHECK(near(x, 16 + Enemy::kSpeed * Enemy::kMemoryTime, 2.5f));  // chased all that time
    for (int i = 0; i < 60; ++i) slime.update(squareAt(farAway, Player::kSize), map, kDt);
    CHECK(near(slime.center().x, x));

    slime.update(squareAt({x + 100, 16}, Player::kSize), map, kDt);  // seen again
    CHECK(isInState(slime, "chase"));
    slime.takeHit(1, {1, 0});
    CHECK(isInState(slime, "hurt"));
    steps = stepsUntilIdle(slime, map, farAway);
    CHECK(steps >= 299 && steps <= 301);  // being stunned does not stop the clock
}

void testStateNames() {
    World world(parse(kSwordRoom));
    std::vector<std::string> names{world.enemies()[0].stateName()};
    for (int i = 0; i < 600 && names.size() < 6; ++i) {
        world.update(kStep, {});
        const std::string name = world.enemies()[0].stateName();
        if (name != names.back()) names.push_back(name);
    }
    const std::vector<std::string> expected{"idle",  "chase",   "wind-up",
                                            "swing", "recover", "chase"};
    CHECK(names == expected);
}

// Cheapest cost from a tile to every other one, by repeating until nothing improves.
std::vector<int> allCosts(const TileMap& map, TilePos start) {
    std::vector<int> cost(static_cast<std::size_t>(map.width() * map.height()), 1000000);
    const auto at = [&](int col, int row) -> int& {
        return cost[static_cast<std::size_t>(row * map.width() + col)];
    };
    at(start.col, start.row) = 0;
    for (bool changed = true; changed;) {
        changed = false;
        for (int row = 0; row < map.height(); ++row) {
            for (int col = 0; col < map.width(); ++col) {
                for (int dRow = -1; dRow <= 1; ++dRow) {
                    for (int dCol = -1; dCol <= 1; ++dCol) {
                        if (map.isSolid(col, row) || map.isSolid(col + dCol, row + dRow)) continue;
                        if (map.isSolid(col + dCol, row) || map.isSolid(col, row + dRow)) continue;
                        const int next = at(col, row) + (dCol != 0 && dRow != 0 ? 14 : 10);
                        if (next >= at(col + dCol, row + dRow)) continue;
                        at(col + dCol, row + dRow) = next;
                        changed = true;
                    }
                }
            }
        }
    }
    return cost;
}

void testFindPathBetweenAllTiles() {
    const TileMap map = parse("@....#..\n.##..#..\n..~.....\n#...##.#\n...#....\n.#...~..\n");
    for (int from = 0; from < map.width() * map.height(); ++from) {
        const TilePos start{from % map.width(), from / map.width()};
        if (map.isSolid(start)) continue;
        const std::vector<int> best = allCosts(map, start);
        for (int to = 0; to < map.width() * map.height(); ++to) {
            const TilePos goal{to % map.width(), to / map.width()};
            if (map.isSolid(goal)) continue;
            const auto route = findPath(map, TileMap::tileCenter(start), TileMap::tileCenter(goal));
            int cost = 0;
            for (std::size_t i = 1; i < route.size(); ++i) {
                const Vec2 way = route[i] - route[i - 1];
                cost += way.x != 0 && way.y != 0 ? 14 : 10;
            }
            CHECK(!route.empty() && cost == best[static_cast<std::size_t>(to)]);
        }
    }
}

void testMemoryIsRefreshed() {
    const TileMap map = parse("@.............................\n");
    const Vec2 farAway{940, 16};
    Enemy slime({16, 16});
    for (int i = 0; i < 240; ++i) {  // in sight for 4 s
        slime.update(squareAt(slime.center() + Vec2{100, 0}, Player::kSize), map, kDt);
    }
    const int steps = stepsUntilIdle(slime, map, farAway);
    CHECK(steps >= 299 && steps <= 301);
}

void testMemoryRunsDuringAttack() {
    const TileMap map = parse("@.............................\n");
    Enemy slime({16, 16}, EnemyKind::SwordSlime);
    slime.update(squareAt({50, 16}, Player::kSize), map, kDt);
    CHECK(slime.isWindingUp());
    const int steps = stepsUntilIdle(slime, map, {940, 16});
    CHECK(steps >= 299 && steps <= 301);
}

void testSwordSlimeAtCorner() {
    const TileMap map = parse("@..\n.#.\n...\n");  // the wall is from 32 to 64
    // They see each other past the corner, but its body does not fit straight through.
    Enemy slime({60, 20}, EnemyKind::SwordSlime);
    slime.update(squareAt({78, 46}, Player::kSize), map, kDt);
    CHECK(slime.isWindingUp());
    const Vec2 way = Vec2{78, 46} - Vec2{60, 20};
    CHECK(near(slime.aim().x, way.x / length(way)) && near(slime.aim().y, way.y / length(way)));

    // Just as close, but the corner hides the player it has never seen.
    Enemy unaware({54, 21}, EnemyKind::SwordSlime);
    for (int i = 0; i < 30; ++i) unaware.update(squareAt({76, 50}, Player::kSize), map, kDt);
    CHECK(isInState(unaware, "idle"));
}

void testEverySlimeHasItsOwnRoute() {
    World world(parse("#############\n#...........#\n#...~...~...#\n#.s.~.@.~.s.#\n#...~...~...#\n#############\n"));
    world.update(kStep, {});
    for (int i = 0; i < 2; ++i) {
        const Enemy& slime = world.enemies()[static_cast<std::size_t>(i)];
        CHECK(!slime.path().empty());
        if (!slime.path().empty()) CHECK(length(slime.path().front() - slime.center()) < 100);
    }
    const float left = world.enemies()[0].center().x;
    const float right = world.enemies()[1].center().x;
    for (int i = 0; i < 90; ++i) world.update(kStep, {});
    CHECK(world.enemies()[0].center().x > left + 40);  // each around its own pool
    CHECK(world.enemies()[1].center().x < right - 40);
}

// It sees the player past the corner and a body of 16 could walk straight there, but
// its own body of 20 would catch on the wall.
void testSlimeUsesItsWholeBodyAtCorners() {
    const TileMap map = parse("@..\n.#.\n...\n");  // the wall is from 32 to 64
    const Vec2 player{80, 70};
    Enemy slime({72.5f, 22});
    CHECK(canWalkStraight(map, slime.center(), player, 16));
    slime.update(squareAt(player, Player::kSize), map, kDt);
    CHECK(!slime.path().empty());  // so it takes the route
    CHECK(reaches(slime, squareAt(player, Player::kSize), map, 2.0f));
}

void testMemoryIsRefreshedDuringAttack() {
    const TileMap map = parse("@.............................\n");
    Enemy slime({48, 16}, EnemyKind::SwordSlime);
    slime.update(squareAt({80, 16}, Player::kSize), map, kDt);
    CHECK(slime.isWindingUp());
    // For the rest of the attack the player is too far away to hear, but in plain sight.
    for (int i = 0; i < 60; ++i) slime.update(squareAt({168, 16}, Player::kSize), map, kDt);
    CHECK(isInState(slime, "recover"));
    const int steps = stepsUntilIdle(slime, map, {940, 16});
    CHECK(steps >= 299 && steps <= 301);
}

void testHitGivesPlayerAway() {
    const TileMap map = parse(kWallBetween);
    const Rect behindWall = squareAt(map.playerSpawn(), Player::kSize);
    Enemy slime(map.enemySpawns()[0].center);
    slime.update(behindWall, map, kDt);
    CHECK(isInState(slime, "idle"));
    slime.takeHit(1, {0, -1});
    for (int i = 0; i < 30; ++i) slime.update(behindWall, map, kDt);
    CHECK(isInState(slime, "chase"));
}

void testHearsPlayerOnlyWhileChasing() {
    // The player always stays exactly on the other side of the pillar.
    const TileMap map = parse(kOneWall);
    const Vec2 pillar{80, 80};
    Enemy slime({80, 40});
    slime.update(squareAt({80, 20}, Player::kSize), map, kDt);
    for (int i = 0; i < 600; ++i) {
        slime.update(squareAt(pillar * 2.0f - slime.center(), Player::kSize), map, kDt);
        CHECK(isInState(slime, "chase"));
    }

    // Just as close, but this one has never seen the player.
    const TileMap wall = parse("@#s\n");
    Enemy unaware(wall.enemySpawns()[0].center);
    unaware.update(squareAt(wall.playerSpawn(), Player::kSize), wall, kDt);
    CHECK(isInState(unaware, "idle"));
}

// ---- Upgrades and levels ----

void testUpgradesStrengthenBothSides() {
    const Upgrades none;
    const Upgrades health = none.with(Upgrade::Health);
    CHECK(health.player().maxHealth > none.player().maxHealth);
    CHECK(health.enemy().maxHealth > none.enemy().maxHealth);
    CHECK(health.player().damage == none.player().damage);
    CHECK(health.enemy().damage == none.enemy().damage);

    const Upgrades damage = none.with(Upgrade::Damage);
    CHECK(damage.player().damage > none.player().damage);
    CHECK(damage.enemy().damage > none.enemy().damage);
    CHECK(damage.player().maxHealth == none.player().maxHealth);
    CHECK(damage.enemy().maxHealth == none.enemy().maxHealth);

    const Upgrades both = health.with(Upgrade::Damage);  // picks add up
    CHECK(both.player().maxHealth == health.player().maxHealth);
    CHECK(both.player().damage == damage.player().damage);
}

// Counted in hits, because that is what a player notices: a bigger number that
// rounds to the same number of hits changes nothing.
void testEveryPickCutsBothWays() {
    const Upgrades none;
    for (const Upgrades& before :
         {none, none.with(Upgrade::Damage), none.with(Upgrade::Health)}) {
        const Upgrades health = before.with(Upgrade::Health);
        CHECK(hitsToDie(health) > hitsToDie(before));
        CHECK(hitsToKill(health) > hitsToKill(before));

        const Upgrades damage = before.with(Upgrade::Damage);
        CHECK(hitsToKill(damage) < hitsToKill(before));
        CHECK(hitsToDie(damage) < hitsToDie(before));
        CHECK(hitsToKill(damage) >= 2);  // one hit would be too easy
    }
}

void testUpgradesReachTheFight() {
    const Upgrades stronger = Upgrades{}.with(Upgrade::Damage).with(Upgrade::Health);
    World world(parse("#######\n#@s...#\n#######\n"), stronger);
    CHECK(world.player().health() == stronger.player().maxHealth);
    CHECK(world.enemies()[0].health() == stronger.enemy().maxHealth);

    world.update(kStep, {.move = {1, 0}});
    swingOnce(world);
    CHECK(world.enemies()[0].health() == stronger.enemy().maxHealth - stronger.player().damage);

    for (int i = 0; i < 300 && !world.player().isHurt(); ++i) world.update(kStep, {});
    CHECK(world.player().health() == stronger.player().maxHealth - stronger.enemy().damage);
}

// All kinds share one set of numbers, so no pick can be free against one of them.
void testUpgradesReachEveryKind() {
    const Upgrades stronger = Upgrades{}.with(Upgrade::Health).with(Upgrade::Damage);
    World world(parse("#########\n#@......#\n#.......#\n#.......#\n#.......#\n#.s.S.c.#\n#......p#\n"
                      "#########\n"), stronger);
    CHECK(world.enemies().size() == 4);
    for (Enemy enemy : world.enemies()) {
        CHECK(enemy.damage() == stronger.enemy().damage);
        int hits = 0;
        for (; !enemy.isDead(); ++hits) {
            enemy.takeHit(stronger.player().damage, {0, 1});
            while (enemy.isHurt()) enemy.update({}, world.map(), kDt);
        }
        CHECK(hits == hitsToKill(stronger));
    }
}

void testHealthNeverGoesNegative() {
    Player player({0, 0});
    player.takeHit(100, {});
    CHECK(player.isDead() && player.health() == 0);
    Enemy enemy({0, 0});
    enemy.takeHit(100, {});
    CHECK(enemy.isDead() && enemy.health() == 0);
}

// Out of the menu, on level 1.
Campaign started(std::vector<TileMap> levels) {
    Campaign campaign(std::move(levels));
    campaign.start();
    return campaign;
}

// The slime is too far away to notice anybody.
const std::string kFarSlime = "###########\n#@.......s#\n###########\n";

// Three one-slime corridors of different lengths, so the levels can be told apart.
Campaign threeLevels() {
    std::vector<TileMap> levels;
    levels.push_back(parse("#######\n#@s...#\n#######\n"));
    levels.push_back(parse("########\n#@s....#\n########\n"));
    levels.push_back(parse("#########\n#@s.....#\n#########\n"));
    return started(std::move(levels));
}

// Walks at the slime and swings until the level is over one way or the other.
void fight(Campaign& campaign) {
    for (int i = 0; i < 3600 && campaign.phase() == Campaign::Phase::Playing; ++i) {
        const World& world = campaign.world();
        const bool right = world.enemies()[0].center().x > world.player().center().x;
        campaign.update(kStep, {.move = {right ? 1.0f : -1.0f, 0}, .attack = i % 22 == 1});
    }
}

void standStill(Campaign& campaign) {
    for (int i = 0; i < 3600 && campaign.phase() == Campaign::Phase::Playing; ++i) {
        campaign.update(kStep, {});
    }
}

void testCampaignFromStartToWin() {
    Campaign campaign = threeLevels();
    CHECK(campaign.levelNumber() == 1 && campaign.levelCount() == 3);
    CHECK(campaign.phase() == Campaign::Phase::Playing);

    fight(campaign);
    CHECK(campaign.phase() == Campaign::Phase::ChoosingUpgrade);
    CHECK(campaign.levelNumber() == 1);  // waits for the choice

    campaign.choose(Upgrade::Health);
    CHECK(campaign.phase() == Campaign::Phase::Playing);
    CHECK(campaign.levelNumber() == 2 && campaign.world().map().width() == 8);
    CHECK(campaign.world().player().health() == Upgrades{}.with(Upgrade::Health).player().maxHealth);

    fight(campaign);
    campaign.choose(Upgrade::Damage);
    CHECK(campaign.levelNumber() == 3 && campaign.world().map().width() == 9);
    CHECK(campaign.world().player().damage() == kPlayerBase.damage + 1);
    CHECK(campaign.world().player().maxHealth() > kPlayerBase.maxHealth);  // the first pick stays

    fight(campaign);
    CHECK(campaign.phase() == Campaign::Phase::Won);  // no upgrade after the last level

    campaign.newGame();
    CHECK(campaign.phase() == Campaign::Phase::Playing && campaign.levelNumber() == 1);
    CHECK(campaign.world().player().maxHealth() == kPlayerBase.maxHealth);
    CHECK(campaign.world().player().damage() == kPlayerBase.damage);
    CHECK(campaign.world().enemies()[0].damage() == kEnemyBase.damage);
}

void testRetryKeepsLevelAndUpgrades() {
    Campaign campaign = threeLevels();
    fight(campaign);
    campaign.choose(Upgrade::Damage);
    campaign.update(kStep / 4, {.attack = true});  // a press no step has used yet
    standStill(campaign);
    CHECK(campaign.phase() == Campaign::Phase::Dead);

    campaign.retryLevel();
    CHECK(campaign.phase() == Campaign::Phase::Playing && campaign.levelNumber() == 2);
    const World& world = campaign.world();
    CHECK(world.player().health() == world.player().maxHealth() && !world.player().isHurt());
    CHECK(world.player().damage() == kPlayerBase.damage + 1);
    CHECK(world.enemies().size() == 1);
    CHECK(world.enemies()[0].health() == world.enemies()[0].maxHealth());
    CHECK(near(world.player().center().x, 48) && near(world.enemies()[0].center().x, 80));

    campaign.update(kStep, {});
    CHECK(!world.player().isSwinging());  // no key press carries over
}

void testButtonsOnlyWorkOnTheirScreen() {
    Campaign campaign = threeLevels();
    campaign.choose(Upgrade::Health);  // still playing
    campaign.newGame();
    campaign.update(kStep, {.move = {1, 0}});
    const float moved = campaign.world().player().center().x;
    campaign.retryLevel();
    CHECK(campaign.levelNumber() == 1 && near(campaign.world().player().center().x, moved));
    CHECK(campaign.world().player().maxHealth() == kPlayerBase.maxHealth);

    fight(campaign);
    campaign.retryLevel();
    campaign.newGame();
    CHECK(campaign.phase() == Campaign::Phase::ChoosingUpgrade);
}

void testClearedLevelIsFrozen() {
    Campaign campaign = threeLevels();
    fight(campaign);
    const float x = campaign.world().player().center().x;
    const float alpha = campaign.world().alpha();
    campaign.update(kStep * 1.5, {.move = {-1, 0}, .attack = true});
    CHECK(near(campaign.world().player().center().x, x) && near(campaign.world().alpha(), alpha));
}

// ---- Menu and pause ----

void testGameBeginsInMenu() {
    Campaign campaign({parse("time 10\n" + kFarSlime)});
    CHECK(campaign.phase() == Campaign::Phase::Menu);
    const float x = campaign.world().player().center().x;

    for (int i = 0; i < 60; ++i) campaign.update(kStep, {.move = {1, 0}, .attack = true});
    campaign.togglePause();  // there is nothing to pause yet
    campaign.backToMenu();
    campaign.newGame();
    CHECK(campaign.phase() == Campaign::Phase::Menu);
    CHECK(near(campaign.world().player().center().x, x) && near(campaign.world().timeLeft(), 10));

    campaign.start();
    CHECK(campaign.phase() == Campaign::Phase::Playing && campaign.levelNumber() == 1);
    campaign.update(kStep, {});
    CHECK(!campaign.world().player().isSwinging());  // no key press carries over
}

// Two players press the same keys at the same time, but one keeps pausing. If the pause
// stops everything, and nothing is lost or added, both fights stay exactly the same.
void testPauseChangesNothing() {
    // The spitter keeps shots in the air, and the charger dashes.
    const std::string room = "time 20\n############\n#@.....c..p#\n#..........#\n############\n";
    Campaign steady = started({parse(room)});
    Campaign pausing = started({parse(room)});
    bool sawShot = false;
    bool sawDash = false;
    for (int i = 0; i < 1500; ++i) {
        const PlayerInput input{.move = {i % 90 < 45 ? 1.0f : -1.0f, i % 50 < 25 ? 1.0f : -1.0f},
                                .attack = i % 40 == 0};
        steady.update(kStep * 0.7, input);
        pausing.update(kStep * 0.7, input);

        if (i % 7 == 0) {
            const Campaign::Phase before = pausing.phase();
            pausing.togglePause();
            CHECK(pausing.phase() == Campaign::Phase::Paused);
            for (int wait = 0; wait < 5; ++wait) pausing.update(0.1, {.move = {0, 1}, .attack = true});
            pausing.togglePause();
            CHECK(pausing.phase() == before);
        }

        const World& a = steady.world();
        const World& b = pausing.world();
        CHECK(steady.phase() == pausing.phase());
        CHECK(a.timeLeft() == b.timeLeft() && a.alpha() == b.alpha());
        CHECK(a.player().center().x == b.player().center().x);
        CHECK(a.player().center().y == b.player().center().y);
        CHECK(a.player().health() == b.player().health());
        CHECK(a.player().isSwinging() == b.player().isSwinging());
        CHECK(a.enemies().size() == b.enemies().size() && a.shots().size() == b.shots().size());
        for (std::size_t e = 0; e < a.enemies().size(); ++e) {
            CHECK(a.enemies()[e].center().x == b.enemies()[e].center().x);
            CHECK(a.enemies()[e].health() == b.enemies()[e].health());
            sawDash = sawDash || a.enemies()[e].isDashing();
        }
        sawShot = sawShot || !a.shots().empty();
    }
    CHECK(sawShot && sawDash);
    CHECK(steady.phase() != Campaign::Phase::Playing);  // the fight had an end, too
}

// The pause lies over whatever was on screen, and nothing behind it can be pressed.
void testPauseOnEveryScreen() {
    const auto checkPause = [](Campaign& campaign) {
        const Campaign::Phase before = campaign.phase();
        const int level = campaign.levelNumber();
        campaign.togglePause();
        campaign.start();
        campaign.choose(Upgrade::Health);
        campaign.retryLevel();
        campaign.newGame();
        CHECK(campaign.phase() == Campaign::Phase::Paused);
        campaign.togglePause();
        CHECK(campaign.phase() == before && campaign.levelNumber() == level);

        Campaign leaving = campaign;  // a copy, so that the original can go on
        leaving.togglePause();
        leaving.backToMenu();
        CHECK(leaving.phase() == Campaign::Phase::Menu);
    };

    Campaign campaign = threeLevels();
    checkPause(campaign);
    standStill(campaign);
    CHECK(campaign.phase() == Campaign::Phase::Dead);
    checkPause(campaign);

    campaign.retryLevel();
    fight(campaign);
    CHECK(campaign.phase() == Campaign::Phase::ChoosingUpgrade);
    checkPause(campaign);
    campaign.choose(Upgrade::Damage);
    fight(campaign);
    campaign.choose(Upgrade::Damage);
    fight(campaign);
    CHECK(campaign.phase() == Campaign::Phase::Won);
    checkPause(campaign);

    Campaign slow = started({parse("time 1\n" + kFarSlime)});
    standStill(slow);
    CHECK(slow.phase() == Campaign::Phase::TimeUp);
    checkPause(slow);
}

void testBackToMenuStartsOver() {
    Campaign campaign = threeLevels();
    fight(campaign);
    campaign.choose(Upgrade::Health);
    fight(campaign);
    campaign.choose(Upgrade::Damage);
    campaign.backToMenu();  // only from the pause
    CHECK(campaign.phase() == Campaign::Phase::Playing && campaign.levelNumber() == 3);

    campaign.togglePause();
    campaign.backToMenu();
    CHECK(campaign.phase() == Campaign::Phase::Menu && campaign.levelNumber() == 1);

    campaign.start();
    CHECK(campaign.phase() == Campaign::Phase::Playing);  // not still paused
    CHECK(campaign.world().map().width() == 7 && campaign.world().enemies().size() == 1);
    CHECK(campaign.world().player().health() == kPlayerBase.maxHealth);
    CHECK(campaign.world().player().maxHealth() == kPlayerBase.maxHealth);
    CHECK(campaign.world().player().damage() == kPlayerBase.damage);
    CHECK(campaign.world().enemies()[0].maxHealth() == kEnemyBase.maxHealth);
    CHECK(campaign.world().enemies()[0].damage() == kEnemyBase.damage);

    fight(campaign);
    campaign.choose(Upgrade::Damage);  // the only upgrade now: the old ones are forgotten
    CHECK(campaign.world().player().maxHealth() == kPlayerBase.maxHealth);
    CHECK(campaign.world().player().damage() == kPlayerBase.damage + 1);
}

std::string campaignError(std::vector<TileMap> levels) {
    try {
        const Campaign campaign(std::move(levels));
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return "";
}

void testCampaignRejectsBadLevels() {
    CHECK(campaignError({}) == "the game has no levels");
    CHECK(campaignError({parse("@s\n"), parse("@.\n")}) == "level 2 has no enemies");
}

// ---- Countdown ----

void testCountdown() {
    World world(parse(std::string("time 2\n") + kBoxRoom));
    CHECK(near(world.timeLeft(), 2));
    waitFor(world, 0.5);
    CHECK(near(world.timeLeft(), 1.5f, 0.001f));
    world.update(kStep / 4, {});  // too short a frame to run a step
    CHECK(near(world.timeLeft(), 1.5f, 0.001f));

    waitFor(world, 1.5 - kStep);
    CHECK(!world.isTimeUp());  // one step to go
    world.update(kStep, {});
    CHECK(world.isTimeUp() && near(world.timeLeft(), 0));

    World noLimit(parse(kBoxRoom));
    waitFor(noLimit, 5);
    CHECK(!noLimit.isTimeUp() && near(noLimit.timeLeft(), 0));
}

void testTimeUpFreezesTheWorld() {
    World world(parse("time 1\n############\n#@.........#\n############\n"));
    const PlayerInput right{.move = {1, 0}};
    for (int i = 0; i < 59; ++i) world.update(kStep, right);
    const float before = world.player().center().x;
    world.update(kStep * 10, right);  // a slow frame, but the time ends on its first step
    CHECK(world.isTimeUp());
    CHECK(near(world.player().center().x, before + Player::kMaxSpeed * kDt));

    const float alpha = world.alpha();
    world.update(kStep / 3, right);
    CHECK(near(world.alpha(), alpha));
    for (int i = 0; i < 60; ++i) world.update(kStep, right);
    CHECK(near(world.player().center().x, before + Player::kMaxSpeed * kDt));
}

// kFarSlime is too far away to notice anybody. So waiting before the fight only moves
// the whole fight to later, and it can be made to end on any step.
//
// Waits, then walks at the slime, with or without swinging, until the level is over.
// Returns how many steps that took.
int playAfterWaiting(Campaign& campaign, int wait, bool swings) {
    for (int i = 0; i < wait; ++i) campaign.update(kStep, {});
    int steps = 0;
    for (; steps < 3600 && campaign.phase() == Campaign::Phase::Playing; ++steps) {
        const World& world = campaign.world();
        const bool right = world.enemies()[0].center().x > world.player().center().x;
        campaign.update(kStep, {.move = {right ? 1.0f : -1.0f, 0}, .attack = swings && steps % 22 == 1});
    }
    return wait + steps;
}

void testKillOnTheLastStepCounts() {
    for (const bool swings : {true, false}) {
        const Campaign::Phase ending = swings ? Campaign::Phase::Won : Campaign::Phase::Dead;
        Campaign noLimit = started({parse(kFarSlime)});
        const int fightSteps = playAfterWaiting(noLimit, 0, swings);
        CHECK(noLimit.phase() == ending);

        constexpr int kLimitSteps = 20 * 60;
        Campaign inTime = started({parse("time 20\n" + kFarSlime)});
        CHECK(playAfterWaiting(inTime, kLimitSteps - fightSteps, swings) == kLimitSteps);
        CHECK(inTime.world().isTimeUp());  // both at once
        CHECK(inTime.phase() == ending);

        Campaign tooLate = started({parse("time 20\n" + kFarSlime)});
        CHECK(playAfterWaiting(tooLate, kLimitSteps - fightSteps + 1, swings) == kLimitSteps);
        CHECK(tooLate.phase() == Campaign::Phase::TimeUp);
    }
}

void testClockStopsWhenTheLevelIsOver() {
    for (const bool swings : {true, false}) {
        Campaign campaign = started({parse("time 60\n" + kFarSlime)});
        playAfterWaiting(campaign, 0, swings);
        const float left = campaign.world().timeLeft();
        CHECK(left > 0);
        for (int i = 0; i < 60; ++i) campaign.update(kStep, {});
        CHECK(near(campaign.world().timeLeft(), left, 0.0001f));
    }
}

void testRetryAfterTimeUp() {
    Campaign campaign = started({parse("#######\n#@s...#\n#######\n"),
                                 parse(std::string("time 2\n") + kSlimeNextDoor)});
    fight(campaign);
    campaign.choose(Upgrade::Damage);
    standStill(campaign);
    CHECK(campaign.phase() == Campaign::Phase::TimeUp);
    CHECK(campaign.world().player().health() < campaign.world().player().maxHealth());

    campaign.choose(Upgrade::Health);  // these belong to other screens
    campaign.newGame();
    CHECK(campaign.phase() == Campaign::Phase::TimeUp);

    campaign.retryLevel();
    CHECK(campaign.phase() == Campaign::Phase::Playing && campaign.levelNumber() == 2);
    CHECK(near(campaign.world().timeLeft(), 2));
    CHECK(campaign.world().player().health() == campaign.world().player().maxHealth());
    CHECK(campaign.world().player().damage() == kPlayerBase.damage + 1);
}

// ---- The real maps ----

// Every tile the player can walk to, as a grid of flags.
std::vector<bool> reachable(const TileMap& map) {
    const auto index = [&](int col, int row) {
        return static_cast<std::size_t>(row * map.width() + col);
    };
    std::vector<bool> seen(static_cast<std::size_t>(map.width() * map.height()), false);
    std::vector<std::pair<int, int>> open{{static_cast<int>(map.playerSpawn().x) / TileMap::kTileSize,
                                           static_cast<int>(map.playerSpawn().y) / TileMap::kTileSize}};
    while (!open.empty()) {
        const auto [col, row] = open.back();
        open.pop_back();
        if (map.isSolid(col, row) || seen[index(col, row)]) continue;
        seen[index(col, row)] = true;
        for (const auto& [dc, dr] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            open.emplace_back(col + dc, row + dr);
        }
    }
    return seen;
}

int countOf(const TileMap& map, EnemyKind kind) {
    return static_cast<int>(std::count_if(map.enemySpawns().begin(), map.enemySpawns().end(),
                                          [&](const EnemySpawn& spawn) { return spawn.kind == kind; }));
}

void testRealLevels() {
    std::size_t enemiesBefore = 0;
    int level = 0;
    for (const char* name : {"level1.txt", "level2.txt", "level3.txt"}) {
        ++level;
        const TileMap map = TileMap::fromFile(std::string("assets/maps/") + name);
        // Or a player could wait for ever. Below a minute it is surely a typing mistake.
        CHECK(map.timeLimit() >= 60);
        const std::vector<bool> canReach = reachable(map);
        for (const EnemySpawn& spawn : map.enemySpawns()) {
            const int col = static_cast<int>(spawn.center.x) / TileMap::kTileSize;
            const int row = static_cast<int>(spawn.center.y) / TileMap::kTileSize;
            CHECK(canReach[static_cast<std::size_t>(row * map.width() + col)]);
            // Nobody attacks before you have moved.
            CHECK(length(spawn.center - map.playerSpawn()) > Enemy::kSightRange);
        }
        CHECK(map.enemySpawns().size() > enemiesBefore);  // each level has more
        enemiesBefore = map.enemySpawns().size();

        // New kinds arrive one level at a time.
        CHECK(countOf(map, EnemyKind::SwordSlime) > 0);
        CHECK((countOf(map, EnemyKind::Charger) > 0) == (level >= 2));
        CHECK((countOf(map, EnemyKind::Spitter) > 0) == (level >= 3));

        // Swords reach past two solid tiles that only touch at a corner.
        for (int row = 0; row + 1 < map.height(); ++row) {
            for (int col = 0; col + 1 < map.width(); ++col) {
                const bool a = map.isSolid(col, row), b = map.isSolid(col + 1, row);
                const bool c = map.isSolid(col, row + 1), d = map.isSolid(col + 1, row + 1);
                CHECK(!(a == d && b == c && a != b));
            }
        }

        // Nothing is one tile wide, so there is always room to step aside from a dash:
        // every floor tile is part of a square of two by two.
        const auto isRoomy = [&](int col, int row) {
            return !map.isSolid(col, row) && !map.isSolid(col + 1, row) &&
                   !map.isSolid(col, row + 1) && !map.isSolid(col + 1, row + 1);
        };
        for (int row = 0; row < map.height(); ++row) {
            for (int col = 0; col < map.width(); ++col) {
                CHECK(map.isSolid(col, row) || isRoomy(col, row) || isRoomy(col - 1, row) ||
                      isRoomy(col, row - 1) || isRoomy(col - 1, row - 1));
            }
        }
    }
}

// The player stands at the spawn and every slime of the level has to get close enough to
// attack, or within a sword's reach for a plain slime.
void testEverySlimeFindsTheSpawn() {
    for (const char* name : {"level1.txt", "level2.txt", "level3.txt"}) {
        const TileMap map = TileMap::fromFile(std::string("assets/maps/") + name);
        const Rect player = squareAt(map.playerSpawn(), Player::kSize);
        for (const EnemySpawn& spawn : map.enemySpawns()) {
            Enemy slime(spawn.center, spawn.kind);
            // The far rooms are more than one memory away, so remind it each time it has
            // forgotten: for one step the player is right where the slime is.
            for (int reminders = 0; reminders < 12; ++reminders) {
                slime.update(slime.hitbox(), map, kDt);
                CHECK(!isInState(slime, "idle"));
                if (reaches(slime, player, map, Enemy::kMemoryTime)) break;
            }
            CHECK(slime.isWindingUp() ||
                  length(slime.center() - map.playerSpawn()) <= Enemy::kSwing.range);
        }
    }
}

// ---- Events and sounds ----

using Events = std::vector<Event>;

int countOf(const Events& events, Event event) {
    return static_cast<int>(std::count(events.begin(), events.end(), event));
}

// Plays with everybody in one room and compares every step before and after: whatever
// changed was reported exactly once, and nothing else was.
void testEventsMatchTheFight() {
    const TileMap room = parse(
        "############\n#@.........#\n#....s.....#\n#..S....c..#\n#........p.#\n############\n");
    std::vector<int> seen(kEventCount);
    for (int round = 0; round < 40; ++round) {
        World world(room);
        for (int i = 0; i < 3600 && !world.player().isDead() && !world.isCleared(); ++i) {
            const World before = world;
            // Runs in circles, a different one each round, and swings all the time.
            const float angle = static_cast<float>(i) * (0.015f + 0.004f * static_cast<float>(round));
            const Events events = world.update(
                kStep, {.move = {std::cos(angle), std::sin(angle)}, .attack = i % (5 + round) == 0});
            for (const Event event : events) ++seen[static_cast<std::size_t>(event)];

            const bool swings = world.player().isSwinging() && !before.player().isSwinging();
            CHECK(countOf(events, Event::PlayerSwing) == (swings ? 1 : 0));
            const bool hurt = world.player().health() < before.player().health();
            CHECK(countOf(events, Event::PlayerHurt) == (hurt ? 1 : 0));
            const std::size_t killed = before.enemies().size() - world.enemies().size();
            CHECK(countOf(events, Event::SlimeKilled) == static_cast<int>(killed));
            if (killed > 0) continue;  // the slimes don't line up with those of before

            int hits = 0, warnings = 0, swordSwings = 0, dashes = 0, spits = 0;
            for (std::size_t e = 0; e < world.enemies().size(); ++e) {
                const Enemy& then = before.enemies()[e];
                const Enemy& now = world.enemies()[e];
                hits += now.health() < then.health();
                warnings += now.isWindingUp() && !then.isWindingUp();
                swordSwings += now.isSwinging() && !then.isSwinging();
                dashes += now.isDashing() && !then.isDashing();
                spits += now.isSpitting();
            }
            CHECK(countOf(events, Event::SlimeHit) == hits);
            CHECK(countOf(events, Event::Warning) == warnings);
            CHECK(countOf(events, Event::SlimeSwing) == swordSwings);
            CHECK(countOf(events, Event::Dash) == dashes);
            CHECK(countOf(events, Event::Spit) == spits);
        }
    }
    for (int i = 0; i <= static_cast<int>(Event::Spit); ++i) CHECK(seen[static_cast<std::size_t>(i)] > 0);
}

// A fast frame may run no step and a slow one several. Either way nothing gets lost and
// nothing is reported twice.
void testEventsAtAnyFrameRate() {
    World fast(parse(kBoxRoom));
    CHECK(fast.update(kStep / 4, {.attack = true}).empty());  // no step yet
    CHECK(fast.update(kStep, {}) == Events{Event::PlayerSwing});
    CHECK(fast.update(kStep / 4, {}).empty());

    World slow(parse("time 3\n" + kFarSlime));
    CHECK(slow.update(kStep * 13, {.attack = true}) == Events{Event::PlayerSwing});
    waitFor(slow, 0.7);
    CHECK((slow.update(kStep * 13, {.attack = true}) == Events{Event::PlayerSwing, Event::Tick}));
}

void testLastSecondsTick() {
    World world(parse("time 12\n" + kFarSlime));
    std::vector<float> ticks;
    while (!world.isTimeUp()) {
        for (const Event event : world.update(kStep, {})) {
            CHECK(event == Event::Tick);
            ticks.push_back(world.timeLeft());
        }
    }
    CHECK(world.update(1.0, {.attack = true}).empty());  // the time is up
    CHECK(ticks.size() == World::kLastSeconds);
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        CHECK(near(ticks[i], static_cast<float>(World::kLastSeconds) - static_cast<float>(i), 0.001f));
    }

    World noLimit(parse(kBoxRoom));
    for (int i = 0; i < 1000; ++i) CHECK(noLimit.update(kStep, {}).empty());
}

// The end of a level is reported once, by the update that ends it, and then all is quiet.
void testLevelEndIsReportedOnce() {
    const auto lastEvents = [](Campaign& campaign, bool swings) {
        Events events;
        for (int i = 0; i < 3600 && campaign.phase() == Campaign::Phase::Playing; ++i) {
            for (const Event event : {Event::LevelCleared, Event::LevelLost, Event::GameWon}) {
                CHECK(countOf(events, event) == 0);  // not before it is over
            }
            const World& world = campaign.world();
            const bool right = world.enemies()[0].center().x > world.player().center().x;
            events = campaign.update(
                kStep, {.move = {right ? 1.0f : -1.0f, 0}, .attack = swings});
        }
        CHECK(campaign.phase() != Campaign::Phase::Playing);
        CHECK(campaign.update(1.0, {.attack = true}).empty());
        campaign.togglePause();
        CHECK(campaign.update(1.0, {.attack = true}).empty());
        campaign.togglePause();
        return events;
    };

    const std::string level = "#######\n#@s...#\n#######\n";
    Campaign campaign({parse(level), parse(level)});
    CHECK(campaign.update(1.0, {.attack = true}).empty());  // the menu
    campaign.start();
    CHECK((lastEvents(campaign, false) == Events{Event::PlayerHurt, Event::LevelLost}));
    campaign.retryLevel();
    CHECK((lastEvents(campaign, true) == Events{Event::PlayerSwing, Event::SlimeKilled, Event::LevelCleared}));
    campaign.choose(Upgrade::Damage);
    CHECK((lastEvents(campaign, true) == Events{Event::PlayerSwing, Event::SlimeKilled, Event::GameWon}));

    Campaign slow = started({parse("time 1\n" + kFarSlime)});
    CHECK(lastEvents(slow, false) == Events{Event::LevelLost});
}

void testEverySoundIsClean() {
    std::vector<std::vector<float>> sounds;
    for (int i = 0; i < kEventCount; ++i) {
        const std::vector<float> sound = makeSound(static_cast<Event>(i));
        CHECK(sound.size() > kSampleRate / 50 && sound.size() < 2 * kSampleRate);
        if (sound.empty()) continue;
        const auto louder = [](float a, float b) { return std::fabs(a) < std::fabs(b); };
        const float peak = std::fabs(*std::max_element(sound.begin(), sound.end(), louder));
        CHECK(peak > 0.05f && peak < 1.0f);  // can be heard, and is not cut off
        CHECK(near(sound.front(), 0, 0.001f) && near(sound.back(), 0, 0.001f));  // or it clicks
        CHECK(std::find(sounds.begin(), sounds.end(), sound) == sounds.end());   // like no other
        CHECK(makeSound(static_cast<Event>(i)) == sound);  // the same every time
        sounds.push_back(sound);
    }
}

// ---- Time ----

void testFixedTimestep() {
    FixedTimestep at144;
    int steps = 0;
    for (int i = 0; i < 1440; ++i) steps += at144.advance(1.0 / 144.0);
    CHECK(steps >= 599 && steps <= 601);  // ten seconds
    CHECK(at144.alpha() >= 0.0f && at144.alpha() <= 1.0f);

    FixedTimestep at30;  // needs two steps per frame
    steps = 0;
    for (int i = 0; i < 300; ++i) steps += at30.advance(1.0 / 30.0);
    CHECK(steps >= 599 && steps <= 601);

    FixedTimestep stalled;
    const int burst = stalled.advance(10.0);  // a long stall is capped at 0.25 s
    CHECK(burst >= 14 && burst <= 15);
}

}  // namespace

int main() {
    testMapLoading();
    testMapErrors();
    testEnemySpawns();
    testMapTimeLimit();
    testOverlaps();
    testStopsFlushInEveryDirection();
    testFreeMoveIsExact();
    testNoTunnelling();
    testSlidesAlongWall();
    testDiagonalMoveOntoCorner();
    testRoundingAtWallEdge();
    testTinyPushesNeverLeakIntoWall();
    testPlayerSpeed();
    testPlayerStopsAtWall();
    testSwordFollowsFacingAndEnds();
    testAttackCooldown();
    testQuickPressIsNotLostOrRepeated();
    testEnemyChasesOnlyInSight();
    testOneSwingHitsOnce();
    testSlimeDiesAfterEnoughHits();
    testSwordMissesBehind();
    testSwordDoesNotReachThroughWall();
    testKnockbackStopsAtWall();
    testPlayerHitIsBrieflyUnhittable();
    testSlimeTouchHurtsAndPushesAway();
    testStunnedSlimeCannotHurt();
    testYourHitCountsFirst();
    testDeathFreezesTheWorld();
    testSwordSlimeAttackCycle();
    testSteppingBackDodgesSwing();
    testSwordSlimeAimIsFixedDuringAttack();
    testHittingCancelsAttack();
    testHitDuringSwing();
    testPlainSlimeNeverSwings();
    testSwordSlimeDoesNotAttackThroughWall();
    testChargerAttackCycle();
    testChargerNeedsClearRun();
    testSteppingAsideAvoidsDash();
    testSteppingAsideInCorridor();
    testDashHurtsOnceAndGoesThrough();
    testDashGetsPastCorner();
    testWallsAndWaterStopDash();
    testHitCancelsDashOnlyDuringWarning();
    testNobodyHoldsUpDash();
    testTappingInCorridorLosesToCharger();
    testWarningProgress();
    testRestIsTheOpening();
    testSpitterAttackCycle();
    testShotHurtsAndIsSpent();
    testShotsFlyOverWaterButNotThroughWalls();
    testWallStopsShot();
    testEveryShotCanBeDodged();
    testShotIsRound();
    testShotIsBlendedForDrawing();
    testTwoShotsInTheAir();
    testSpitterKeepsItsDistance();
    testSpitterDoesNotDitherAtCorner();
    testSpitterLooksForPlayerBehindWall();
    testHitCancelsShot();
    testSpitterHoldsShotWithoutSight();
    testNoShotHitsAfterTheLastKill();
    testSpitterCanAlwaysBeCaught();
    testSlimesDoNotStack();
    testPushingApartRespectsWalls();
    testSlimesDoNotBlockEachOther();
    testEveryKindTouchesAndIsPushedApart();
    testTilePositions();
    testCanWalkStraight();
    testCanSee();
    testFindPathIsShortest();
    testFindPathDoesNotCutCorners();
    testFindPathWithoutRoute();
    testSlimeNoticesOnlyWhatItSees();
    testSlimeGetsAroundWall();
    testSlimeSkipsAheadAndGoesBack();
    testRouteChangesWithBothTiles();
    testSlimeGetsAroundPool();
    testSlimeForgetsPlayer();
    testStateNames();
    testFindPathBetweenAllTiles();
    testMemoryIsRefreshed();
    testMemoryRunsDuringAttack();
    testSwordSlimeAtCorner();
    testEverySlimeHasItsOwnRoute();
    testSlimeUsesItsWholeBodyAtCorners();
    testMemoryIsRefreshedDuringAttack();
    testHitGivesPlayerAway();
    testHearsPlayerOnlyWhileChasing();
    testUpgradesStrengthenBothSides();
    testEveryPickCutsBothWays();
    testUpgradesReachTheFight();
    testUpgradesReachEveryKind();
    testHealthNeverGoesNegative();
    testCampaignFromStartToWin();
    testRetryKeepsLevelAndUpgrades();
    testButtonsOnlyWorkOnTheirScreen();
    testClearedLevelIsFrozen();
    testGameBeginsInMenu();
    testPauseChangesNothing();
    testPauseOnEveryScreen();
    testBackToMenuStartsOver();
    testCampaignRejectsBadLevels();
    testCountdown();
    testTimeUpFreezesTheWorld();
    testKillOnTheLastStepCounts();
    testClockStopsWhenTheLevelIsOver();
    testRetryAfterTimeUp();
    testRealLevels();
    testEverySlimeFindsTheSpawn();
    testEventsMatchTheFight();
    testEventsAtAnyFrameRate();
    testLastSecondsTick();
    testLevelEndIsReportedOnce();
    testEverySoundIsClean();
    testFixedTimestep();

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
