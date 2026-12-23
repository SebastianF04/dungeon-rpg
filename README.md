# Dungeon

A small top-down action RPG in C++20 and [raylib](https://www.raylib.com) 6.2. 

**[Play it in your browser](https://sebastianf04.github.io/dungeon-rpg/)** (it needs a keyboard)

![Dodging a charger, choosing an upgrade and fighting a spitter](docs/gameplay.gif)

There are three levels, each harder than the last. Kill every slime before the time
runs out to clear a level, and clear all three to win. You have 7 hearts at first, and every
level starts at full health. Between levels you choose more health or more damage, but the
slimes get the same kind of upgrade. There are four kinds, and all of them find their way
around walls and pools to get to you:

- **Slime:** hurts you by touch, like all the others.
- **Sword slime:** swings back when you are close.
- **Charger,** from level 2: dashes at you in a straight line.
- **Spitter,** from level 3: keeps its distance and spits slow shots.

## Build and run (macOS)

Needs Apple's command line tools (`xcode-select --install`). The first build
downloads raylib into `third_party/` if it isn't there.

```
make run     # build and play
make test    # logic tests with address and undefined-behaviour sanitizers
make web     # the browser version, into build/web (needs Emscripten 5.0.3)
```

Browsers don't run that page straight from the disk. Serve it with
`python3 -m http.server --directory build/web`, then open `http://localhost:8000`.

| Key | What it does |
|---|---|
| WASD or arrow keys | Move |
| Space | Attack |
| 1 or 2 | Pick more health or more damage between levels |
| R or Enter | Retry the level after dying or running out of time (you keep your upgrades), or start again after winning |
| M | Mute or unmute |
| Tab | Show or hide the debug overlay, with every slime's state and route, and its aim while it warns |
| Esc | Pause, or continue. On the pause screen you can go back to the menu or, outside the browser, quit |
| Up, Down and Enter, or the mouse | Choose in the menu and on the pause screen |


## How it fits together

| File | Job |
|---|---|
| `src/main.cpp` | Opens the window, runs the loop |
| `src/Game` | Keyboard and mouse in, drawing and sound out |
| `src/Campaign` | The playthrough: menu, pause, level order, upgrade picks, death, time up and winning |
| `src/World` | One level: map, player, enemies, shots and clock, the steps and the fight rules |
| `src/Event.h` | What can be heard, like a hit or a cleared level |
| `src/Sounds` | The notes of each sound, and the maths that turns them into samples |
| `src/Stats.h` | Health and damage of both sides, and what each upgrade adds |
| `src/Player` | Acceleration, facing, sword swing, health |
| `src/Enemy` | All four kinds of slime: chase, wind-up, attack, recover, hurt |
| `src/Shot.h` | What a spitter spits: flies straight until it hits something |
| `src/Navigation` | Finds the way: A* search, straight walks and lines of sight |
| `src/Collision` | Moves a box through the map, stops at solid tiles |
| `src/TileMap` | Loads and queries the tile grid |
| `src/FixedTimestep.h` | Converts frame time into fixed 60 Hz steps |
| `web/page.html` | The page around the game in the browser |
| `assets/maps/level1.txt` to `level3.txt` | The levels: `#` wall, `.` floor, `~` water, `@` player, `s` slime, `S` sword slime, `c` charger, `p` spitter. A first line like `time 90` sets the time limit in seconds |

- **Game logic never includes raylib.** Only `main` and `Game` do, so everything
  else is tested without a window.
- **The browser runs the same code.** Emscripten compiles it to WebAssembly. Two things differ:
  the browser calls the game for every frame, because an endless loop would freeze the page, and
  there is no Exit or Quit, because a page can't close itself.
- **Fixed 60 Hz simulation.** Movement is the same at any frame rate. Drawing
  blends between the last two steps to stay smooth.
- **Collision resolves X, then Y.** That gives wall sliding, and checking each
  tile crossed stops fast objects passing through walls.
- **One swing, one hit.** The sword is a box that exists for 0.15 s. A slime that is hit
  can't be hit again for 0.2 s, and the next swing comes 0.35 s after the last.
- **Getting hurt.** A slime's touch, sword or shot costs one heart, or more after damage
  upgrades, and pushes you away. Then you can't be hurt for a second. A slime that is still
  stunned from your sword can't hurt you.
- **Every attack warns you.** Sword slimes, chargers and spitters share one state machine,
  with a row of numbers each: how close, and how long the warning, the attack and the rest.
  What each adds is small: when it may attack, and what it does during the attack and the
  rest. The aim is fixed when the warning starts. Get out of the way, or hit first to cancel
  it. The rest is your opening.
- **Chargers** need a straight run that their whole body fits through. They show the lane for
  0.7 s, then dash twice as fast as you can run, about five tiles or until a wall or water
  stops them. Your sword does nothing during the dash, or you could stand in a corridor and
  stop every one. Only the middle of a dashing charger hurts, so there is always room to step
  aside, even in a corridor.
- **Spitters** warn for 0.6 s and shoot only if they still see you. Walls stop a shot and
  water doesn't. They back away while they rest, but more slowly than you run.
- **The clock counts steps, not seconds.** Taking 1/60 s off a number 60 times a second adds
  up rounding errors. Killing the last slime on the very last step still clears the level.
- **The screen follows from the world.** `Campaign::phase` works out playing, dead, time up,
  choosing or won from the level's state instead of storing it, so the two can't disagree.
  Starting or retrying a level builds a new `World`, so nothing carries over by accident.
- **The menu and the pause are phases too.** They lie in front of the level, and a level runs
  only in the phase playing. So a pause stops everything at once, clock included, and
  afterwards the fight goes on exactly as if there had been no pause. A test compares the two.
- **The rules report, `Game` plays.** Each update of a level returns what happened in it, like a
  hit or a warning, and `Game` plays one sound for each. So the rules know nothing about sound,
  and tests can compare the list with the fight.
- **No sound files.** Each sound is one or more notes, calculated when the game starts, so there
  is nothing to load or credit. A note holds its pitch or slides to another, and fades out.
  Noise, like the sword's whoosh, is a tone whose every wave has a random height.
- **Upgrades cut both ways.** Health and damage are in half hearts. More health gives you
  three hearts, but slimes take at least one more hit. More damage kills them faster, but
  each of their hits costs half a heart more. A test checks that no pick is free.
- **Slimes find you.** A slime that is hunting you walks straight at you if its body fits
  through. If something is in the way, it runs an A* search over the tiles, in eight
  directions and never across a wall's corner. It searches again only when you or it have
  moved to another tile, and it walks straight to the furthest point of the route that its
  body can reach, so it doesn't zigzag from tile to tile.
- **Slimes can lose you.** They notice you within 180 pixels, or when you hit them. Walls
  block their view and water doesn't. Out of sight, they keep hunting you for 5 seconds,
  or for as long as you stay close enough to hear.
- **Slimes don't stack.** When two overlap, everyone makes room for a dash, a waiting slime
  makes room for a hunting one, and otherwise the one farther from you moves aside. Pushing
  both by half made them block each other forever at a narrow gap.
- **Key presses are queued.** A fast frame may run no simulation step, so `World` keeps
  an attack press until exactly one step has used it.

## AI assistance

This game was made with AI assistance. I chose the features and rules, playtested each
version, checked every line of code and decided what went in. Claude Code wrote code and
tests to my direction.
