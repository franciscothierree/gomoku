#pragma once

#include "core/Board.hpp"
#include "core/Move.hpp"
#include "core/Player.hpp"

#include <string_view>
#include <vector>

namespace gomoku {

enum class EndReason { None, Alignment, Captures };

inline std::string_view toString(EndReason reason) {
	if (reason == EndReason::Alignment)
		return "alignment";
	if (reason == EndReason::Captures)
		return "captures";
	return "";
}

struct GameState {
	Board board{};
	Player currentPlayer{Player::Black};
	int blackCaptures{0}; // pairs captured BY Black
	int whiteCaptures{0}; // pairs captured BY White
	std::vector<Move> moveHistory{};
	bool gameOver{false};
	Player winner{Player::None};
	EndReason endReason{EndReason::None};
	Move lastMove{}; // most recent move for cache optimization

	// Apply move for currentPlayer. Returns positions of any captured stones.
	// Advances currentPlayer on success. Sets gameOver/winner if applicable.
	// NOTE: double-three and endgame-capture-rule validation are deferred
	//       to the full core/ implementation; this handles the basic flow.
	std::vector<Move> applyMove(const Move& move);

	// True if the intersection is a legal placement for currentPlayer
	// empty, in bounds, game not over, Double-three check
	bool isLegal(const Move& move) const;

	// True when a 5-in-a-row win was deferred (check 1 of the endgame capture rule)
	// and the opponent has one more turn to attempt a capture from the alignment.
	bool hasDeferredWin() const noexcept { return deferredWinMove_.isValid(); }

  private:
	// Position of the move that created a deferred alignment win (check 1 applied).
	// Re-checked on the opponent's next turn: if the alignment still exists, that
	// player wins. Invalid (isValid() == false) when no deferred win is pending.
	Move deferredWinMove_{};

	void checkWin(const Move& lastMove);
};

} // namespace gomoku
