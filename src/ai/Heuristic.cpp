#include "ai/Heuristic.hpp"

#include "core/Board.hpp"
#include "core/Direction.hpp"
#include "core/Player.hpp"

#include <algorithm>

namespace gomoku::ai {

namespace {

// score a run: 0 open ends = dead (can never complete)
int runScore(int len, int openEnds, const HeuristicWeights& w) {
	if (len >= 5)
		return WIN_SCORE - 1; // five in a row — very likely win but not confirmed terminal
	if (openEnds == 0)
		return 0; // blocked on both sides — useless

	switch (len) {
	case 4:
		return openEnds == 2 ? w.open4 : w.closed4;
	case 3:
		return openEnds == 2 ? w.open3 : w.closed3;
	case 2:
		return openEnds == 2 ? w.open2 : w.closed2;
	default:
		return 0;
	}
}

// sum scores for all runs in all 4 directions; each run counted once from its head.
//
// Two improvements over a naive run scanner:
//
// 1. potentialSize check (vklaouse/Gomoku insight):
//    Only score a run if leadEmpty + size + trailEmpty >= 5.
//    A run that can never expand to 5 stones is worthless regardless of length.
//    Example: W B B B . W → potentialSize=4 → score 0 (was incorrectly scored before).
//
// 2. One-gap support:
//    Detects patterns like B B _ B (jump-three) where one empty cell sits between
//    two groups of player stones.  The gap is confirmed only if more player stones
//    follow immediately after it (otherwise the empty is just the trailing open end).
//    Double-counting is prevented by skipping cells that are the immediate successor
//    of a confirmed gap (predecessor=empty, 2 cells back=player).
int scorePatterns(const Board& board, Player player, const HeuristicWeights& w) {
	int total = 0;
	const Player opp = opponent(player);

	for (auto [dx, dy] : DIRECTIONS) {
		for (int y = 0; y < BOARD_SIZE; ++y) {
			for (int x = 0; x < BOARD_SIZE; ++x) {
				if (board(x, y) != player)
					continue;

				// --- Run-start check ---
				// Skip if same-player predecessor exists (not the head of this run).
				if (Board::inBounds(x - dx, y - dy) && board(x - dx, y - dy) == player)
					continue;
				// Skip post-gap cells: predecessor=empty AND 2 back=player means
				// this cell is the continuation after a gap already counted from
				// the earlier run-start.  Prevents double-counting B B _ [B].
				if (Board::inBounds(x - dx, y - dy) && board.isEmpty(x - dx, y - dy) &&
				    Board::inBounds(x - 2 * dx, y - 2 * dy) &&
				    board(x - 2 * dx, y - 2 * dy) == player)
					continue;

				// --- Leading empty cells (stop at opp or OOB) ---
				int leadEmpty = 0;
				for (int i = 1; i <= 4; ++i) {
					int lx = x - i * dx, ly = y - i * dy;
					if (!Board::inBounds(lx, ly) || board(lx, ly) != Player::None)
						break;
					++leadEmpty;
				}

				// --- Solid run forward ---
				int size = 0;
				int cx = x, cy = y;
				while (Board::inBounds(cx, cy) && board(cx, cy) == player) {
					++size;
					cx += dx;
					cy += dy;
				}

				// --- Gap detection ---
				// If the first non-player cell is empty and the cell immediately
				// after it is another player stone, this is a real one-gap run.
				bool hasGap = false;
				if (Board::inBounds(cx, cy) && board.isEmpty(cx, cy)) {
					int ax = cx + dx, ay = cy + dy;
					if (Board::inBounds(ax, ay) && board(ax, ay) == player) {
						hasGap = true;
						cx = ax;
						cy = ay; // skip past the gap cell
						while (Board::inBounds(cx, cy) && board(cx, cy) == player) {
							++size;
							cx += dx;
							cy += dy;
						}
					}
					// If no player stones follow, fall through with cx still at the
					// first empty — it will be counted as a trailing empty below.
				}

				// --- Trailing empty cells and end-block detection ---
				bool blockEnd = false;
				int trailEmpty = 0;
				if (!Board::inBounds(cx, cy)) {
					// Hit OOB — run goes to the board edge, not blocked by opponent.
					blockEnd = false;
				} else if (board(cx, cy) == opp) {
					blockEnd = true;
				} else {
					// Count consecutive empties (stop at opp/player/OOB, cap at 4).
					for (; Board::inBounds(cx, cy) && board.isEmpty(cx, cy);
					     cx += dx, cy += dy) {
						if (++trailEmpty >= 4)
							break;
					}
					if (Board::inBounds(cx, cy) && board(cx, cy) == opp)
						blockEnd = true;
				}

				// --- potentialSize check ---
				// If the total available span can't reach 5 stones, this run is dead.
				int potentialSize = leadEmpty + size + (hasGap ? 1 : 0) + trailEmpty;
				if (potentialSize < 5)
					continue;

				int openEnds = (leadEmpty > 0 ? 1 : 0) +
				               (!blockEnd && trailEmpty > 0 ? 1 : 0);
				// When both external ends are fully blocked (openEnds==0) but the
				// run has an internal gap, the gap cell is the only available play.
				// Treat it as one effective open end so patterns like  B B _ B B
				// at the board edge are not erroneously scored as dead (score=0).
				// We only boost when openEnds==0 to avoid overstating patterns that
				// already have an external open end (e.g.  B B _ B _  stays at
				// closed3, not open3).
				if (hasGap && openEnds == 0)
					openEnds = 1;
				total += runScore(size, openEnds, w);
			}
		}
	}
	return total;
}

// Bonus for capture pairs already accumulated.
// Exponential scaling: urgency grows as we approach the 5-pair win.
int captureScore(int pairs, const HeuristicWeights& w) {
	if (pairs >= 5)
		return WIN_SCORE; // safety — game should already be over
	return w.cap[pairs];
}

// Penalty for each adjacent pair of `player`'s stones that is one move away
// from being captured: pattern  opp P P .  or  . P P opp  in any direction.
// Scales with how many capture pairs the opponent already has — an exposed
// pair when the opponent needs just one more to win is nearly game-ending.
int captureVulnerabilityScore(const Board& board,
                              Player player,
                              Player opp,
                              int oppPairs,
                              const HeuristicWeights& w) {
	// Penalty per exposed pair grows with the opponent's existing capture count.
	// At 4 pairs the opponent wins by capturing → penalty ≈ captureScore(4).
	const int penalty = w.vuln[std::min(oppPairs, 4)];

	int total = 0;
	for (auto [dx, dy] : DIRECTIONS) {
		for (int y = 0; y < BOARD_SIZE; ++y) {
			for (int x = 0; x < BOARD_SIZE; ++x) {
				if (board(x, y) != player)
					continue;
				// Only count from the "start" of a pair to avoid double-counting.
				if (Board::inBounds(x - dx, y - dy) && board(x - dx, y - dy) == player)
					continue;
				int x2 = x + dx, y2 = y + dy;
				if (!Board::inBounds(x2, y2) || board(x2, y2) != player)
					continue;
				// Adjacent pair found at (x,y)-(x2,y2).  Check both ends.
				int xa = x - dx, ya = y - dy;
				int xb = x2 + dx, yb = y2 + dy;
				bool aOpp = Board::inBounds(xa, ya) && board(xa, ya) == opp;
				bool bOpp = Board::inBounds(xb, yb) && board(xb, yb) == opp;
				bool aEmpty = Board::inBounds(xa, ya) && board.isEmpty(xa, ya);
				bool bEmpty = Board::inBounds(xb, yb) && board.isEmpty(xb, yb);
				if ((aOpp && bEmpty) || (bOpp && aEmpty))
					total += penalty;
			}
		}
	}
	return total;
}

} // anonymous namespace

int Heuristic::evaluate(const GameState& state, const HeuristicWeights& w) {
	// Terminal check first.
	if (state.gameOver) {
		if (state.winner == state.currentPlayer)
			return WIN_SCORE;
		if (state.winner != Player::None)
			return -WIN_SCORE;
		return 0; // draw
	}

	Player me = state.currentPlayer;
	Player opp = opponent(me);

	int myPairs = (me == Player::Black) ? state.blackCaptures : state.whiteCaptures;
	int oppPairs = (opp == Player::Black) ? state.blackCaptures : state.whiteCaptures;

	int myScore = scorePatterns(state.board, me, w) + captureScore(myPairs, w) -
	              captureVulnerabilityScore(state.board, me, opp, oppPairs, w);
	int oppScore = scorePatterns(state.board, opp, w) + captureScore(oppPairs, w) -
	               captureVulnerabilityScore(state.board, opp, me, myPairs, w);

	// Clamp to WIN_SCORE - 1 so the heuristic never returns ±WIN_SCORE for
	// non-terminal positions (WIN_SCORE is reserved for confirmed game-over nodes
	// in negamax).  Deferred-win boards can have a 5-in-a-row (returning
	// WIN_SCORE - 1 from runScore) that would otherwise push the sum past
	// WIN_SCORE and trigger a premature depth-loop break in findBestMove.
	constexpr int kMaxHeuristic = WIN_SCORE - 1;
	return std::clamp(myScore - oppScore, -kMaxHeuristic, kMaxHeuristic);
}

} // namespace gomoku::ai
