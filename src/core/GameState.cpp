#include "core/Direction.hpp"
#include "core/GameState.hpp"

namespace gomoku {

namespace {

// Count consecutive stones of `player` through (x, y) in every direction.
int runLength(const Board& board, int x, int y, Direction direction, Player player) {
	int length = 1;
	for (int step = 1; step < BOARD_SIZE; ++step) {
		int next_x = x + step * direction.x, next_y = y + step * direction.y;
		if (!Board::inBounds(next_x, next_y) || board(next_x, next_y) != player)
			break;
		++length;
	}
	for (int step = 1; step < BOARD_SIZE; ++step) {
		int next_x = x - step * direction.x, next_y = y - step * direction.y;
		if (!Board::inBounds(next_x, next_y) || board(next_x, next_y) != player)
			break;
		++length;
	}
	return length;
}

// Return the start position of the run through (x, y) in direction direction.
std::pair<int, int> runStart(const Board& board, int x, int y, Direction direction, Player player) {
	while (Board::inBounds(x - direction.x, y - direction.y) &&
	       board(x - direction.x, y - direction.y) == player) {
		x -= direction.x;
		y -= direction.y;
	}
	return {x, y};
}

// Free-three detection (double-three rule)

// Encode a board cell: 0=empty, 1=player, 2=opponent or OOB (blocked).
int cellVal(const Board& board, int x, int y, Player player) {
	if (!Board::inBounds(x, y))
		return 2;
	Player cell = board(x, y);
	if (cell == player)
		return 1;
	if (cell == Player::None)
		return 0;
	return 2;
}

// Returns the number of distinct free-three groups in direction through (x, y).
// A free-three: exactly 3 stones in a 4-cell inner window with both outer cells open,
// such that filling the one empty inner cell yields an open four.
//
// A contiguous run of 3 stones (e.g. _ B B B _) is detected by two adjacent windows
// but represents only ONE free-three group.  We deduplicate by the canonical key
// (leftmost_stone_offset, rightmost_stone_offset): two windows that see the same 3
// stones produce the same key and are counted once.  Two DISTINCT groups (e.g.
// _ A A _ X _ B B _ where A A and B B share only the placed stone) have different
// keys and are each counted, correctly identifying a same-direction double-three.
int countFreeThreesDir(const Board& board, int x, int y, Direction direction, Player player) {
	// 9-cell sample centred on placed stone: offsets -4 … +4.
	int cells[9];
	for (int i = 0; i < 9; ++i)
		cells[i] = cellVal(board, x + (i - 4) * direction.x, y + (i - 4) * direction.y, player);

	// Up to 4 windows → at most 4 unique groups.
	int seen_lo[4], seen_hi[4];
	int unique = 0;

	for (int start = 0; start <= 3; ++start) {
		const int placed_in_window = 4 - start; // always in [1,4]
		const int* window = cells + start;
		if (window[0] != 0 || window[5] != 0)
			continue;

		int stone_count = 0;
		bool placed_found = false;
		bool blocked = false;
		int lo = 9, hi = -9; // offset bounds of the 3 stones in this window
		for (int i = 1; i <= 4; ++i) {
			if (window[i] == 2) {
				blocked = true;
				break;
			}
			if (window[i] == 1) {
				++stone_count;
				int off = (start + i) - 4; // offset relative to placed stone
				if (off < lo) lo = off;
				if (off > hi) hi = off;
				if (i == placed_in_window)
					placed_found = true;
			}
		}
		if (!blocked && stone_count == 3 && placed_found) {
			// Deduplicate: skip if we already recorded a group with the same extent.
			bool dup = false;
			for (int j = 0; j < unique; ++j)
				if (seen_lo[j] == lo && seen_hi[j] == hi) { dup = true; break; }
			if (!dup) {
				seen_lo[unique] = lo;
				seen_hi[unique] = hi;
				++unique;
			}
		}
	}
	return unique;
}

// Capture helpers

// True if placing `player`'s stone at (x, y) would capture at least one opponent pair.
bool wouldCapture(const Board& board, int x, int y, Player player) {
	Player opp = opponent(player);
	for (Direction direction : DIRECTIONS) {
		for (int sign : {1, -1}) {
			int x1 = x + sign * direction.x, y1 = y + sign * direction.y;
			int x2 = x + 2 * sign * direction.x, y2 = y + 2 * sign * direction.y;
			int x3 = x + 3 * sign * direction.x, y3 = y + 3 * sign * direction.y;
			if (!Board::inBounds(x1, y1) || !Board::inBounds(x2, y2) || !Board::inBounds(x3, y3))
				continue;
			if (board(x1, y1) == opp && board(x2, y2) == opp && board(x3, y3) == player)
				return true;
		}
	}
	return false;
}

// True if `capturer` can capture a pair from within the alignment on their next move.
// If yes, the alignment is defeasible and the game continues (endgame capture check 1).
bool canCaptureFromAlignment(const Board& board,
                             int start_x,
                             int start_y,
                             Direction alignment_direction,
                             int run_len,
                             Player capturer,
                             Player victim) {
	for (int i = 0; i < run_len; ++i) {
		int stone_x = start_x + i * alignment_direction.x;
		int stone_y = start_y + i * alignment_direction.y;

		for (Direction direction : DIRECTIONS) {
			for (int sign : {1, -1}) {
				int neighbor_x = stone_x + sign * direction.x;
				int neighbor_y = stone_y + sign * direction.y;
				if (!Board::inBounds(neighbor_x, neighbor_y) ||
				    board(neighbor_x, neighbor_y) != victim)
					continue;

				int before_x = stone_x - sign * direction.x,
				    before_y = stone_y - sign * direction.y;
				int after_x = neighbor_x + sign * direction.x,
				    after_y = neighbor_y + sign * direction.y;

				if (Board::inBounds(before_x, before_y) && board.isEmpty(before_x, before_y) &&
				    Board::inBounds(after_x, after_y) && board(after_x, after_y) == capturer)
					return true;

				if (Board::inBounds(after_x, after_y) && board.isEmpty(after_x, after_y) &&
				    Board::inBounds(before_x, before_y) && board(before_x, before_y) == capturer)
					return true;
			}
		}
	}
	return false;
}

// True if `capturer` can capture any adjacent pair of `victim` stones on the board.
// Used for endgame capture check 2.
bool canCapturePairAnywhere(const Board& board, Player capturer, Player victim) {
	for (Direction direction : DIRECTIONS) {
		for (int y = 0; y < BOARD_SIZE; ++y) {
			for (int x = 0; x < BOARD_SIZE; ++x) {
				if (board(x, y) != victim)
					continue;
				int x2 = x + direction.x, y2 = y + direction.y;
				if (!Board::inBounds(x2, y2) || board(x2, y2) != victim)
					continue;

				int before_x = x - direction.x, before_y = y - direction.y;
				int after_x = x2 + direction.x, after_y = y2 + direction.y;

				if (Board::inBounds(before_x, before_y) && board.isEmpty(before_x, before_y) &&
				    Board::inBounds(after_x, after_y) && board(after_x, after_y) == capturer)
					return true;

				if (Board::inBounds(after_x, after_y) && board.isEmpty(after_x, after_y) &&
				    Board::inBounds(before_x, before_y) && board(before_x, before_y) == capturer)
					return true;
			}
		}
	}
	return false;
}

} // anonymous namespace

bool GameState::isLegal(const Move& move) const {
	if (gameOver || !Board::inBounds(move.x, move.y) || !board.isEmpty(move.x, move.y))
		return false;

	// Capture exception: if the move captures opponent stones, double-three is allowed.
	if (wouldCapture(board, move.x, move.y, currentPlayer))
		return true;

	Board temp = board;
	temp.place(move.x, move.y, currentPlayer);

	int free_threes = 0;
	for (Direction direction : DIRECTIONS)
		free_threes += countFreeThreesDir(temp, move.x, move.y, direction, currentPlayer);

	return free_threes < 2;
}

// apply move to board. no legal check, isLegal must be called before this function
std::vector<Move> GameState::applyMove(const Move& move) {
	board.place(move.x, move.y, currentPlayer);
	lastMove = move;
	moveHistory.push_back(move);

	std::vector<Move> captured;
	Player opp = opponent(currentPlayer);

	for (Direction direction : DIRECTIONS) {
		auto checkFlank = [&](int dx, int dy) {
			int x1 = move.x + dx, y1 = move.y + dy;
			int x2 = move.x + 2 * dx, y2 = move.y + 2 * dy;
			int x3 = move.x + 3 * dx, y3 = move.y + 3 * dy;
			if (!Board::inBounds(x1, y1) || !Board::inBounds(x2, y2) || !Board::inBounds(x3, y3))
				return;
			if (board(x1, y1) == opp && board(x2, y2) == opp && board(x3, y3) == currentPlayer) {
				board.remove(x1, y1);
				board.remove(x2, y2);
				captured.push_back({x1, y1});
				captured.push_back({x2, y2});
				if (currentPlayer == Player::Black)
					++blackCaptures;
				else
					++whiteCaptures;
			}
		};
		checkFlank(direction.x, direction.y);
		checkFlank(-direction.x, -direction.y);
	}

	checkWin(move);

	if (!gameOver)
		currentPlayer = opponent(currentPlayer);

	return captured;
}

void GameState::checkWin(const Move& last) {
	Player current = currentPlayer;
	Player opp = opponent(current);
	int opp_captures = (current == Player::Black) ? whiteCaptures : blackCaptures;

	// Re-check a deferred alignment from the previous turn.
	// If the opponent (who just moved) failed to capture from opp's alignment,
	// opp wins now — unless current can win by captures instead (check 2).
	if (deferredWinMove_.isValid()) {
		Move deferred = deferredWinMove_;
		deferredWinMove_ = {};
		if (board(deferred.x, deferred.y) == opp) {
			for (Direction direction : DIRECTIONS) {
				if (runLength(board, deferred.x, deferred.y, direction, opp) >= 5) {
					int current_captures =
					    (current == Player::Black) ? blackCaptures : whiteCaptures;
					if (current_captures == 4 && canCapturePairAnywhere(board, current, opp)) {
						gameOver = true;
						winner = current;
						endReason = EndReason::Captures;
						return;
					}
					gameOver = true;
					winner = opp;
					endReason = EndReason::Alignment;
					return;
				}
			}
		}
	}

	for (Direction direction : DIRECTIONS) {
		int run_len = runLength(board, last.x, last.y, direction, current);
		if (run_len < 5)
			continue;

		auto [start_x, start_y] = runStart(board, last.x, last.y, direction, current);

		// Check 1: can the opponent capture a stone from this alignment? If yes, game continues.
		if (canCaptureFromAlignment(board, start_x, start_y, direction, run_len, opp, current)) {
			deferredWinMove_ = last; // remember for re-check on opponent's next turn
			continue;
		}

		// Check 2: if current player is one capture away from losing, opponent wins instead.
		if (opp_captures == 4 && canCapturePairAnywhere(board, opp, current)) {
			gameOver = true;
			winner = opp;
			endReason = EndReason::Captures;
			return;
		}

		gameOver = true;
		winner = current;
		endReason = EndReason::Alignment;
		return;
	}

	if (blackCaptures >= 5) {
		gameOver = true;
		winner = Player::Black;
		endReason = EndReason::Captures;
	} else if (whiteCaptures >= 5) {
		gameOver = true;
		winner = Player::White;
		endReason = EndReason::Captures;
	}
}

} // namespace gomoku
