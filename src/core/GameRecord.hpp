#pragma once

#include "core/Player.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace gomoku {

struct MoveRecord {
	int moveNumber{0};
	Player player{Player::None};
	int x{0};
	int y{0};
	int thinkMs{0};
};

struct GameRecord {
	int64_t id{-1};
	std::string date{};
	std::string mode{};   // "HvH" | "HvAI" | "AIvAI"
	std::string winner{}; // "Black" | "White" | "None"
	int totalMoves{0};
	int blackCaptures{0};
	int whiteCaptures{0};
	std::string algorithm{};
	double avgThinkMs{0.0};
	std::vector<MoveRecord> moves{};
};

} // namespace gomoku
