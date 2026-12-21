# Quick Jump

A 2D platformer built in **C with raylib**. Collect coins, navigate moving platforms and reach the flag across five levels, with jump boosts and traps along the way.

![Quick Jump main menu](docs/menu.png)

## Play

On macOS, open a terminal in the project folder and run:

```sh
bash play.command
```

Choose a player name and press **Start Game**. The default name is `guest`; no account or password is required.

If dependencies are missing, install them with Homebrew:

```sh
brew install raylib pkg-config
bash play.command
```

Requirements: a C11 compiler, Make, pkg-config and raylib **5.5 or newer**. macOS Command Line Tools provide the compiler and Make (`xcode-select --install` if needed). Homebrew is installed separately.

For a manual build on macOS or a Linux system with raylib installed:

```sh
make
./game3
```

## Controls

| Action | Key |
| --- | --- |
| Move | Left / Right or A / D |
| Jump | Space, W or Up |
| Pause / resume | P or Escape |
| Restart the current level | R |
| Leave a run | Pause, then Main Menu or M |
| Next level after a win | Enter, Space or N |
| Retry from the results screen | R |

Menus support mouse input. Enter opens the player screen and starts a run. On the name screen, typing replaces the selected name; Ctrl+A / Command+A selects it again. Names accept up to ten letters, numbers, underscores or hyphens.

## Features

- Five file-loaded levels with coins, pipes, moving platforms and a visible finish flag.
- Consistent movement with fixed-step physics, interpolated drawing, jump buffering and a short grace period at ledge edges.
- Quick automatic retries, manual restart and a pause menu.
- Animated coin feedback and a pickup chime.
- A calm background tune, separate music/effect toggles, and three saved colour themes.
- Local player names and a persistent top-five display, backed by up to 100 best-score records.

![Quick Jump gameplay](docs/gameplay.png)

## Scores and retries

Each coin is worth **50 points**. After every level win, the total score and active run time so far are saved. Each player name keeps its best score; a faster time breaks a tie. Only one record is kept per name.

Falling restarts the current level after a brief transition. That level's collected coins and earned points reset, while points from earlier completed levels remain. A retry cannot duplicate points. Failed attempts do not overwrite leaderboard records.

Time continues to count across failed attempts and manual restarts. Pause and results screens are excluded. Leaving the run returns to the main menu; starting again begins at level one.

## Local data

| Platform | Save folder |
| --- | --- |
| macOS | `~/Library/Application Support/QuickJumpOriginal/` |
| Linux | `~/.local/share/quick-jump-original/` |

The game stores `profile.txt`, `settings.txt` and `leaderboard.txt` in that folder. Player names are local score labels, not verified identities. The game does not collect, read or store account credentials. Legacy `users.txt` files are ignored and left untouched.

For testing, set `QUICK_JUMP_ORIGINAL_DATA` to a separate writable directory. Keep the executable beside the PNGs and level files when moving the game. The audio is generated in code, so no music or sound download is required.

## Build and test

```sh
make test
```

The tests exercise the actual game source using test-only raylib substitutes; they do not require a display or an audio device. Coverage includes movement, jump timing, frame-rate independence, moving-platform support, pickups, retries, per-level score saving, profile persistence and invalid save data.

The desktop build has also been exercised against real raylib 5.5 using software rendering. Automated checks support, rather than replace, full gameplay and audio playtesting. See [validation notes](docs/VALIDATION.md).

The included GitHub Actions workflow runs the logic checks on Linux and builds the desktop source on macOS. Its first run in a newly created repository is still required.

## Project structure

| Path | Purpose |
| --- | --- |
| `game3.c` | Game loop, movement, collision, screens, persistence and generated audio |
| `level1.txt`–`level5.txt` | Editable tile maps |
| `*.png` | Game artwork |
| `Makefile`, `play.command` | Build and launch commands |
| `tests/` | Headless checks and test-only API substitutes |
| `docs/` | Screenshots, code guide and validation notes |

Keep build output and local saves out of Git; `.gitignore` is included. The source remains in one main C file so the project is straightforward to build and explore. [The code guide](docs/CODE_GUIDE.md) explains the main functions and tuning values.
