# Schedule: December 21 to January 28

Goal: a finished 10-minute dungeon with a video and a download link.
Each week ends with a game you can play from start to finish of what exists.

| Dates | Build | Done when |
|---|---|---|
| Dec 21-27 | ~~Sword swing, one enemy that walks at you, health, death and restart~~ (done) | You can win or lose a fight |
| Dec 28 - Jan 3 | Enemy state machine (patrol, chase, attack, flee) and your own A* | An enemy finds you around the pool, and the overlay shows its path and state |
| Jan 4-10 | Enemy stats in JSON, two more enemy types, enemies placed in all rooms | You can add an enemy type without recompiling |
| Jan 11-17 | Boss, equipment that changes stats, save/load | The game can be finished. **No new features after January 17** |
| Jan 18-24 | Menus, sound, hit flash, screen shake, 3 or more playtesters | A stranger finishes it without your help |
| Jan 25-28 | 60-90 second video, itch.io page, final README | The links are ready to send |

**Your deep feature is the enemy AI.** Pathfinding plus a live debug view is easy to
show in a video and gives you plenty to explain in an interview.

**If you fall behind, cut in this order:** save/load, the third enemy type, equipment.
Never cut the boss, the polish week, or the video. The town and the NPC quest from
the first idea are already cut to fit the time.

## Where the next pieces go

1. **State machine.** `Enemy` already has one: chase, wind-up, swing, recover and hurt.
   Add patrol (when the player is out of sight) and flee (at one health), and write the
   state's name above each slime in the debug overlay.
2. **A\*.** Slimes walk straight at you, so the pool and walls stop them, and they see
   through walls. Write the search against `TileMap::isSolid` and test it on tiny maps.
   Enemies are wider than a point, so watch diagonal corners.
3. **More than one slime.** Slimes chasing together overlap. Push them apart in `World`.
4. **Winning.** Killing every slime does nothing yet. The boss room is the natural goal,
   and the win screen can copy `Game::drawDeathScreen`.
5. **JSON in January.** The map letters `s` and `S` are fixed in `TileMap.cpp`. Let the
   JSON say which letter means which enemy.

Run `git init` and commit the starter first, then commit after every working piece.
The history shows how you work.

## Sending the game to people

- **Mac:** zip `build/dungeon` together with the `assets/` folder. The build only runs
  on Apple silicon, and macOS will warn that the app is unsigned.
- **Everyone else:** many recruiters use Windows, so also make a Windows or browser build.
  raylib supports both. Try it by January 18, not on the last day.
