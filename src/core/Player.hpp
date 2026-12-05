#pragma once

namespace gomoku {

enum class Player { None, Black, White };

constexpr Player opponent(Player p) {
	if (p == Player::Black)
		return Player::White;
	if (p == Player::White)
		return Player::Black;
	return Player::None;
}

constexpr const char* playerName(Player p) {
	if (p == Player::Black)
		return "Black";
	if (p == Player::White)
		return "White";
	return "None";
}

} // namespace gomoku
