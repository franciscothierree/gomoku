#include "ai/MinimaxEngine.hpp"

#include "ai/Heuristic.hpp"
#include "ai/MoveGenerator.hpp"
#include "ai/ZobristTable.hpp"
#include "core/Direction.hpp"

#include <algorithm>
#include <climits>

namespace gomoku::ai {

bool MinimaxEngine::isTimeUp() const noexcept {
	++_nodeCount;
	// always complete the first MIN_GUARANTEED_DEPTH iterations
	if (_currentIterDepth <= MIN_GUARANTEED_DEPTH)
		return false;
	if (_nodeCount & 255)
		return false; // sample clock every 256 nodes
	using ms = std::chrono::milliseconds;
	return std::chrono::duration_cast<ms>(std::chrono::steady_clock::now() - _searchStart)
	           .count() >= _timeLimitMs;
}

GameState MinimaxEngine::searchCopy(const GameState& src) {
	GameState s = src; // default copy: includes deferredWinMove_ and all other fields
	s.moveHistory.clear(); // drop history vector to avoid O(n) heap copy
	return s;
}

int MinimaxEngine::runLen(const Board& b, int x, int y, int dx, int dy, Player p) noexcept {
	int len = 0;
	for (int s : {1, -1})
		for (int i = 1; i < BOARD_SIZE; ++i) {
			int nx = x + i * s * dx, ny = y + i * s * dy;
			if (!Board::inBounds(nx, ny) || (b(nx, ny)) != p)
				break;
			++len;
		}
	return len; // excludes (x, y) itself — caller adds 1 if the cell is occupied
}

void MinimaxEngine::storeKiller(int depth, Move m) {
	if (depth < 0 || depth > MAX_KILLER_DEPTH)
		return;
	auto& slot = _killers[depth];
	if (slot[0] != m) {
		slot[1] = slot[0];
		slot[0] = m;
	}
}

void MinimaxEngine::orderMoves(const GameState& state,
                               std::vector<Move>& moves,
                               int depth,
                               Move ttMove) const {
	Player me = state.currentPlayer;
	Player opp = opponent(me);

	// Killer slots for this depth (may be invalid moves — checked below).
	Move k0 = (depth >= 0 && depth <= MAX_KILLER_DEPTH) ? _killers[depth][0] : Move{};
	Move k1 = (depth >= 0 && depth <= MAX_KILLER_DEPTH) ? _killers[depth][1] : Move{};

	// Returns the number of open ends (0-2) of the run through (mx,my) for
	// player p in direction (dx,dy), treating (mx,my) as the joining cell.
	// (mx,my) must be empty on the board; we extend from it in both directions.
	auto runOpenEnds = [&](int mx, int my, int dx, int dy, Player p) -> int {
		int fx = mx, fy = my;
		while (Board::inBounds(fx + dx, fy + dy) && state.board(fx + dx, fy + dy) == p) {
			fx += dx;
			fy += dy;
		}
		int bx = mx, by = my;
		while (Board::inBounds(bx - dx, by - dy) && state.board(bx - dx, by - dy) == p) {
			bx -= dx;
			by -= dy;
		}
		bool openFront = Board::inBounds(fx + dx, fy + dy) && state.board.isEmpty(fx + dx, fy + dy);
		bool openBack = Board::inBounds(bx - dx, by - dy) && state.board.isEmpty(bx - dx, by - dy);
		return static_cast<int>(openFront) + static_cast<int>(openBack);
	};

	auto priority = [&](Move m) -> int {
		// TT best move from a previous iteration — try first.
		if (m == ttMove && ttMove.isValid())
			return 2'000'000;

		// compute run lengths through this cell for both players in all 4 directions
		int myLen[4] = {};
		int oppLen[4] = {};
		int myBest = 0, oppBest = 0;
		int myThreats = 0, oppThreats = 0;
		for (int d = 0; d < 4; ++d) {
			auto [dx, dy] = DIRECTIONS[d];
			myLen[d] = 1 + runLen(state.board, m.x, m.y, dx, dy, me);
			oppLen[d] = 1 + runLen(state.board, m.x, m.y, dx, dy, opp);
			if (myLen[d] > myBest)
				myBest = myLen[d];
			if (oppLen[d] > oppBest)
				oppBest = oppLen[d];
			if (myLen[d] >= 3)
				++myThreats;
			if (oppLen[d] >= 3)
				++oppThreats;
		}

		if (myBest >= 5)
			return 1'000'000; // immediate win
		if (myBest == 4) {
			// Open four (both ends free) = opponent cannot stop us — near-forced win.
			// Half-open four = one end blocked; opponent can block the other.
			for (int d = 0; d < 4; ++d) {
				if (myLen[d] == 4 && runOpenEnds(m.x, m.y, DIRECTIONS[d].x, DIRECTIONS[d].y, me) == 2)
					return 700'000;
			}
			return 450'000; // half-open four
		}

		if (oppBest >= 5)
			return 900'000; // must block!
		// Blocking opponent's four is more urgent than making my own half-open four:
		// their four → they win next move; my half-open four → opponent can block.
		if (oppBest == 4)
			return 520'000;

		// Block opponent's open three: if unblocked they make an open four next
		// turn, which is nearly unblockable.  Prioritise above fork detection.
		for (int d = 0; d < 4; ++d) {
			if (oppLen[d] == 3 && runOpenEnds(m.x, m.y, DIRECTIONS[d].x, DIRECTIONS[d].y, opp) == 2)
				return 390'000;
		}

		// Build own open three: one step away from a fork threat.
		// Needs to survive CAND_CAP_DEEP pruning, so place it above captures/killers.
		for (int d = 0; d < 4; ++d) {
			if (myLen[d] == 3 && runOpenEnds(m.x, m.y, DIRECTIONS[d].x, DIRECTIONS[d].y, me) == 2)
				return 280'000;
		}

		// fork: two directions with run >= 3 → two threats, can't both be blocked
		if (myThreats >= 2)
			return 350'000 + myBest * 1'000;
		if (oppThreats >= 2)
			return 320'000 + oppBest * 1'000; // block opponent fork

		// capture opportunity (simple flank pattern)
		for (auto [dx, dy] : DIRECTIONS) {
			for (int s : {1, -1}) {
				int x1 = m.x + s * dx, y1 = m.y + s * dy;
				int x2 = m.x + 2 * s * dx, y2 = m.y + 2 * s * dy;
				int x3 = m.x + 3 * s * dx, y3 = m.y + 3 * s * dy;
				if (Board::inBounds(x1, y1) && Board::inBounds(x2, y2) && Board::inBounds(x3, y3) &&
				    state.board(x1, y1) == opp && state.board(x2, y2) == opp &&
				    state.board(x3, y3) == me)
					return 300'000 + myBest * 1'000;
			}
		}

		// killer moves
		if (m == k0 && k0.isValid())
			return 200'000;
		if (m == k1 && k1.isValid())
			return 190'000;

		// general heuristic: longer run + centre preference
		int centrePref = (9 - std::abs(m.x - 9)) + (9 - std::abs(m.y - 9));
		return myBest * 10'000 + oppBest * 1'000 + centrePref;
	};

	std::stable_sort(moves.begin(), moves.end(), [&](Move a, Move b) {
		return priority(a) > priority(b);
	});
}

int MinimaxEngine::negamax(const GameState& state,
                           int depth,
                           int alpha,
                           int beta,
                           const std::vector<Move>& parentCandidates,
                           Move lastMove,
                           uint64_t hash) {
	if (_timeUp)
		return 0; // fast path once time is already known to be up
	if (isTimeUp()) {
		_timeUp = true;
		return 0;
	}

	// Terminal: the previous move ended the game.
	// When gameOver is true, currentPlayer was NOT switched (applyMove skips the
	// switch on game-over).  Two cases exist:
	//   a) currentPlayer just won (alignment / capture win, normal path):
	//      winner == currentPlayer → return -WIN_SCORE so the parent (also this
	//      player) inverts to +WIN_SCORE.
	//   b) The deferred-win check or endgame-capture check 2 resolved against the
	//      last mover (opponent wins): winner != currentPlayer → the parent must
	//      get -WIN_SCORE, so we return +WIN_SCORE here for the inversion.
	if (state.gameOver) {
		if (state.winner == Player::None)
			return 0;
		return (state.winner == state.currentPlayer) ? -WIN_SCORE : WIN_SCORE;
	}

	// Leaf: static evaluation.
	if (depth == 0)
		return Heuristic::evaluate(state, _weights);

	// `hash` is passed in incrementally — no need to recompute from scratch.
	const int origAlpha = alpha;
	Move ttMove{};

	if (const TTEntry* e = _tt.probe(hash, depth)) {
		// Extract TT best move for move ordering — this is the key ordering hint
		// that makes iterative deepening effective (tries previous depth's best
		// move first).
		if (e->bestX >= 0 && e->bestY >= 0)
			ttMove = {e->bestX, e->bestY};

		if (e->flag == TTFlag::Exact) {
			return e->score;
		}
		if (e->flag == TTFlag::LowerBound) {
			alpha = std::max(alpha, e->score);
		} else { // UpperBound
			beta = std::min(beta, e->score);
		}
		if (alpha >= beta)
			return e->score;
	}

	// Expand from parent's list: remove lastMove (now occupied) and add new
	// neighbours around it.  O(radius²) instead of O(board).
	auto moves = lastMove.isValid() ? MoveGenerator::expand(parentCandidates, lastMove, state.board)
	                                : MoveGenerator::generate(state);

	if (moves.empty())
		return Heuristic::evaluate(state, _weights);

	orderMoves(state, moves, depth, ttMove);

	// Guaranteed iterations (≤ MIN_GUARANTEED_DEPTH) use tight caps so depth 10
	// always finishes fast.  Bonus iterations use wider caps so the remaining
	// time budget actually binds rather than the engine racing past it.
	int candCap;
	if (_currentIterDepth <= MIN_GUARANTEED_DEPTH)
		candCap = (depth >= 7) ? CAND_CAP_SHALLOW : (depth >= 4) ? CAND_CAP_MID : CAND_CAP_DEEP;
	else
		candCap = (depth >= 7) ? CAND_CAP_SHALLOW_BONUS : (depth >= 4) ? CAND_CAP_MID_BONUS : CAND_CAP_DEEP_BONUS;
	if (static_cast<int>(moves.size()) > candCap)
		moves.resize(static_cast<std::size_t>(candCap));

	const ZobristTable& zt = ZobristTable::instance();
	int bestScore = -INF_SCORE;
	Move bestMove{}; // best move at this node — stored in TT for move ordering
	for (int i = 0; i < static_cast<int>(moves.size()); ++i) {
		Move m = moves[i];

		// Double-three moves are illegal and must not be evaluated — they can
		// produce a WIN_SCORE child (5-in-a-row from an illegal placement) that
		// causes a false early-break in the iterative deepening loop.
		if (!state.isLegal(m))
			continue;

		// Capture counts before apply (needed for incremental hash update).
		const int prevBlackCaps = state.blackCaptures;
		const int prevWhiteCaps = state.whiteCaptures;

		GameState child = searchCopy(state);
		auto captured = child.applyMove(m);

		// Incremental Zobrist hash: O(1) instead of O(board).
		uint64_t childHash = zt.update(hash,
		                               m,
		                               state.currentPlayer,
		                               captured,
		                               prevBlackCaps,
		                               child.blackCaptures,
		                               prevWhiteCaps,
		                               child.whiteCaptures);
		// Adjust for deferred-win state change: XOR in/out the deferred-win key.
		if (state.hasDeferredWin() != child.hasDeferredWin())
			childHash ^= zt.deferredWinKey();

		int score;
		bool tryLMR = (depth >= LMR_MIN_DEPTH) && (i >= LMR_MIN_MOVES);
		if (tryLMR) {
			int reduction = (depth >= LMR_AGGRESSIVE_DEPTH) ? 2 : 1;
			if (i >= 8)
				++reduction;
			// Null-window search at reduced depth.
			score = -negamax(child, depth - 1 - reduction, -alpha - 1, -alpha, moves, m, childHash);
			if (_timeUp)
				return 0;
			// If the reduced search failed high, re-search at full depth.
			if (score > alpha)
				score = -negamax(child, depth - 1, -beta, -alpha, moves, m, childHash);
		} else {
			score = -negamax(child, depth - 1, -beta, -alpha, moves, m, childHash);
		}

		if (_timeUp)
			return 0;

		if (score > bestScore) {
			bestScore = score;
			bestMove = m;
		}
		if (score > alpha)
			alpha = score;
		if (alpha >= beta) {
			storeKiller(depth, m); // quiet cut-off — record as killer
			break;
		}
	}

	TTFlag flag = TTFlag::Exact;
	if (bestScore <= origAlpha)
		flag = TTFlag::UpperBound;
	else if (bestScore >= beta)
		flag = TTFlag::LowerBound;
	_tt.store(hash, depth, bestScore, flag, bestMove);

	return bestScore;
}

Move MinimaxEngine::findBestMove(const GameState& state) {
	_searchStart = std::chrono::steady_clock::now();
	_nodeCount = 0;
	_currentIterDepth = 0;
	_timeUp = false;
	_lastSearchDepth = 0;
	_killers = {}; // reset killer table for this search

	auto candidates = MoveGenerator::generate(state);
	if (candidates.empty())
		return {9, 9}; // fallback

	// Immediate-win shortcut: play the winning move right now.
	// isLegal guard ensures we never return a double-three move even if it wins.
	for (Move m : candidates) {
		if (!state.isLegal(m))
			continue;
		GameState child = searchCopy(state);
		child.applyMove(m);
		if (child.gameOver && child.winner == state.currentPlayer) {
			_lastCandidates = {{m, WIN_SCORE}};
			_lastSearchDepth = 1;
			return m;
		}
	}

	// Pre-sort then cap the root candidate list.  Forcing moves (wins, blocks)
	// are ordered first so the top MAX_ROOT_CANDIDATES are always the most
	// critical ones and we never drop a winning/blocking move.
	orderMoves(state, candidates, 1, {});
	if (static_cast<int>(candidates.size()) > MAX_ROOT_CANDIDATES)
		candidates.resize(static_cast<std::size_t>(MAX_ROOT_CANDIDATES));

	Move bestMove = candidates.front();
	int prevScore = -INF_SCORE; // best score from the previous depth iteration
	_lastCandidates.clear();

	// Compute the root hash once; children update it incrementally in negamax.
	const uint64_t rootHash = ZobristTable::instance().compute(state);

	// Helper: sort iterScored descending and save to _lastCandidates (greedy
	// update so goto done always leaves something useful for callers).
	auto saveGreedy = [&](std::vector<ScoredMove>& scored, int d) {
		if (scored.empty())
			return;
		auto tmp = scored;
		std::sort(tmp.begin(), tmp.end(), [](const ScoredMove& a, const ScoredMove& b) {
			return a.score > b.score;
		});
		if (tmp.size() > static_cast<std::size_t>(MAX_CANDIDATES))
			tmp.resize(static_cast<std::size_t>(MAX_CANDIDATES));
		_lastCandidates = std::move(tmp);
		_lastSearchDepth = d;
	};

	// Iterative deepening with aspiration windows.
	for (int depth = 1; depth <= _maxDepth; ++depth) {
		_currentIterDepth = depth; // allows isTimeUp() to enforce the guarantee

		// Seed move ordering from the previous iteration's best move.
		orderMoves(state, candidates, depth, bestMove);

		// Aspiration window: start with a narrow band around prevScore.
		// Depth 1 (no prior score) and forced-win scores always use the full window.
		int aspirDelta = ASPIRATION_DELTA;
		int aspirAlpha =
		    (depth <= 1 || std::abs(prevScore) >= WIN_SCORE) ? -INF_SCORE : prevScore - aspirDelta;
		int aspirBeta =
		    (depth <= 1 || std::abs(prevScore) >= WIN_SCORE) ? INF_SCORE : prevScore + aspirDelta;

		// Time-adaptive root shrink: only after the guaranteed depth is past.
		// During depths 1..MIN_GUARANTEED_DEPTH we never shrink the root list.
		if (depth > MIN_GUARANTEED_DEPTH) {
			using ms = std::chrono::milliseconds;
			auto elapsed =
			    std::chrono::duration_cast<ms>(std::chrono::steady_clock::now() - _searchStart)
			        .count();
			if (elapsed > _timeLimitMs * 70 / 100) {
				int shrunk = std::max(3, static_cast<int>(candidates.size()) / 2);
				if (static_cast<int>(candidates.size()) > shrunk)
					candidates.resize(static_cast<std::size_t>(shrunk));
			}
		}

		// Retry loop: widen the aspiration window on fail-low / fail-high.
		// Cap retries so a volatile position never re-runs the full tree > 2 times.
		int aspirRetries = 0;
		for (;;) {
			int alpha = aspirAlpha; // advances upward as root moves are searched
			int iterScore = -INF_SCORE;
			Move iterBest = bestMove;
			std::vector<ScoredMove> iterScored;
			iterScored.reserve(candidates.size());

			const ZobristTable& zt2 = ZobristTable::instance();
			for (Move m : candidates) {
				if (!state.isLegal(m))
					continue;
				const int prevBC = state.blackCaptures;
				const int prevWC = state.whiteCaptures;
				GameState child = searchCopy(state);
				auto captured = child.applyMove(m);
				const uint64_t childHash = zt2.update(rootHash,
				                                      m,
				                                      state.currentPlayer,
				                                      captured,
				                                      prevBC,
				                                      child.blackCaptures,
				                                      prevWC,
				                                      child.whiteCaptures);

				int score =
				    -negamax(child, depth - 1, -aspirBeta, -alpha, candidates, m, childHash);

				if (_timeUp)
					goto done;

				iterScored.push_back({m, score});
				if (score > iterScore) {
					iterScore = score;
					iterBest = m;
				}
				if (score > alpha)
					alpha = score;
				if (alpha >= aspirBeta)
					break; // beta cut-off
			}

			if (_timeUp)
				goto done;

			// Greedily save candidates from this pass so a subsequent goto done
			// on timeout always has useful results, even when aspiration fails.
			// Scores may be window-bounded on failure but better than stale 0s.
			saveGreedy(iterScored, depth);

			if ((iterScore <= aspirAlpha && aspirAlpha > -INF_SCORE) ||
			    (iterScore >= aspirBeta && aspirBeta < INF_SCORE)) {
				// Fail-low or fail-high: widen window and retry.
				// After MAX_ASPIRATION_RETRIES fall back to the full window.
				// If budget is gone past guaranteed depth, bail with best so far.
				if (_timeUp && _currentIterDepth > MIN_GUARANTEED_DEPTH)
					goto done;
				if (++aspirRetries >= MAX_ASPIRATION_RETRIES) {
					aspirAlpha = -INF_SCORE;
					aspirBeta = INF_SCORE;
				} else {
					aspirDelta = std::min(aspirDelta * 2, INF_SCORE / 2);
					aspirAlpha = std::max(-INF_SCORE, prevScore - aspirDelta);
					aspirBeta = std::min(INF_SCORE, prevScore + aspirDelta);
				}
			} else {
				// Result is within the window: commit best move and score.
				// _lastCandidates already updated via saveGreedy() above.
				bestMove = iterBest;
				prevScore = iterScore;
				break;
			}
		}

		if (prevScore >= WIN_SCORE)
			break; // forced-win line found
	}

done:
	// Ensure the returned move is actually legal (double-three check deferred
	// from the generator to here for speed).  If the best-scored move is a
	// double-three, fall back to the first legal candidate.
	if (!state.isLegal(bestMove)) {
		for (Move m : candidates) {
			if (state.isLegal(m)) {
				bestMove = m;
				break;
			}
		}
	}
	return bestMove;
}

} // namespace gomoku::ai
