#pragma once

#include "core/Player.hpp"

#include <bitset>

namespace gomoku {

inline constexpr int BOARD_SIZE = 19;

class Board {
  public:
	static constexpr int BOARD_CELLS = BOARD_SIZE * BOARD_SIZE; // 361

	Board() = default;

	Player operator()(int x, int y) const noexcept {
		const int idx = y * BOARD_SIZE + x;
		if (_black[idx])
			return Player::Black;
		if (_white[idx])
			return Player::White;
		return Player::None;
	}

	static bool inBounds(int x, int y) noexcept {
		return x >= 0 && x < BOARD_SIZE && y >= 0 && y < BOARD_SIZE;
	}

	bool isEmpty(int x, int y) const noexcept {
		if (!inBounds(x, y))
			return false;
		const int idx = y * BOARD_SIZE + x;
		return !_black[idx] && !_white[idx];
	}

	void place(int x, int y, Player p) noexcept {
		const int idx = y * BOARD_SIZE + x;
		if (p == Player::Black) {
			_black.set(idx);
			_white.reset(idx);
		} else if (p == Player::White) {
			_white.set(idx);
			_black.reset(idx);
		} else {
			_black.reset(idx);
			_white.reset(idx);
		}
	}

	void remove(int x, int y) noexcept {
		const int idx = y * BOARD_SIZE + x;
		_black.reset(idx);
		_white.reset(idx);
	}

	int count(Player p) const noexcept {
		if (p == Player::Black)
			return static_cast<int>(_black.count());
		if (p == Player::White)
			return static_cast<int>(_white.count());

		// Player::None, should not happen outside of tests
		return BOARD_CELLS - static_cast<int>(_black.count()) - static_cast<int>(_white.count());
	}

	// Getters
	const std::bitset<BOARD_CELLS>& black() const noexcept { return _black; }
	const std::bitset<BOARD_CELLS>& white() const noexcept { return _white; }

	bool operator==(const Board&) const noexcept = default;

  private:
	std::bitset<BOARD_CELLS> _black{};
	std::bitset<BOARD_CELLS> _white{};
};

} // namespace gomoku
