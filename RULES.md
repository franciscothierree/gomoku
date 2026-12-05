# Gomoku Rules Reference

Concise authoritative rules for this implementation.  
Source of truth: `CLAUDE.md`. This file is a compressed reference for quick lookup.

---

## Board

- 19×19 grid. Stones placed on intersections.
- Black moves first.

---

## Win Condition 1 — Alignment

Five **or more** consecutive stones in a line (horizontal, vertical, diagonal, anti-diagonal).  
Six-in-a-row counts. No overline restriction.

### Endgame Capture Check (runs before declaring an alignment win)

**Check 1 — Can the opponent capture a stone from within the alignment?**

Pattern: `_ C A A A A A _ ` where `C` is the opponent's anchor and `_` is an empty cell
such that placing on `_` captures a pair that includes a stone from the alignment.

If yes → game **continues**. A deferred win is recorded.
- On the opponent's next move: if the alignment still exists → aligner wins (alignment).
- If the opponent successfully captures from the alignment → deferred win clears; play resumes.

**Check 2 — Is the aligning player one capture away from losing?**

If opponent has exactly 4 captured pairs AND can capture any remaining pair on the board → opponent wins (captures).

Both checks run every time an alignment of ≥5 is created. If neither fires, the aligning player wins immediately.

---

## Win Condition 2 — Captures

Capturing **5 or more pairs** (10 stones total) wins the game.  
Checked immediately after each move.

---

## Capture Mechanics

Pattern: `A B B A` — placing the second `A` removes both `B` stones.

Rules:
- Exactly a **pair** (2 consecutive opponent stones) is captured. Not 1, not 3+.
- Multiple pairs in different directions captured in a single move: all captured, count increments per pair.
- Captured intersections become empty immediately and are legal to play on.
- Moving into a capturable position (`A B B ?` where you place in `B`'s slot) is **legal**.  
  Capture only happens when the opponent completes the flank.

---

## Double-Three Rule

A **free-three**: exactly 3 aligned stones that can become an open four in one move.  
Both outer ends of the 4-cell window must be empty (not blocked by opponent stone or board edge).

Shapes:
- Contiguous: `_ X X X _`
- Split: `_ X X _ X _` or `_ X _ X X _`

A **double-three**: placing a stone that simultaneously creates two or more free-threes.  
This is **FORBIDDEN** — `isLegal` returns false.

**Exception**: if the move also **captures** opponent stones, the double-three is **legal** regardless.

**Same-axis double-three**: two distinct free-three groups on the same axis (e.g. `_ B B _ X _ B B _` placing at X) count as two free-threes and are also forbidden. Deduplication uses the (leftmost_stone_offset, rightmost_stone_offset) canonical key: two windows sharing the same 3 stones are one group, two windows with different stone spans are two groups.

---

## Implementation Notes

| Rule | Location |
|------|----------|
| Capture detection & removal | `GameState::applyMove` |
| Double-three check | `GameState::isLegal` → `countFreeThreesDir` |
| Alignment win + endgame checks | `GameState::checkWin` |
| Deferred win state | `GameState::deferredWinMove_` |
| Capture-from-alignment check | `canCaptureFromAlignment` |
| Any-pair capture check | `canCapturePairAnywhere` |

All rules are tested in `src/core/GameState.test.cpp` (223 tests pass).
