#pragma once

#include "ai/Heuristic.hpp"
#include "ai/IEngine.hpp"
#include "ai/TranspositionTable.hpp"

#include <array>
#include <chrono>
#include <vector>

namespace gomoku::ai {

// A move with its evaluation score (from the searching player's perspective).
struct ScoredMove {
	Move move{};
	int score{0};
};

// Minimax engine: negamax + alpha-beta + iterative deepening +
// transposition table (Zobrist hashing) + killer-move heuristic.
class MinimaxEngine final : public IEngine {
  public:
	MinimaxEngine() = default;

	Move findBestMove(const GameState& state) override;
	std::string name() const override { return "MinimaxEngine"; }
	void setDepth(int depth) override { _maxDepth = std::max(1, depth); }
	void setTimeLimitMs(int ms) override { _timeLimitMs = std::max(10, ms); }
	void setWeights(const HeuristicWeights& w) { _weights = w; }
	void clearTT() { _tt.clear(); }

	// Top candidate moves from the last completed search depth, best first.
	// Available immediately after findBestMove() returns.
	const std::vector<ScoredMove>& candidates() const noexcept { return _lastCandidates; }

	// Depth of the last fully completed iterative-deepening iteration.
	// Available immediately after findBestMove() returns.
	int lastSearchDepth() const noexcept { return _lastSearchDepth; }

	// Test accessors — expose search statistics for white-box testing.
	int lastNodeCount() const noexcept { return _nodeCount; }
	Move lastKillerAt(int depth) const noexcept {
		if (depth < 0 || depth > MAX_KILLER_DEPTH)
			return {};
		return _killers[depth][0];
	}

  private:
	int _maxDepth = 10;
	int _timeLimitMs = 480;      // slightly under the 500 ms hard cap
	HeuristicWeights _weights{}; // scoring constants passed to Heuristic::evaluate

	// Search state — reset at the start of each findBestMove call.
	std::chrono::steady_clock::time_point _searchStart; 
	mutable int _nodeCount{0};
	mutable int _currentIterDepth{0}; // outer-loop depth currently being searched
	bool _timeUp{false};
	int _lastSearchDepth{0};

	// Transposition table — persists across findBestMove calls for TT warm-up
	// during iterative deepening.
	TranspositionTable _tt;

	// Killer moves: two quiet moves per depth level that caused a beta cut-off.
	// Indexed by remaining depth (0 … MAX_KILLER_DEPTH).
	static constexpr int MAX_KILLER_DEPTH = 16;
	std::array<std::array<Move, 2>, MAX_KILLER_DEPTH + 1> _killers{};

	// Top candidates from the last completed search iteration, sorted best-first.
	std::vector<ScoredMove> _lastCandidates{};

	static constexpr int INF_SCORE = 1'500'000'000;
	static constexpr int MAX_CANDIDATES = 5;
	static constexpr int ASPIRATION_DELTA = 40'000; // initial window half-width
	static constexpr int LMR_MIN_DEPTH = 3;
	static constexpr int LMR_MIN_MOVES = 4;
	static constexpr int LMR_AGGRESSIVE_DEPTH = 6;
	static constexpr int MAX_ROOT_CANDIDATES = 15;
	static constexpr int MAX_ASPIRATION_RETRIES = 2;

	// Release vs debug tuning.
	// Release: tight caps (3/2/2) bound the depth-10 tree to ~26k nodes worst-case
	// (~50 ms), ensuring MIN_GUARANTEED_DEPTH=10 always finishes within the 500 ms
	// budget.  Depths 11+ are time-bounded.
	// Debug: uniform cap=3 so the test suite stays fast.
#ifdef NDEBUG
	static constexpr int MIN_GUARANTEED_DEPTH = 10;
	// Tight caps for iterations ≤ MIN_GUARANTEED_DEPTH: ~26k worst-case nodes,
	// always finishing depth 10 well under the time budget.
	static constexpr int CAND_CAP_SHALLOW = 3; // remaining depth >= 7
	static constexpr int CAND_CAP_MID     = 2; // remaining depth 4–6
	static constexpr int CAND_CAP_DEEP    = 2; // remaining depth 1–3
	// Wider caps for bonus iterations > MIN_GUARANTEED_DEPTH: these are
	// time-bounded, so using more candidates lets the budget actually bind.
	static constexpr int CAND_CAP_SHALLOW_BONUS = 6;
	static constexpr int CAND_CAP_MID_BONUS     = 4;
	static constexpr int CAND_CAP_DEEP_BONUS    = 3;
#else
	static constexpr int MIN_GUARANTEED_DEPTH = 3;
	static constexpr int CAND_CAP_SHALLOW = 3;
	static constexpr int CAND_CAP_MID     = 3;
	static constexpr int CAND_CAP_DEEP    = 3;
	static constexpr int CAND_CAP_SHALLOW_BONUS = 3;
	static constexpr int CAND_CAP_MID_BONUS     = 3;
	static constexpr int CAND_CAP_DEEP_BONUS    = 3;
#endif

	// True if the time budget has been consumed.
	// Reads the clock at most once every 1 024 node visits.
	bool isTimeUp() const noexcept;

	// Lightweight GameState copy for search (skips heap-allocated fields).
	static GameState searchCopy(const GameState& src);

	// Run-length through (x, y) in direction ±(dx, dy) for `player`.
	static int runLen(const Board& b, int x, int y, int dx, int dy, Player p) noexcept;

	// Sort `moves` placing promising moves first.
	// Uses TT move hint, killer moves, win/block priorities, and run-length.
	void orderMoves(const GameState& state, std::vector<Move>& moves, int depth, Move ttMove) const;

	// Record `m` as a killer at `depth` (shift existing killer to slot 1).
	void storeKiller(int depth, Move m);

	// Core negamax with alpha-beta and TT integration.
	// `parentCandidates` is the pre-sorted, capped move list for this node;
	// `lastMove` is the move applied to reach this state (used for incremental
	// candidate expansion in child nodes).
	// Returns the score from the perspective of state.currentPlayer.
	int negamax(const GameState& state,
	            int depth,
	            int alpha,
	            int beta,
	            const std::vector<Move>& parentCandidates,
	            Move lastMove,
	            uint64_t hash);
};

} // namespace gomoku::ai
