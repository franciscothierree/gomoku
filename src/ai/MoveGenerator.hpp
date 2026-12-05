#pragma once

#include "core/Board.hpp"
#include "core/GameState.hpp"
#include "core/Move.hpp"

#include <bitset>
#include <vector>

namespace gomoku::ai {

// Generates candidate moves for AI search.
//
// generate() — full scan, O(board): use for the root call.
// expand()   — incremental, O(radius²): use inside negamax when the last
//              played move is known; updates a copy of the parent's candidate
//              list by removing the occupied cell and adding new neighbours.
namespace MoveGenerator {

std::vector<Move> generate(const GameState& state, int radius = 2);

// Returns updated candidates after `lastMove` was played on `board`:
//   • removes `lastMove` (now occupied)
//   • adds empty cells within `radius` of `lastMove` not already present
std::vector<Move> expand(const std::vector<Move>& parent,
                         Move lastMove,
                         const Board& board,
                         int radius = 2);

} // namespace MoveGenerator
} // namespace gomoku::ai
