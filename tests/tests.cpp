// Logic tests. No framework: CHECK records a failure and carries on.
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
    CHECK(world.enemies()[0].health() == Enemy::kMaxHealth - Player::kSwordDamage);
    CHECK(world.enemies()[0].center().x > before + 5);  // knocked away
}

void testThreeHitsKill() {
    World world(parse("#######\n#@s...#\n#######\n"));
    world.update(kStep, {.move = {1, 0}});
    int swings = 0;
    while (!world.enemies().empty() && swings < 20) {
        for (int i = 0; i < 60; ++i) world.update(kStep, {});  // let it walk back
        swingOnce(world);
        ++swings;
    }
    CHECK(swings == 3);
}

void testSwordMissesBehind() {
    World world(parse("#######\n#..s@.#\n#######\n"));
    world.update(kStep, {.move = {1, 0}});
    swingOnce(world);
    CHECK(world.enemies()[0].health() == Enemy::kMaxHealth);
}

void testSwordDoesNotReachThroughWall() {
    World world(parse("#####\n#@#s#\n#####\n"));
    // Both end up pressed against the wall between them.
    for (int i = 0; i < 60; ++i) world.update(kStep, {.move = {1, 0}});
    swingOnce(world);
    CHECK(near(world.player().hitbox().x + Player::kSize, 64));
    CHECK(near(world.enemies()[0].hitbox().x, 96));
    CHECK(world.enemies()[0].health() == Enemy::kMaxHealth);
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
    CHECK(player.health() == Player::kMaxHealth - 1);
    CHECK(near(player.velocity().x, Player::kKnockbackSpeed));

    for (int i = 0; i < 50; ++i) player.update({}, map, kDt);
    player.takeHit(1, {});
    CHECK(player.health() == Player::kMaxHealth - 1);  // 0.83 s: too soon
    for (int i = 0; i < 12; ++i) player.update({}, map, kDt);
    player.takeHit(1, {});
    CHECK(player.health() == Player::kMaxHealth - 2);  // 1.03 s
}

void testSlimeTouchHurtsAndPushesAway() {
    World world(parse("########\n#..@.s.#\n########\n"));
    const float startX = world.player().center().x;
    CHECK(world.player().health() == Player::kMaxHealth);
    for (int i = 0; i < 120 && !world.player().isHurt(); ++i) world.update(kStep, {});
    CHECK(world.player().health() == Player::kMaxHealth - Enemy::kTouchDamage);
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
    CHECK(world.player().health() == Player::kMaxHealth);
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
    CHECK(steps > 240);  // five hits at least a second apart

    const Vec2 player = world.player().center();
    const Vec2 enemy = world.enemies()[0].center();
    const float alpha = world.alpha();
    world.update(kStep / 3, {});
    CHECK(near(world.alpha(), alpha));  // or the frozen picture would tremble
    for (int i = 0; i < 60; ++i) world.update(kStep, {.move = {1, 0}, .attack = true});
    CHECK(near(world.player().center().x, player.x) && near(world.enemies()[0].center().x, enemy.x));
    CHECK(!world.player().isSwinging());
}

void testRestartResetsEverything() {
    World world(parse(kSlimeNextDoor));
    // Kill the slime, so restart has to bring it back.
    for (int swing = 0; swing < 20 && !world.enemies().empty(); ++swing) {
        world.update(kStep, {.move = {1, 0}, .attack = true});
        waitFor(world, 0.4);
    }
    CHECK(world.enemies().empty());

    world.update(kStep / 4, {.attack = true});  // a press no step has used yet
    world.restart();
    const World fresh(parse(kSlimeNextDoor));
    CHECK(world.player().health() == Player::kMaxHealth && !world.player().isHurt());
    CHECK(near(world.player().center().x, fresh.player().center().x));
    CHECK(near(world.player().facing().y, 1));
    CHECK(world.map().width() == 8 && world.map().at(0, 0) == Tile::Wall);
    CHECK(world.enemies().size() == 1);
    if (world.enemies().empty()) return;
    CHECK(world.enemies()[0].health() == Enemy::kMaxHealth);
    CHECK(near(world.enemies()[0].center().x, fresh.enemies()[0].center().x));

    world.update(kStep, {});
    CHECK(!world.player().isSwinging());  // the old press is gone
}

void testRestartAfterDeath() {
    World world(parse(kSlimeNextDoor));
    for (int i = 0; i < 3600 && !world.player().isDead(); ++i) world.update(kStep, {});
    CHECK(world.player().isDead());
    world.restart();
    CHECK(!world.player().isDead());
    const float before = world.player().center().x;
    for (int i = 0; i < 5; ++i) world.update(kStep, {.move = {1, 0}});
    CHECK(world.player().center().x > before);  // time runs again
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
        CHECK(!slime.swordHitbox() && world.player().health() == Player::kMaxHealth);
        world.update(kStep, {});
    }
    for (; slime.isSwinging() && swing < 100; ++swing) world.update(kStep, {});
    CHECK(near(slime.center().x, stopped.x) && near(slime.center().y, stopped.y));
    CHECK(world.player().health() == Player::kMaxHealth - 1);  // one swing, one heart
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
    CHECK(world.player().health() == Player::kMaxHealth);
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
    CHECK(world.player().health() == Player::kMaxHealth);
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
    CHECK(world.player().health() == Player::kMaxHealth);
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
    testThreeHitsKill();
    testSwordMissesBehind();
    testSwordDoesNotReachThroughWall();
    testKnockbackStopsAtWall();
    testPlayerHitIsBrieflyUnhittable();
    testSlimeTouchHurtsAndPushesAway();
    testStunnedSlimeCannotHurt();
    testDeathFreezesTheWorld();
    testRestartResetsEverything();
    testRestartAfterDeath();
    testSwordSlimeAttackCycle();
    testSteppingBackDodgesSwing();
    testSwordSlimeAimIsFixedDuringAttack();
    testHittingCancelsAttack();
    testPlainSlimeNeverSwings();
    testSwordSlimeDoesNotAttackThroughWall();
    testFixedTimestep();

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
