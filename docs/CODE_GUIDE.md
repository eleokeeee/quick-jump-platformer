# Code guide

Quick Jump keeps its gameplay in `game3.c`, with external map files and PNG artwork.

| Function | Responsibility |
| --- | --- |
| `main` | Window/audio lifetime and progression through the five levels |
| `runMainMenu` | Home, player name, instructions, leaderboard and settings screens |
| `runGameLevel` | Input sampling, fixed simulation steps, rendering, pause and automatic retries |
| `handleInput` | Movement direction and buffered jump presses |
| `updatePhysics` | Movement, support, collision, pickups and finish/death rules |
| `resetAttempt` | Restart the current level, rolling back its points while preserving elapsed time |
| `runEndScreen` | Save the level result and choose next, retry or menu |
| `loadLevel` | Validate and parse a text map |
| `loadPlayerName`, `savePlayerName` | Remember a local score label |
| `readBoard`, `updateLeaderboard` | Validate, rank and replace score records |
| `createBackgroundMusic`, `createPickupSound` | Generate the calm tune and rising coin chime |

## Movement

The simulation advances by 1/120 second per tick. Render frames add time to an accumulator, which may execute zero or several ticks before drawing. Rendering interpolates between the previous and current positions. A long frame is capped at 0.1 seconds of catch-up work.

The original movement tuning is retained: 300 pixels/second, an initial jump velocity of -720 pixels/second, and gravity of 1,800 pixels/second squared. Negative Y is upward. Jump height is fixed; no dash or tap/hold jump was added.

A 0.12-second jump buffer remembers a slightly early press. A 0.10-second grace period allows a jump just after leaving an edge. A jump clears that grace state, so it does not permit repeated airborne jumps.

Moving-platform support is established before the platform moves. A player standing across adjacent tiles is carried by one supporting tile, rather than receiving displacement twice.

## Map symbols

Each character represents a 50-pixel tile. Rows must have equal width. The original five maps are unchanged.

| Symbol | Tile |
| --- | --- |
| `.` | Empty |
| `G` | Ground |
| `B` | Brick |
| `P` | Pipe |
| `S` | Coin |
| `M` | Moving platform |
| `U` | Jump boost |
| `D` | Slowdown trap |
| `C` | Reversed-controls trap |
| `F` | Finish flag |

The original maps do not contain `F`; loading adds a flag at the original finish position in memory. This makes the goal visible without changing their layouts.

## Persistence

Player names use a restricted character set and a ten-character limit. They label local scores; there is no authentication system.

A score row stores `name score timeInSeconds`. The board compares score descending, then time ascending. It temporarily accepts a 101st candidate before retaining the best 100. Invalid records block rewriting the old file. Writes use a checked temporary file and replace the original only after flush, sync and close succeed.

Files are intended for one running game instance. Concurrent instances sharing the same save directory are not coordinated.

## Tuning and understanding

Change one gameplay value at a time, run `make test`, then play the affected maps. Useful topics to explain in a portfolio discussion are fixed-step timing, AABB collision, buffered input, platform support and score persistence. Tests establish specific behaviours; they do not establish that a level is enjoyable.
