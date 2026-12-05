#include "ai/ZobristTable.hpp"

#include "core/GameState.hpp"

#include <random>

namespace gomoku::ai {

const ZobristTable& ZobristTable::instance() noexcept {
	static ZobristTable t;
	return t;
}

ZobristTable::ZobristTable() noexcept {
	// Fixed seed → same keys every run → TT valid across findBestMove calls.
	std::mt19937_64 rng(0x42c0de1a1337ULL);
	auto rand64 = [&] { return rng(); };

	for (auto& cell : _pieces)
		for (auto& k : cell)
			k = rand64();

	_sideKey = rand64();
	_deferredWinKey = rand64();

	for (auto& player : _captures)
		for (auto& k : player)
			k = rand64();
}

uint64_t ZobristTable::compute(const GameState& state) const noexcept {
	uint64_t h = 0;
	const Board& b = state.board;

	for (int idx = 0; idx < Board::BOARD_CELLS; ++idx) {
		int x = idx % BOARD_SIZE;
		int y = idx / BOARD_SIZE;
		Player p = b(x, y);
		if (p == Player::Black)
			h ^= _pieces[idx][0];
		else if (p == Player::White)
			h ^= _pieces[idx][1];
	}

	if (state.currentPlayer == Player::White)
		h ^= _sideKey;

	if (state.hasDeferredWin())
		h ^= _deferredWinKey;

	h ^= captureKey(0, state.blackCaptures);
	h ^= captureKey(1, state.whiteCaptures);

	return h;
}

uint64_t ZobristTable::update(uint64_t h,
                              Move m,
                              Player player,
                              const std::vector<Move>& captured,
                              int prevBlackCaptures,
                              int newBlackCaptures,
                              int prevWhiteCaptures,
                              int newWhiteCaptures) const noexcept {
	// 1. Place the new stone.
	const int colorIdx = (player == Player::Black) ? 0 : 1;
	const int oppColor = 1 - colorIdx;
	h ^= _pieces[m.y * BOARD_SIZE + m.x][colorIdx];

	// 2. Remove captured opponent stones.
	for (const Move& cap : captured)
		h ^= _pieces[cap.y * BOARD_SIZE + cap.x][oppColor];

	// 3. Update capture-count keys (XOR out old, XOR in new).
	if (player == Player::Black) {
		h ^= captureKey(0, prevBlackCaptures);
		h ^= captureKey(0, newBlackCaptures);
	} else {
		h ^= captureKey(1, prevWhiteCaptures);
		h ^= captureKey(1, newWhiteCaptures);
	}

	// 4. Flip side-to-move key.
	h ^= _sideKey;

	return h;
}

} // namespace gomoku::ai
