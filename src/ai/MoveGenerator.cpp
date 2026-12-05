#include "ai/MoveGenerator.hpp"

#include <bitset>

namespace gomoku::ai {

std::vector<Move> MoveGenerator::generate(const GameState& state, int radius) {
	const Board& board = state.board;

	// Empty board: the centre intersection is the standard opening move.
	if (board.count(Player::Black) + board.count(Player::White) == 0)
		return {{9, 9}};

	// Use a bitset to avoid duplicates without allocating extra containers.
	std::bitset<Board::BOARD_CELLS> seen;
	std::vector<Move> candidates;
	candidates.reserve(64);

	for (int stoneY = 0; stoneY < BOARD_SIZE; ++stoneY) {
		for (int stoneX = 0; stoneX < BOARD_SIZE; ++stoneX) {
			if ((board(stoneX, stoneY)) == Player::None)
				continue; // look at stones

			for (int offsetY = -radius; offsetY <= radius; ++offsetY) {
				for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
					int neighborX = stoneX + offsetX, neighborY = stoneY + offsetY;
					if (!Board::inBounds(neighborX, neighborY))
						continue;
					if (!board.isEmpty(neighborX, neighborY))
						continue;

					int cellIndex = neighborY * BOARD_SIZE + neighborX;
					if (seen[cellIndex])
						continue;
					seen.set(cellIndex);

					// Geometric filtering only — double-three legality is
					// checked at the root move selection in findBestMove.
					candidates.push_back({neighborX, neighborY});
				}
			}
		}
	}

	return candidates;
}

std::vector<Move> MoveGenerator::expand(const std::vector<Move>& parent,
                                        Move lastMove,
                                        const Board& board,
                                        int radius) {
	// Build the new candidate set:
	//   1. Start with a bitset of the parent's candidates.
	//   2. Remove lastMove (now occupied).
	//   3. Add empty cells within `radius` of lastMove that are not already present.

	std::bitset<Board::BOARD_CELLS> seen;
	std::vector<Move> candidates;
	candidates.reserve(parent.size() +
	                   static_cast<std::size_t>((2 * radius + 1) * (2 * radius + 1)));

	for (Move candidate : parent) {
		int cellIndex = candidate.y * BOARD_SIZE + candidate.x;
		if (candidate == lastMove || !board.isEmpty(candidate.x, candidate.y))
			continue; // occupied
		seen.set(cellIndex);
		candidates.push_back(candidate);
	}

	// Expand around the newly placed stone.
	for (int offsetY = -radius; offsetY <= radius; ++offsetY) {
		for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
			int neighborX = lastMove.x + offsetX, neighborY = lastMove.y + offsetY;
			if (!Board::inBounds(neighborX, neighborY))
				continue;
			if (!board.isEmpty(neighborX, neighborY))
				continue;
			int cellIndex = neighborY * BOARD_SIZE + neighborX;
			if (seen[cellIndex])
				continue;
			seen.set(cellIndex);
			candidates.push_back({neighborX, neighborY});
		}
	}

	return candidates;
}

} // namespace gomoku::ai
