# Gomoku

A C++23 Gomoku implementation built as part of the École 42 curriculum: an SFML 3 client and a separate AI process speaking the Gomocup protocol.

## Overview

19×19 Gomoku with the 42 variant's capture and double-three rules. The client never searches: `Gomoku` forks `GomokuEngine`, wires two pipes, and speaks a Gomocup-style protocol (`START`, `TURN`, `BOARD`, `INFO`, `CAPTURES`, `REMOVED`, `END`) for a move plus `MESSAGE` lines with depth and timing. The engine owns its clock and address space, so search faults cannot reach the UI.

## Architecture

```
core/      Board, GameState, IStorage, GameRecord
ai/        MinimaxEngine, Heuristic, MoveGenerator, Zobrist, TT
protocol/  Commands, Parser, Serializer
storage/   SQLiteStorage
app/       App, ScreenManager, EngineProcess, IScreen
screens/   Menu, Play, Analysis, History, Theme
engine/    GomokuEngine, GomokuBench
```

`core` depends on nothing; `ai` and `storage` build on it; `protocol` stands alone; `screens` depend on `app`. Two placements keep it acyclic: `IStorage` and `GameRecord` live in `core/`, so the app saves games without depending on `storage/`; `IScreen` lives in `app/`, because `ScreenManager` owns screens and they call back into it. `GomokuShared` links neither SFML nor SQLite; only the GUI and tests do.

## AI engine

Negamax with alpha-beta and iterative deepening. Zobrist hashes update incrementally and feed a 1M-entry, 16 MB table with bound, depth and best move, replaced depth-preferred. Ordering: TT move, wins and blocks, fours, forks, captures, killers. LMR searches a reduced null window, re-searching at full depth; aspiration windows (±40,000, two retries) start at depth 2.

Release builds set `MIN_GUARANTEED_DEPTH` to 10 and ignore the clock until that depth completes, so depth 10 is reached regardless of speed; deeper iterations spend what remains. It asks 420 ms per move against the 500 ms requirement, and a tight candidate cap keeps depth 10 cheap. It stops early only on a proven win; debug builds guarantee 3.

## Rules

19×19, Black first. Win by five or more aligned stones (no overline rule) or five captured pairs. Flanking exactly two enemy stones, `A B B A`, removes both and frees their points. Double-three — two free-threes from one move — is illegal unless the move also captures. The endgame capture check runs first: a capture from inside an alignment defers that win; an opponent one pair from the capture win takes it instead.

## Game modes and UI

Human vs human (hotseat, engine suggestions), human vs AI, AI vs AI with two engines. Screens are authored at 1280×720, letterboxed by `App`. Play shows hover preview, capture counters, history, an always-visible AI timer with depth and nodes; analysis overlays candidates; history replays saved games.

## Build & Run

Builds on Linux and macOS. Linux needs GCC 13+ (C++23), CMake 3.22+, SQLite3 and X11 development headers (`libx11`, `libxrandr`, `libxcursor`, `libxi`). macOS needs CMake and a C++23-capable clang: the Makefile prefers Homebrew's LLVM (`/opt/homebrew/opt/llvm`) because Apple clang's C++23 support is incomplete. SFML 3.0.2, GoogleTest 1.14 and Freetype come via FetchContent on first configure; the build is slow and needs network.

```bash
make                   # Debug, all targets
make MODE=build        # Release (-O2 -Werror -DNDEBUG), needed for depth 10
make MODE=sanitize     # AddressSanitizer
make tests             # build GomokuTests, run ctest
make MODE=build tests  # includes timing tests
```

Run `./build/Gomoku`. `GomokuBench` takes `--seed` and `--wa`/`--wb` weight overrides.

## Testing

233 GoogleTest cases in ten files cover legality, captures, deferred wins, double-three, protocol round trips, table bounds, incremental Zobrist, SQLite, screens and self-play. `make tests` runs them; two timing tests skip in debug.

## Notes

- Single-threaded, no opening book or endgame solver; `GomokuBench` exposes evaluation weights for A/B runs.
- Evaluation is a weighted pattern sum, one-gap runs included; scores are optimistic.
- Completed games go to `~/.gomoku/history.db`; otherwise history is disabled.
- The engine path is compiled in; the window needs a display (X11 on Linux, a native window on macOS) and there is no headless mode.
- Fonts: `assets/fonts/DejaVuSans.ttf` is preferred and CMake copies it there on Linux when present; otherwise the first available system font is used, which on macOS is Arial.
