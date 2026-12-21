// Logic tests. No framework: CHECK records a failure and carries on.
#include "Campaign.h"
#include "Collision.h"
#include "Enemy.h"
#include "FixedTimestep.h"
#include "Player.h"
#include "TileMap.h"
#include "World.h"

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
    CHECK(parseError("@.@\n") == "map row 1 has a second player spawn '@'");
    CHECK(parseError("@..\n..\n") == "map row 2 is 2 tiles wide, expected 3");
    CHECK(parseError("@.\n.x\n") == "map row 2, column 2: unknown tile 'x'");
}

void testEnemySpawns() {
    const TileMap map = parse("@.s\nS..\n");
    CHECK(map.enemySpawns().size() == 2);
    const EnemySpawn first = map.enemySpawns()[0];
    const EnemySpawn second = map.enemySpawns()[1];
    CHECK(near(first.center.x, 80) && near(first.center.y, 16) && first.kind == EnemyKind::Slime);
    CHECK(near(second.center.x, 16) && near(second.center.y, 48));
    CHECK(second.kind == EnemyKind::SwordSlime);
    CHECK(map.at(2, 0) == Tile::Floor);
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
    World world(parse("#####\n#@#s#\n#####\n"));
    // Both end up pressed against the wall between them.
    for (int i = 0; i < 60; ++i) world.update(kStep, {.move = {1, 0}});
    swingOnce(world);
    CHECK(near(world.player().hitbox().x + Player::kSize, 64));
    CHECK(near(world.enemies()[0].hitbox().x, 96));
    CHECK(world.enemies()[0].health() == kEnemyBase.maxHealth);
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

void testPlainSlimeNeverSwings() {
    World world(parse(kSlimeNextDoor));
    for (int i = 0; i < 600; ++i) {
        world.update(kStep, {});
        CHECK(!world.enemies()[0].isWindingUp() && !world.enemies()[0].isSwinging());
    }
}

void testSwordSlimeDoesNotAttackThroughWall() {
    World world(parse("#####\n#@#S#\n#####\n"));
    for (int i = 0; i < 300; ++i) world.update(kStep, {.move = {1, 0}});
    CHECK(near(world.enemies()[0].hitbox().x, 96));  // pressed against the wall
    CHECK(!world.enemies()[0].isWindingUp());
    CHECK(world.player().health() == kPlayerBase.maxHealth);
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

void testHealthNeverGoesNegative() {
    Player player({0, 0});
    player.takeHit(100, {});
    CHECK(player.isDead() && player.health() == 0);
    Enemy enemy({0, 0});
    enemy.takeHit(100, {});
    CHECK(enemy.isDead() && enemy.health() == 0);
}

// Three one-slime corridors of different lengths, so the levels can be told apart.
Campaign threeLevels() {
    std::vector<TileMap> levels;
    levels.push_back(parse("#######\n#@s...#\n#######\n"));
    levels.push_back(parse("########\n#@s....#\n########\n"));
    levels.push_back(parse("#########\n#@s.....#\n#########\n"));
    return Campaign(std::move(levels));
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

void testRealLevels() {
    std::size_t enemiesBefore = 0;
    int swordsBefore = 0;
    for (const char* name : {"level1.txt", "level2.txt", "level3.txt"}) {
        const TileMap map = TileMap::fromFile(std::string("assets/maps/") + name);
        const std::vector<bool> canReach = reachable(map);
        int swords = 0;
        for (const EnemySpawn& spawn : map.enemySpawns()) {
            const int col = static_cast<int>(spawn.center.x) / TileMap::kTileSize;
            const int row = static_cast<int>(spawn.center.y) / TileMap::kTileSize;
            CHECK(canReach[static_cast<std::size_t>(row * map.width() + col)]);
            // Nobody attacks before you have moved.
            CHECK(length(spawn.center - map.playerSpawn()) > Enemy::kSightRange);
            if (spawn.kind == EnemyKind::SwordSlime) ++swords;
        }
        CHECK(map.enemySpawns().size() > enemiesBefore);  // each level is harder
        CHECK(swords > swordsBefore);
        enemiesBefore = map.enemySpawns().size();
        swordsBefore = swords;

        // Swords reach past two solid tiles that only touch at a corner.
        for (int row = 0; row + 1 < map.height(); ++row) {
            for (int col = 0; col + 1 < map.width(); ++col) {
                const bool a = map.isSolid(col, row), b = map.isSolid(col + 1, row);
                const bool c = map.isSolid(col, row + 1), d = map.isSolid(col + 1, row + 1);
                CHECK(!(a == d && b == c && a != b));
            }
        }
    }
}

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
    testDeathFreezesTheWorld();
    testSwordSlimeAttackCycle();
    testSteppingBackDodgesSwing();
    testSwordSlimeAimIsFixedDuringAttack();
    testHittingCancelsAttack();
    testPlainSlimeNeverSwings();
    testSwordSlimeDoesNotAttackThroughWall();
    testSlimesDoNotStack();
    testPushingApartRespectsWalls();
    testUpgradesStrengthenBothSides();
    testEveryPickCutsBothWays();
    testUpgradesReachTheFight();
    testHealthNeverGoesNegative();
    testCampaignFromStartToWin();
    testRetryKeepsLevelAndUpgrades();
    testButtonsOnlyWorkOnTheirScreen();
    testClearedLevelIsFrozen();
    testCampaignRejectsBadLevels();
    testRealLevels();
    testFixedTimestep();

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
