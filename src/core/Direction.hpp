#pragma once

namespace gomoku {

struct Direction {
	int x, y;
};

inline constexpr Direction DIRECTIONS[] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};

} // namespace gomoku
