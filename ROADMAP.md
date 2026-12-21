# Schedule: December 21 to January 28

Goal: a finished 10-minute dungeon with a video and a download link.
Each week ends with a game you can play from start to finish of what exists.

| Dates | Build | Done when |
|---|---|---|
| Dec 21-27 | ~~Sword swing, one enemy that walks at you, health, death and restart~~ (done) | You can win or lose a fight |
| Dec 28 - Jan 3 | Enemy state machine (patrol, chase, attack, flee) and your own A* | An enemy finds you around the pool, and the overlay shows its path and state |
| Jan 4-10 | Enemy stats in JSON, one or two more enemy types | You can add an enemy type without recompiling |
| Jan 11-17 | ~~Three levels, upgrades, win screen~~ (done early), a boss for level 3, save/load | The boss is the ending. **No new features after January 17** |
| Jan 18-24 | Menus, sound, hit flash, screen shake, 3 or more playtesters | A stranger finishes it without your help |
| Jan 25-28 | 60-90 second video, itch.io page, final README | The links are ready to send |

**Your deep feature is the enemy AI.** Pathfinding plus a live debug view is easy to
show in a video and gives you plenty to explain in an interview.

**If you fall behind, cut in this order:** save/load, the extra enemy types.
Never cut the boss, the polish week, or the video. The town and the NPC quest from
the first idea are already cut to fit the time.

## Where the next pieces go

1. **State machine.** `Enemy` already has one: chase, wind-up, swing, recover and hurt.
   Add patrol (when the player is out of sight) and flee (when one more hit would kill
   it), and write the state's name above each slime in the debug overlay.
2. **A\*.** Slimes walk straight at you, so the pool and walls stop them, and they see
   through walls. Write the search against `TileMap::isSolid` and test it on tiny maps.
   Enemies are wider than a point, so watch diagonal corners.
3. **Boss.** Level 3 ends when the last slime dies. Put a boss in the big room: a new
   `EnemyKind` with its own size, health and a second attack.
4. **Tuning.** Health, damage and upgrades are in `Stats.h`; read the note there first. Speeds,
   ranges and timings are at the top of `Enemy.h` and `Player.h`, and the slimes are placed
   in the map files. Play every combination of picks after a change.
5. **JSON in January.** The map letters `s` and `S` are fixed in `TileMap.cpp`. Let the
   JSON say which letter means which enemy.

Commit after every working piece.
The history shows how you work.

## Sending the game to people

- **Mac:** zip `build/dungeon` together with the `assets/` folder. The build only runs
  on Apple silicon, and macOS will warn that the app is unsigned.
- **Everyone else:** many recruiters use Windows, so also make a Windows or browser build.
  raylib supports both. Try it by January 18, not on the last day.
