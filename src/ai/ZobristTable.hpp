#pragma once

#include "core/Board.hpp"
#include "core/Move.hpp"
#include "core/Player.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace gomoku {
struct GameState;
} // namespace gomoku

namespace gomoku::ai {

// Precomputed Zobrist keys — deterministic (fixed RNG seed).
// Initialised once at first access (Meyer's singleton); read-only thereafter.
class ZobristTable {
  public:
	static const ZobristTable& instance() noexcept;

	// Key for a stone of `player` (0 = Black, 1 = White) at board index `idx`.
	uint64_t pieceKey(int idx, int player) const noexcept { return _pieces[idx][player]; }

	// XOR this in when it is White's turn to move.
	uint64_t sideKey() const noexcept { return _sideKey; }

	// XOR this in when the position has a pending deferred alignment win.
	uint64_t deferredWinKey() const noexcept { return _deferredWinKey; }

	// Key for a capture count; `pairs` is clamped to [0, MAX_CAPS].
	// player: 0 = Black captures, 1 = White captures
	uint64_t captureKey(int player, int pairs) const noexcept {
		return _captures[player][std::min(pairs, MAX_CAPS)];
	}

	// Compute the Zobrist hash for a full GameState from scratch.
	uint64_t compute(const GameState& state) const noexcept;

	// Incrementally update `prevHash` after placing `player`'s stone at `m`,
	// removing `captured` opponent stones, and flipping the side-to-move.
	// prevBlack/WhiteCaptures are the pair counts BEFORE the move.
	uint64_t update(uint64_t prevHash,
	                Move m,
	                 Player player,
	                const std::vector<Move>& captured,
	                int prevBlackCaptures,
	                int newBlackCaptures,
	                int prevWhiteCaptures,
	                int newWhiteCaptures) const noexcept;

  private:
	ZobristTable() noexcept;

	static constexpr int MAX_CAPS = 5; // capture counts tracked: 0 … 5 pairs

	std::array<std::array<uint64_t, 2>, Board::BOARD_CELLS> _pieces{};
	uint64_t _sideKey{};
	uint64_t _deferredWinKey{};
	std::array<std::array<uint64_t, MAX_CAPS + 1>, 2> _captures{};
};

} // namespace gomoku::ai
