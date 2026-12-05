#pragma once

#include "core/GameState.hpp"

#include <array>

namespace gomoku::ai {

// Score constant: returned (or negated) for win/loss terminal states.
inline constexpr int WIN_SCORE = 10'000'000;

// All tunable scoring constants in one place.
// Pass a custom instance to Heuristic::evaluate for A/B testing.
struct HeuristicWeights {
	// Pattern-run scores by (length, open ends).
	int open4 = 1'000'000; // four in a row, both ends free
	int closed4 = 100'000; // four in a row, one end blocked
	int open3 = 40'000;    // three in a row, both ends free
	int closed3 = 4'000;   // three in a row, one end blocked
	int open2 = 2'000;     // two in a row, both ends free
	int closed2 = 200;     // two in a row, one end blocked

	// Capture bonus indexed by pair count (0–4); ≥5 pairs = WIN_SCORE.
	std::array<int, 5> cap = {0, 10'000, 25'000, 60'000, 200'000};

	// Vulnerability penalty indexed by opponent's existing pair count (0–4).
	std::array<int, 5> vuln = {3'000, 8'000, 20'000, 60'000, 200'000};
};

// Default weights (matches the original hardcoded values).
inline constexpr HeuristicWeights kDefaultWeights{};

// Static evaluation of a position.
// Returns a value from the perspective of state.currentPlayer:
//   positive  → current player is winning
//   negative  → current player is losing
//   ±WIN_SCORE → terminal win/loss
namespace Heuristic {

int evaluate(const GameState& state, const HeuristicWeights& w = kDefaultWeights);

} // namespace Heuristic
} // namespace gomoku::ai
