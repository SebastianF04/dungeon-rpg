# Dungeon

A small top-down action RPG in C++20 and [raylib](https://www.raylib.com) 6.2. In progress.

**Working now:** three levels, each with more slimes than the last. Kill every slime to
clear a level, and clear all three to win. Between levels you choose more health or more
damage, but the slimes get the same kind of upgrade. Plain slimes hurt you by touch, and
sword slimes swing back too.

## Build and run (macOS)

Needs Apple's command line tools (`xcode-select --install`). The first build
downloads raylib into `third_party/` if it isn't there.

```
make run     # build and play
make test    # logic tests with address and undefined-behaviour sanitizers
```

| Key | What it does |
|---|---|
| WASD or arrow keys | Move |
| Space | Attack |
| 1 or 2 | Pick more health or more damage between levels |
| R or Enter | Retry the level after dying (you keep your upgrades), or start again after winning |
| Tab | Show or hide the debug overlay |
| Esc | Quit |

You have 7 hearts at first, and every level starts at full health.

## How it fits together

| File | Job |
|---|---|
| `src/main.cpp` | Opens the window, runs the loop |
| `src/Game` | Keyboard in, drawing out |
| `src/Campaign` | The playthrough: level order, upgrade picks, death and winning |
| `src/World` | One level: map, player and enemies, the steps and the fight rules |
| `src/Stats.h` | Health and damage of both sides, and what each upgrade adds |
| `src/Player` | Acceleration, facing, sword swing, health |
| `src/Enemy` | Slime states: chase, wind-up, swing, recover, hurt |
| `src/Collision` | Moves a box through the map, stops at solid tiles |
| `src/TileMap` | Loads and queries the tile grid |
| `src/FixedTimestep.h` | Converts frame time into fixed 60 Hz steps |
| `assets/maps/level1.txt` to `level3.txt` | The levels: `#` wall, `.` floor, `~` water, `@` player, `s` slime, `S` sword slime |

- **Game logic never includes raylib.** Only `main` and `Game` do, so everything
  else is tested without a window.
- **Fixed 60 Hz simulation.** Movement is the same at any frame rate. Drawing
  blends between the last two steps to stay smooth.
- **Collision resolves X, then Y.** That gives wall sliding, and checking each
  tile crossed stops fast objects passing through walls.
- **One swing, one hit.** The sword is a box that exists for 0.15 s. A slime that is hit
  can't be hit again for 0.2 s, and the next swing comes 0.35 s after the last.
- **Getting hurt.** A slime's touch or sword costs one heart, or more after damage upgrades,
  and pushes you away. Then you can't be hurt for a second. A slime that is still stunned
  from your sword can't hurt you.
- **Sword slimes warn you.** They stop, raise the sword for 0.45 s with their aim fixed,
  swing, then rest for 0.6 s. Step back during the warning, or hit first to cancel it.
- **The screen follows from the world.** `Campaign::phase` works out playing, dead, choosing
  or won from the level's state instead of storing it, so the two can't disagree. Starting
  or retrying a level builds a new `World`, so nothing carries over by accident.
- **Upgrades cut both ways.** Health and damage are in half hearts. More health gives you
  three hearts, but slimes take at least one more hit. More damage kills them faster, but
  each of their hits costs half a heart more. A test checks that no pick is free.
- **Slimes don't stack.** Overlapping slimes are pushed apart, half the distance each.
- **Key presses are queued.** A fast frame may run no simulation step, so `World` keeps
  an attack press until exactly one step has used it.

## AI assistance

This game was made with AI assistance. I chose the features and rules, playtested each
version, checked every line of code and decided what went in. Claude Code wrote code and
tests to my direction, and is credited as co-author in the commits.
