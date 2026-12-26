# MazeRunner

MazeRunner is a modern terminal-based 2D retro-style arcade macro game written in standard C++23. You play as `@`, a runner trapped in an endless, shifting dark. Collect every light shard, outwit the hunters, grab the right moment to strike back, then descend into a harder maze. There is no final level: the run ends only when your lives run out.


## Screenshot

<img  alt="preview image" src="https://github.com/user-attachments/assets/9a7926dc-8d51-402e-b20e-0b6699cb7ce4" />



## Features

- Endless procedural runs: a new braided maze every level, with scaling size and difficulty caps.
- Smooth grid movement with buffered turns, fixed-timestep simulation, and non-blocking input.
- Thriller pacing: limited light during blackouts, a heartbeat meter that rises as hunters close in, danger flashes (optional), terminal bell (optional), and collectible story notes.
- Hunters with distinct behaviour, glyphs, and warnings:
  - `H` Hunter: relentless shortest-path chase.
  - `A` Ambusher: predicts where you are heading and cuts you off.
  - `S` Stalker: lurks beyond your light and is only seen up close.
  - `W` Warden: guards the densest shard cluster.
  - `P` Phantom: flashes a warning, then slips through a wall.
  - `M` Mimic: disguises itself as bonus treasure.
  - `C` Crawler: leaves slowing slime trails.
  - `T` Twins: coordinate to trap you.
  - `B` Boss: appears every 5th level with charge patterns and a weak point.
- Items and abilities: flares, shields, speed, freeze, magnet, map reveal, extra life, timed bonus treasure, dash, decoy, and temporary walls (all with cooldowns).
- Level events: blackout, lockdown, shifting walls, and gold rush.
- Responsive terminal UI: compact/normal/wide layouts, camera scrolling, minimap when space allows, resize pause under 60x20.
- Double-buffered diff rendering for flicker-free frames (target 30 FPS).
- Modern terminal colour themes (256-colour ANSI/VT), no-colour mode, ASCII fallback for Unicode, and full terminal restore on exit/errors/Ctrl+C.
- Local save data: autosave between levels, high scores, settings, achievements, bestiary progress, and daily seeded runs.

## Requirements

- A C++23 compiler (GCC 13+, Clang 19+, MSVC Visual Studio 2022 17.6+, or recent Apple Clang)
- CMake 3.25+
- A terminal that supports standard console input/output (VT sequences are used where available)

No third-party libraries are required at build time or runtime.

## Install from GitHub

Clone the repository:

```sh
git clone https://github.com/muhammad-fiaz/MazeRunner.git
cd MazeRunner
```

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

The built executable is placed in `build/` on single-config generators, or in `build/Release/` on multi-config generators (such as Visual Studio).

## Run

```sh
# Linux / macOS
./build/MazeRunner

# Windows (PowerShell / cmd)
.\build\Release\MazeRunner.exe
```

## Usage

```sh
MazeRunner --help
MazeRunner --version
MazeRunner --seed 20261227
MazeRunner --no-color
```

- `--help` shows available options.
- `--version` prints the game version.
- `--seed N` starts a run with a specific seed (the same seed reproduces the same mazes).
- `--no-color` disables colour output.

## Controls

| Key | Action |
| --- | --- |
| `WASD` / Arrow keys | Move (turns are buffered) |
| `Space` | Dash (cooldown) |
| `E` | Drop decoy (cooldown) |
| `F` | Place temporary wall behind you (cooldown) |
| `P` / `Esc` | Pause |
| `Q` | Quit to menu (run is autosaved between levels) |
| `Enter` | Confirm / select menu option |

## Gameplay

- `@` is you. `.` are light shards. Collect every shard to clear the level.
- `*` flares frighten hunters; touch a frightened hunter to banish it for combo points (200, 400, 800, 1600).
- Pickups: `D` shield, `>` speed, `I` freeze, `G` magnet, `R` map reveal, `L` extra life, `?` story note. `$` is timed bonus treasure.
- Hazards: `^` traps and `~` slime slow you. `O` portals and wrap tunnels connect distant parts of the maze.
- After each level you see a summary and pick 1 of 3 upgrades, then the next harder maze loads.
- Every 5th level brings the Boss. Lure its charge into a wall to stun it, or use a flare, then banish it three times.
- When lives run out, the run summary is shown, the score is saved to the local top 10, and you can replay the same seed instantly.

## Difficulty and saves

- Difficulties: Relaxed, Normal, Hardcore.
- Settings, high scores, achievements, and autosaves are stored in a local data directory (for example `%LOCALAPPDATA%\MazeRunner` on Windows, or the platform's standard user data location on Linux/macOS).
- Save files are versioned and written atomically; corrupted files are backed up as `.bak` and the game recovers with safe defaults.

## License

Copyright (C) 2023 Muhammad Fiaz

MazeRunner is licensed under the GNU General Public License v3.0 only. See [LICENSE](LICENSE).

Author: Muhammad Fiaz  
Version: 1.0.0
