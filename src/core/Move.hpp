#pragma once

namespace gomoku {

struct Move {
	int x{-1};
	int y{-1};

	constexpr bool isValid() const noexcept { return x >= 0 && y >= 0; }
	constexpr bool operator==(const Move&) const noexcept = default;
};

} // namespace gomoku
