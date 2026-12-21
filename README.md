# Dungeon

A small top-down action RPG in C++20 and [raylib](https://www.raylib.com) 6.2. In progress.

**Working now:** a five-room dungeon loaded from a text file, player movement, tile
collision with wall sliding, a sword swing, slimes that chase and hurt you, sword slimes that
swing back, five hearts, a death screen with restart, a follow camera, and a debug overlay.

## Build and run (macOS)

Needs Apple's command line tools (`xcode-select --install`). The first build
downloads raylib into `third_party/` if it isn't there.

```
make run     # build and play
make test    # logic tests with address and undefined-behaviour sanitizers
```

Move with WASD or the arrow keys and attack with Space. After dying, R or Enter
starts again. Tab toggles the debug overlay, Esc quits.

## How it fits together

| File | Job |
|---|---|
| `src/main.cpp` | Opens the window, runs the loop |
| `src/Game` | Keyboard in, drawing out |
| `src/World` | Owns the map, player and enemies; runs the steps and the fight rules |
| `src/Player` | Acceleration, facing, sword swing, health |
| `src/Enemy` | Slime states: chase, wind-up, swing, recover, hurt |
| `src/Collision` | Moves a box through the map, stops at solid tiles |
| `src/TileMap` | Loads and queries the tile grid |
| `src/FixedTimestep.h` | Converts frame time into fixed 60 Hz steps |
| `assets/maps/dungeon.txt` | The dungeon: `#` wall, `.` floor, `~` water, `@` player, `s` slime, `S` sword slime |

- **Game logic never includes raylib.** Only `main` and `Game` do, so everything
  else is tested without a window.
- **Fixed 60 Hz simulation.** Movement is the same at any frame rate. Drawing
  blends between the last two steps to stay smooth.
- **Collision resolves X, then Y.** That gives wall sliding, and checking each
  tile crossed stops fast objects passing through walls.
- **One swing, one hit.** The sword is a box that exists for 0.15 s. A slime that is hit
  can't be hit again for 0.2 s, and the next swing comes 0.35 s after the last.
- **Getting hurt.** A slime's touch costs one heart and pushes you away, then you can't
  be hurt for a second. A slime that is still stunned from your sword can't hurt you.
- **Sword slimes warn you.** They stop, raise the sword for 0.45 s with their aim fixed,
  swing, then rest for 0.6 s. Step back during the warning, or hit first to cancel it.
- **Death freezes the world.** `World::update` does nothing once the player is dead, and
  `World::restart` rebuilds everything from the map, so nothing carries over.
- **Key presses are queued.** A fast frame may run no simulation step, so `World` keeps
  an attack press until exactly one step has used it.
