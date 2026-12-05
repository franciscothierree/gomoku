#include "ai/MinimaxEngine.hpp"

#include "core/GameState.hpp"

#include <algorithm>
#include <chrono>
#include <gtest/gtest.h>
#include <iostream>
#include <random>
#include <vector>

using namespace gomoku;
using namespace gomoku::ai;

// Play moves alternating Black then White.
static void playMoves(GameState& s, std::initializer_list<std::pair<int, int>> moves) {
	for (auto [x, y] : moves)
		s.applyMove({x, y});
}

TEST(MinimaxEngine, EmptyBoardReturnsValidMove) {
	MinimaxEngine engine;
	engine.setDepth(1);
	engine.setTimeLimitMs(200);

	GameState state;
	Move m = engine.findBestMove(state);

	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(Board::inBounds(m.x, m.y));
}

TEST(MinimaxEngine, EmptyBoardPrefersCenter) {
	MinimaxEngine engine;
	engine.setDepth(2);
	engine.setTimeLimitMs(500);

	GameState state;
	Move m = engine.findBestMove(state);

	// MoveGenerator returns only center on an empty board.
	EXPECT_EQ(m.x, 9);
	EXPECT_EQ(m.y, 9);
}

TEST(MinimaxEngine, FindsImmediateWin) {
	// Black has four in a row at (0..3, 0): playing (4,0) wins.
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(i, 0, Player::Black);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(2);
	engine.setTimeLimitMs(500);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 4);
	EXPECT_EQ(m.y, 0);
}

TEST(MinimaxEngine, BlocksOpponentFourInARow) {
	// White has four in a row at (0..3, 0); (-1,0) is out of bounds, so the
	// only blocking cell is (4,0).  Black must play there.
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(i, 0, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(1000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 4);
	EXPECT_EQ(m.y, 0);
}

TEST(MinimaxEngine, PrefersWinOverOtherMoves) {
	// Black has three in a row; two candidate winning extensions exist.
	// The engine must choose one of them.
	GameState state;
	state.board.place(5, 5, Player::Black);
	state.board.place(6, 5, Player::Black);
	state.board.place(7, 5, Player::Black);
	state.board.place(8, 5, Player::Black);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(2);
	engine.setTimeLimitMs(500);

	Move m = engine.findBestMove(state);
	// Winning extensions: (4,5) or (9,5).
	bool isWinner = (m.x == 4 && m.y == 5) || (m.x == 9 && m.y == 5);
	EXPECT_TRUE(isWinner) << "Expected (4,5) or (9,5), got (" << m.x << "," << m.y << ")";
}

TEST(MinimaxEngine, ReturnsWithinTimeBudget) {
	// Mid-game position (~16 stones) at depth 10 must finish within 500 ms
	// (release build).  Debug builds skip the timing assertion: MIN_GUARANTEED_DEPTH=10
	// means the engine always completes depth 10 regardless of the budget, and
	// unoptimised debug builds are an order of magnitude slower than release.
	GameState state;
	playMoves(state,
	          {{9, 9},
	           {10, 9},
	           {9, 10},
	           {10, 10},
	           {8, 9},
	           {11, 9},
	           {9, 8},
	           {9, 11},
	           {8, 10},
	           {11, 10},
	           {7, 9},
	           {12, 9},
	           {9, 7},
	           {9, 12},
	           {8, 8},
	           {10, 8}});

	MinimaxEngine engine;
	engine.setDepth(10);
	engine.setTimeLimitMs(500);

#ifndef NDEBUG
	// Debug builds skip this test: MIN_GUARANTEED_DEPTH=10 always completes
	// depth 10 regardless of budget, and unoptimised builds are ~20x slower.
	// Run `make MODE=build && make tests MODE=build` to verify release timing.
	GTEST_SKIP() << "Timing test skipped in debug build";
#endif

	auto t0 = std::chrono::steady_clock::now();
	Move m = engine.findBestMove(state);
	auto ms =
	    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
	        .count();
	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(state.isLegal(m));
	EXPECT_LE(ms, 600) << "Engine took " << ms << " ms at depth 10 (budget 500 ms)";
}

TEST(MinimaxEngine, DoesNotPlayIllegalMove) {
	// Put some pieces down and verify the engine's choice is always legal.
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}, {7, 9}});

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(500);

	Move m = engine.findBestMove(state);
	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(state.isLegal(m)) << "Engine chose illegal move (" << m.x << "," << m.y << ")";
}

TEST(MinimaxEngine, CanCapturePair) {
	// Pattern: _ W W B along row 0 (x=0 empty, x=1,2 White, x=3 Black).
	// Black plays (0,0) to capture the pair at (1,0)-(2,0).
	GameState state;
	state.board.place(3, 0, Player::Black);
	state.board.place(2, 0, Player::White);
	state.board.place(1, 0, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(2);
	engine.setTimeLimitMs(500);

	Move m = engine.findBestMove(state);
	// (0,0) is the unique capturing move here.
	EXPECT_EQ(m.x, 0);
	EXPECT_EQ(m.y, 0);
}

// Aspiration windows are an internal optimisation — the observable contract is
// that correctness is maintained and move quality does not regress.

TEST(MinimaxEngine, AspirationWindowsDoNotBreakImmediateWin) {
	// Same scenario as FindsImmediateWin but run at depth 5 (iterative
	// deepening will exercise the aspiration window logic from depth 2 onward).
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(i, 0, Player::Black);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(5);
	engine.setTimeLimitMs(1000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 4);
	EXPECT_EQ(m.y, 0);
}

TEST(MinimaxEngine, AspirationWindowsDoNotBreakBlocking) {
	// Same scenario as BlocksOpponentFourInARow at a higher depth.
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(i, 0, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(5);
	engine.setTimeLimitMs(1000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 4);
	EXPECT_EQ(m.y, 0);
}

TEST(MinimaxEngine, AspirationWindowsStayWithinBudget) {
	// Dense mid-game position (~20 stones) at depth 10 must finish within
	// 500 ms (release).  Tests that aspiration re-searches don't blow the budget.
	// Debug builds skip the timing assertion for the same reason as above.
	GameState state;
	playMoves(state, {{9, 9},  {10, 9}, {9, 10},  {10, 10}, {8, 9},  {11, 9}, {9, 8},
	                  {9, 11}, {8, 10}, {11, 10}, {7, 9},   {12, 9}, {9, 7},  {9, 12},
	                  {8, 8},  {10, 8}, {8, 11},  {10, 11}, {7, 10}, {11, 8}});

	MinimaxEngine engine;
	engine.setDepth(10);
	engine.setTimeLimitMs(500);

#ifndef NDEBUG
	GTEST_SKIP() << "Timing test skipped in debug build";
#endif

	auto t0 = std::chrono::steady_clock::now();
	Move m = engine.findBestMove(state);
	auto ms =
	    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
	        .count();
	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(state.isLegal(m));
	EXPECT_LE(ms, 600) << "Engine took " << ms << " ms at depth 10 (budget 500 ms)";
}

TEST(MinimaxEngine, ConsistentMoveAcrossDepths) {
	// For a position with a forced win, both depth-3 and depth-6 should
	// choose a winning move (aspiration windows must not suppress the result).
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(5 + i, 5, Player::Black);
	state.currentPlayer = Player::Black;

	auto isWinningMove = [](Move m) { return (m.x == 4 && m.y == 5) || (m.x == 9 && m.y == 5); };

	MinimaxEngine engineShallow;
	engineShallow.setDepth(3);
	engineShallow.setTimeLimitMs(500);
	EXPECT_TRUE(isWinningMove(engineShallow.findBestMove(state)));

	MinimaxEngine engineDeep;
	engineDeep.setDepth(6);
	engineDeep.setTimeLimitMs(1000);
	EXPECT_TRUE(isWinningMove(engineDeep.findBestMove(state)));
}

TEST(MinimaxEngine, TranspositionTableReducesNodeCount) {
	// The TT persists across findBestMove calls on the same engine instance.
	// Searching the same position twice at the same depth should visit fewer
	// nodes the second time because the first pass populated the TT.
	//
	// Use a mid-game position (many stones, large tactical tree) so the TT
	// benefit is substantial and the search completes well within the time
	// budget on both calls.
	GameState state;
	playMoves(state,
	          {{9, 9},
	           {9, 10},
	           {8, 9},
	           {10, 9},
	           {7, 9},
	           {11, 9},
	           {9, 8},
	           {9, 11},
	           {8, 8},
	           {10, 8},
	           {7, 8},
	           {11, 8}});

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(30000); // generous — ensures search completes fully

	engine.findBestMove(state);
	int coldNodes = engine.lastNodeCount();

	engine.findBestMove(state); // warm TT — same position, same depth
	int warmNodes = engine.lastNodeCount();

	EXPECT_LT(warmNodes, coldNodes) << "Warm TT should visit fewer nodes than cold TT "
	                                << "(cold=" << coldNodes << ", warm=" << warmNodes << ")";
}

TEST(MinimaxEngine, TranspositionTableDoesNotProduceIllegalMove) {
	// Whether the TT is warm or cold, the chosen move must always be legal.
	// (Two equal-scored moves may differ between calls due to TT-induced
	// pruning order changes — exact equality is intentionally not checked.)
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}, {7, 9}});

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(2000);

	Move cold = engine.findBestMove(state); // cold TT
	EXPECT_TRUE(state.isLegal(cold)) << "Cold-TT move is illegal";

	Move warm = engine.findBestMove(state); // warm TT
	EXPECT_TRUE(state.isLegal(warm)) << "Warm-TT move is illegal";
}

TEST(MinimaxEngine, TranspositionTableHitsOnTransposedPosition) {
	// Two move sequences that reach the same board position should benefit from
	// TT entries stored during the first search.  We verify this by checking
	// that node count is strictly lower when the transposed position is searched
	// on the same engine instance.
	//
	// Sequence A:  Black(9,9)→White(9,10)→Black(8,9)
	// Sequence B:  Black(8,9)→White(9,10)→Black(9,9)  (same final board)
	GameState seqA;
	playMoves(seqA, {{9, 9}, {9, 10}, {8, 9}});

	GameState seqB;
	playMoves(seqB, {{8, 9}, {9, 10}, {9, 9}});

	// Both states should have the same board but different move history;
	// the TT ignores move history — it keys on the board + side-to-move.
	ASSERT_EQ(seqA.board, seqB.board);
	ASSERT_EQ(seqA.currentPlayer, seqB.currentPlayer);

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(2000);

	engine.findBestMove(seqA); // warms TT for this board
	int nodesAfterA = engine.lastNodeCount();

	engine.findBestMove(seqB); // should hit TT entries from seqA search
	int nodesAfterB = engine.lastNodeCount();

	EXPECT_LT(nodesAfterB, nodesAfterA)
	    << "Transposed position should get TT hits "
	    << "(seqA nodes=" << nodesAfterA << ", seqB nodes=" << nodesAfterB << ")";
}

TEST(MinimaxEngine, KillersPopulatedAfterSearch) {
	// After any sufficiently deep search, the killer table should contain at
	// least one valid move — evidence that beta cut-offs occurred and
	// storeKiller() was called.
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}, {7, 9}, {11, 9}});

	MinimaxEngine engine;
	engine.setDepth(5);
	engine.setTimeLimitMs(2000);
	engine.findBestMove(state);

	// Check several depth levels — at least one should hold a valid move.
	bool anyKillerFound = false;
	for (int d = 1; d <= 5; ++d) {
		Move k = engine.lastKillerAt(d);
		if (k.isValid() && Board::inBounds(k.x, k.y)) {
			anyKillerFound = true;
			break;
		}
	}
	EXPECT_TRUE(anyKillerFound) << "No killers stored after depth-5 search — "
	                               "storeKiller() may not be firing";
}

TEST(MinimaxEngine, KillersAreValidMoves) {
	// Every non-default killer stored must be a valid board coordinate.
	GameState state;
	playMoves(state, {{9, 9}, {10, 10}, {8, 8}, {11, 11}, {7, 7}});

	MinimaxEngine engine;
	engine.setDepth(5);
	engine.setTimeLimitMs(2000);
	engine.findBestMove(state);

	for (int d = 0; d <= 5; ++d) {
		Move k = engine.lastKillerAt(d);
		if (k.isValid()) { // default Move{-1,-1} is skipped
			EXPECT_TRUE(Board::inBounds(k.x, k.y))
			    << "Killer at depth " << d << " is out of bounds: (" << k.x << "," << k.y << ")";
		}
	}
}

TEST(MinimaxEngine, KillersResetBetweenSearches) {
	// killers_ is cleared at the start of each findBestMove call.
	// After the first search killers are populated; immediately after a search
	// on a trivial empty-ish state at depth 1 (no beta cuts at all depths),
	// the table at higher unused depths must be empty.
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.currentPlayer = Player::White;

	MinimaxEngine engine;

	// Populate killers with a deeper search.
	engine.setDepth(5);
	engine.setTimeLimitMs(2000);
	engine.findBestMove(state);

	// Now run a depth-1 search — killers are reset at entry.
	engine.setDepth(1);
	engine.findBestMove(state);

	// Depth > 1 was never reached, so those killer slots must be empty.
	for (int d = 2; d <= 5; ++d) {
		Move k = engine.lastKillerAt(d);
		EXPECT_FALSE(k.isValid()) << "Killer at depth " << d
		                          << " was not reset before the second search";
	}
}

TEST(MinimaxEngine, AspirationWindowHandlesLargeScoreSwing) {
	// Set up a position where the score jumps dramatically between depth
	// iterations, forcing at least one aspiration fail-high retry.
	//
	// Black has three in a row plus a separate open-two.  At shallow depth the
	// score is modest; at depth 4+ the engine sees it can extend to an open
	// four, yielding a score ≈ 1 000 000 — well above the ±10 000 window
	// anchored on the shallow result.
	GameState state;
	state.board.place(6, 9, Player::Black);
	state.board.place(7, 9, Player::Black);
	state.board.place(8, 9, Player::Black);
	// White stone nearby to make the position non-trivial.
	state.board.place(6, 10, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(6);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);

	// The engine must still return a valid, legal move despite the score swing.
	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(Board::inBounds(m.x, m.y));
	EXPECT_TRUE(state.isLegal(m));
}

TEST(MinimaxEngine, CandidatesNonEmptyAfterSearch) {
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}});

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(1000);
	engine.findBestMove(state);

	EXPECT_FALSE(engine.candidates().empty())
	    << "candidates() should be non-empty after a successful search";
}

TEST(MinimaxEngine, CandidatesBestFirstOrdering) {
	// Scores must be non-increasing (best move first).
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}, {7, 9}});

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(2000);
	engine.findBestMove(state);

	const auto& cands = engine.candidates();
	ASSERT_GE(cands.size(), 1u);
	for (std::size_t i = 1; i < cands.size(); ++i)
		EXPECT_GE(cands[i - 1].score, cands[i].score)
		    << "candidates()[" << i - 1 << "].score=" << cands[i - 1].score << " < candidates()["
		    << i << "].score=" << cands[i].score;
}

TEST(MinimaxEngine, CandidatesCountAtMostMax) {
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}});

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(2000);
	engine.findBestMove(state);

	EXPECT_LE(engine.candidates().size(), 5u)
	    << "candidates() should return at most kMaxCandidates entries";
}

TEST(MinimaxEngine, CandidatesBestMoveIsFirstCandidate) {
	// The move returned by findBestMove must equal candidates()[0].move.
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}, {7, 9}});

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(2000);
	Move best = engine.findBestMove(state);

	ASSERT_FALSE(engine.candidates().empty());
	EXPECT_EQ(engine.candidates()[0].move, best)
	    << "First candidate must match the move returned by findBestMove";
}

TEST(MinimaxEngine, CandidatesAllLegalMoves) {
	// Every candidate must be a legal move in the searched position.
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}, {8, 9}, {10, 9}});

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(1000);
	engine.findBestMove(state);

	for (const auto& c : engine.candidates()) {
		EXPECT_TRUE(c.move.isValid()) << "Candidate move is invalid";
		EXPECT_TRUE(state.isLegal(c.move))
		    << "Candidate (" << c.move.x << "," << c.move.y << ") is not legal";
	}
}

TEST(MinimaxEngine, CandidatesIncludeImmediateWin) {
	// When there is an immediate winning move, candidates()[0] should be it.
	GameState state;
	for (int i = 0; i < 4; ++i)
		state.board.place(i, 0, Player::Black);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(500);
	engine.findBestMove(state);

	ASSERT_FALSE(engine.candidates().empty());
	const auto& top = engine.candidates()[0];
	EXPECT_EQ(top.move.x, 4);
	EXPECT_EQ(top.move.y, 0);
}

TEST(MinimaxEngine, CandidatesClearedAndRepopulatedEachSearch) {
	// Candidates from a previous search must be replaced, not appended.
	GameState state;
	playMoves(state, {{9, 9}, {9, 10}});

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(1000);

	engine.findBestMove(state);
	std::size_t firstCount = engine.candidates().size();

	engine.findBestMove(state); // second call on same position
	EXPECT_EQ(engine.candidates().size(), firstCount)
	    << "Repeated search should produce the same candidate count, not append";
}

TEST(MinimaxEngine, AspirationWindowHandlesNegativeScoreSwing) {
	// Mirror of the above: the engine is in a bad position (many opponent
	// threats) so the score is deeply negative — the window must widen
	// downward (fail-low) and still return a valid defensive move.
	GameState state;
	// White has three in a row; Black has only scattered stones.
	state.board.place(6, 9, Player::White);
	state.board.place(7, 9, Player::White);
	state.board.place(8, 9, Player::White);
	state.board.place(6, 8, Player::White);
	state.board.place(7, 8, Player::White);
	state.board.place(9, 9, Player::Black);
	state.board.place(9, 8, Player::Black);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(5);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);

	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(Board::inBounds(m.x, m.y));
	EXPECT_TRUE(state.isLegal(m));
}

// ---------------------------------------------------------------------------
// Deferred-win negamax sign bug (regression test)
//
// Bug (fixed in negamax): when a deferred win fires inside the search tree
// the child state has gameOver=true, winner=White, currentPlayer=Black (the
// switch is skipped on game-over).  The old code unconditionally returned
// -WIN_SCORE, which the parent inverted to +WIN_SCORE — treating a move that
// LOSES via the deferred win as a winning move.  The engine therefore played
// any non-escaping move (all scored WIN_SCORE) instead of the only real
// escape: capturing the pair that anchors White's alignment.
//
// Fix: return (winner == currentPlayer) ? -WIN_SCORE : WIN_SCORE so the
// sign correctly reflects which side the game-over favoured.
// ---------------------------------------------------------------------------
TEST(MinimaxEngine, EscapesDeferredWinThreat) {
	// Board setup (built via applyMove so checkWin wires deferredWinMove_):
	//
	//   row 7:  . . . . . . . B . . . . .   ← Black flanker at (7,7)
	//   row 8:  . . . . . . . W . . . . .   ← White pair-stone at (7,8)
	//   row 9:  . . . . . W W W W W . . .   ← White 5-in-a-row (5..9, 9), DEFERRED
	//   row 10: . . . . . . . _ . . . . .   ← (7,10) empty — the only escape
	//
	// After White plays (9,9), canCaptureFromAlignment finds:
	//   empty(7,10) – W(7,9) – W(7,8) – B(7,7)
	// so the win is deferred.  Black must play (7,10) to capture (7,9)+(7,8)
	// and break the alignment; any other move lets the deferred win fire.
	//
	// Move sequence (neutral Black pads to honour strict alternation):
	//   B(0,0) W(5,9)   B(0,1) W(6,9)   B(0,2) W(7,9)
	//   B(0,3) W(8,9)   B(7,7) W(7,8)   B(0,4) W(9,9) ← deferred

	// Use widely-scattered neutral Black pads so no accidental 5-in-a-row fires.
	GameState state;
	state.applyMove({0,  0}); state.applyMove({5, 9});
	state.applyMove({18, 0}); state.applyMove({6, 9});
	state.applyMove({0, 18}); state.applyMove({7, 9});
	state.applyMove({18,18}); state.applyMove({8, 9});
	state.applyMove({7,  7}); state.applyMove({7, 8});
	state.applyMove({0,  9}); state.applyMove({9, 9}); // deferred win set here

	ASSERT_FALSE(state.gameOver) << "Deferred win should leave gameOver=false";
	ASSERT_TRUE(state.hasDeferredWin()) << "deferredWinMove_ must be set";
	ASSERT_EQ(state.currentPlayer, Player::Black);
	ASSERT_TRUE(state.isLegal({7, 10})) << "Escape capture at (7,10) must be legal";

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(5000);

	Move m = engine.findBestMove(state);

	EXPECT_EQ(m.x, 7);
	EXPECT_EQ(m.y, 10)
	    << "Engine must escape via capture at (7,10) but played (" << m.x << "," << m.y << ")";
}

// ---------------------------------------------------------------------------
// Immediate-win shortcut legality bug (regression test)
//
// Bug (fixed): the immediate-win shortcut iterated candidates without calling
// isLegal(m) first.  A move that creates 5-in-a-row but is ALSO a double-three
// (illegal) would be returned directly by findBestMove; replyMove then rejected
// it with ERROR and played nothing.
//
// Fix: added `if (!state.isLegal(m)) continue;` before the child applyMove.
// ---------------------------------------------------------------------------
TEST(MinimaxEngine, SkipsIllegalDoublethreeWinningMove) {
	// Black has 4-in-a-row at (5..8, 9); only (9,9) extends to a win because
	// (4,9) is blocked by White.  But (9,9) is a double-three:
	//   • vertical free-three: B(9,7) – B(9,8) – ?(9,9) – empty(9,10)  (open both ends)
	//   • diagonal free-three: B(7,7) – B(8,8) – ?(9,9) – empty(10,10)  (open both ends)
	// → isLegal({9,9}) == false.
	//
	// Pre-fix: shortcut returned (9,9) (illegal).
	// Post-fix: shortcut skips (9,9), falls through to full search, returns a
	//           legal move (no win possible, engine plays best defensive move).
	GameState state;
	state.board.place(5, 9, Player::Black);
	state.board.place(6, 9, Player::Black);
	state.board.place(7, 9, Player::Black);
	state.board.place(8, 9, Player::Black);
	// Vertical pair that makes (9,9) a free-three in the y-direction.
	state.board.place(9, 7, Player::Black);
	state.board.place(9, 8, Player::Black);
	// Diagonal pair that makes (9,9) a free-three in the (1,1)-direction.
	state.board.place(7, 7, Player::Black);
	state.board.place(8, 8, Player::Black);
	// White stone blocks the left extension so (9,9) is the only winning cell.
	state.board.place(4, 9, Player::White);
	state.currentPlayer = Player::Black;

	ASSERT_FALSE(state.isLegal({9, 9})) << "Precondition: (9,9) must be an illegal double-three";

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);

	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(state.isLegal(m))
	    << "Engine returned illegal move (" << m.x << "," << m.y << ")";
	EXPECT_FALSE(m.x == 9 && m.y == 9)
	    << "Engine must not return the illegal double-three winning move";
}

// ---------------------------------------------------------------------------
// Heuristic clamp bug (regression test)
//
// Bug (fixed): scorePatterns returned WIN_SCORE-1 for any run >= 5 in a board
// that has a deferred win (5-in-a-row but gameOver==false).  Two such runs,
// or a high captureScore on top, could push myScore-oppScore past WIN_SCORE.
// findBestMove then hit `if (prevScore >= WIN_SCORE) break` at depth=1 and
// returned a shallow move without deeper search.
//
// Fix: clamp Heuristic::evaluate return to ±(WIN_SCORE-1) for non-terminal
// positions so the depth-loop break is reserved for confirmed game-over nodes.
// ---------------------------------------------------------------------------
TEST(MinimaxEngine, HeuristicDoesNotTriggerPrematureDepthBreak) {
	// Reuse the EscapesDeferredWinThreat position: deferred win active,
	// Black must escape.  Without the clamp a leaf evaluation of a non-escape
	// child could return >= WIN_SCORE and cause findBestMove to stop at depth=1
	// and return a random non-escape move.
	// With the clamp the search continues to at least depth=2 where it sees
	// every non-escape child leads to a game-over loss.
	GameState state;
	state.applyMove({0,  0}); state.applyMove({5, 9});
	state.applyMove({18, 0}); state.applyMove({6, 9});
	state.applyMove({0, 18}); state.applyMove({7, 9});
	state.applyMove({18,18}); state.applyMove({8, 9});
	state.applyMove({7,  7}); state.applyMove({7, 8});
	state.applyMove({0,  9}); state.applyMove({9, 9});

	ASSERT_TRUE(state.hasDeferredWin());
	ASSERT_EQ(state.currentPlayer, Player::Black);

	MinimaxEngine engine;
	engine.setDepth(4);
	engine.setTimeLimitMs(5000);

	engine.findBestMove(state);

	// Pre-fix: depth loop broke at depth=1 due to inflated heuristic score.
	// Post-fix: search reaches at least depth=2 before stopping.
	EXPECT_GE(engine.lastSearchDepth(), 2)
	    << "Search stopped at depth=1 — heuristic may have returned >= WIN_SCORE "
	       "for a non-terminal position";
}

// Balanced opening (6 stones, centred, symmetrical) — no forced win at shallow
// depth.  Given a generous time budget, iterative deepening must complete all
// 10 target iterations (the time limit is the real constraint in production;
// here we verify the search itself reaches the target depth).
TEST(MinimaxEngine, GuaranteedDepthAlwaysReachesMinimum) {
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.board.place(10, 9, Player::White);
	state.board.place(9, 10, Player::Black);
	state.board.place(10, 10, Player::White);
	state.board.place(8, 9, Player::Black);
	state.board.place(11, 9, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(10);
	engine.setTimeLimitMs(5000); // generous budget — tests the search, not time control

	Move m = engine.findBestMove(state);

	EXPECT_TRUE(m.isValid());
	EXPECT_TRUE(state.isLegal(m));
	EXPECT_EQ(engine.lastSearchDepth(), 10);
}

// When maxDepth is above 10, the engine still reaches depth 10 given enough time.
TEST(MinimaxEngine, GuaranteedDepthHoldsForHigherMaxDepth) {
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.board.place(10, 9, Player::White);
	state.board.place(9, 10, Player::Black);
	state.board.place(10, 10, Player::White);
	state.board.place(8, 9, Player::Black);
	state.board.place(11, 9, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(12);
	engine.setTimeLimitMs(5000); // generous budget — depth 10+ must be reachable

	engine.findBestMove(state);

	// Iterations 1-10 must complete; 11-12 may complete too.
	EXPECT_GE(engine.lastSearchDepth(), 10);
}

// ===========================================================================
// Self-play stress tests
//
// Two MinimaxEngine instances play each other.  Every game is started from a
// short random opening (2-5 moves) drawn from a seeded PRNG so the suite is
// fully deterministic and covers a wide variety of positions.
//
// After every AI move we assert game-logic invariants:
//   1. The returned move is valid and legal.
//   2. Capture counts are non-decreasing and never exceed the win threshold
//      (5 pairs) while gameOver is still false.
//   3. Once 5 pairs are reached, gameOver must be set immediately.
//   4. The game terminates within a reasonable bound (no infinite loops).
//   5. The declared winner is consistent with the end reason.
// ===========================================================================

// Collect every legal move on the board near the centre (cols/rows 4-14).
static std::vector<Move> legalMovesNearCentre(const GameState& state) {
	std::vector<Move> moves;
	for (int y = 4; y <= 14; ++y)
		for (int x = 4; x <= 14; ++x)
			if (state.isLegal({x, y}))
				moves.push_back({x, y});
	return moves;
}

// Play one complete AI-vs-AI game starting from `seed_state`.
// Returns true if all invariants held throughout the game.
static ::testing::AssertionResult playSelfPlayGame(int game_id,
                                                    const GameState& seed_state,
                                                    int depth,
                                                    int time_ms,
                                                    int max_moves,
                                                    int& out_moves) {
	GameState state = seed_state;
	MinimaxEngine engine;
	engine.setDepth(depth);
	engine.setTimeLimitMs(time_ms);

	out_moves = 0;
	while (!state.gameOver && out_moves < max_moves) {
		Move m = engine.findBestMove(state);

		if (!m.isValid())
			return ::testing::AssertionFailure()
			       << "Game " << game_id << " move " << out_moves
			       << ": engine returned an invalid move";

		if (!state.isLegal(m))
			return ::testing::AssertionFailure()
			       << "Game " << game_id << " move " << out_moves
			       << ": engine returned illegal move (" << m.x << "," << m.y << ")";

		int prevBlack = state.blackCaptures;
		int prevWhite = state.whiteCaptures;

		state.applyMove(m);
		++out_moves;

		if (state.blackCaptures < prevBlack)
			return ::testing::AssertionFailure()
			       << "Game " << game_id << ": blackCaptures decreased after move " << out_moves;
		if (state.whiteCaptures < prevWhite)
			return ::testing::AssertionFailure()
			       << "Game " << game_id << ": whiteCaptures decreased after move " << out_moves;

		// If someone just reached 5 pairs the game must be over.
		if ((state.blackCaptures >= 5 || state.whiteCaptures >= 5) && !state.gameOver)
			return ::testing::AssertionFailure()
			       << "Game " << game_id << ": 5 capture-pairs reached but gameOver not set "
			       << "(B=" << state.blackCaptures << " W=" << state.whiteCaptures << ")";

		// Capture counts must never exceed 5 while the game is still ongoing.
		if (!state.gameOver) {
			if (state.blackCaptures > 5 || state.whiteCaptures > 5)
				return ::testing::AssertionFailure()
				       << "Game " << game_id << ": capture count exceeded 5 without ending the game";
		}
	}

	if (!state.gameOver)
		return ::testing::AssertionFailure()
		       << "Game " << game_id << " did not finish within " << max_moves << " moves";

	if (state.winner == Player::None)
		return ::testing::AssertionFailure()
		       << "Game " << game_id << ": gameOver=true but winner=None";

	if (state.endReason == EndReason::Captures) {
		// A direct capture win: winner has ≥ 5 pairs (a double-capture can
		// jump past 5 in one move, e.g. 4 → 6).
		// A Check-2 win: the game ends because the opponent CAN capture any
		// pair anywhere AND already has 4 pairs; the 5th capture is never
		// physically executed, so winner_pairs == 4 is valid here.
		int winner_pairs = (state.winner == Player::Black) ? state.blackCaptures
		                                                    : state.whiteCaptures;
		if (winner_pairs < 4)
			return ::testing::AssertionFailure()
			       << "Game " << game_id << ": EndReason=Captures but winner has only "
			       << winner_pairs << " pair(s) "
			       << "(B=" << state.blackCaptures << " W=" << state.whiteCaptures << ")";
	}

	return ::testing::AssertionSuccess();
}

// 200 games at depth 2 — fast, covers many opening variations.
TEST(MinimaxEngine, SelfPlayShallow) {
	constexpr int kGames   = 200;
	constexpr int kDepth   = 2;
	constexpr int kTimeMs  = 100;
	constexpr int kMaxMoves = 300;

	// std::mt19937::result_type is 32-bit, so the 64-bit literal is truncated to
	// 3726250807. Make that explicit: the implicit conversion trips
	// -Wconstant-conversion under clang's -Werror, and the seed is unchanged.
	std::mt19937 rng(static_cast<std::mt19937::result_type>(0x42c0de1a1337ULL));

	int total_moves = 0;

	for (int game = 0; game < kGames; ++game) {
		// Build a random opening: 2-5 legal moves from the centre region.
		GameState seed;
		int rand_plies = 2 + static_cast<int>(rng() % 4);
		for (int p = 0; p < rand_plies && !seed.gameOver; ++p) {
			auto legal = legalMovesNearCentre(seed);
			if (legal.empty()) break;
			seed.applyMove(legal[rng() % legal.size()]);
		}
		if (seed.gameOver) continue; // opening accidentally finished — skip

		int moves = 0;
		ASSERT_TRUE(playSelfPlayGame(game, seed, kDepth, kTimeMs, kMaxMoves, moves))
		    << "(depth=" << kDepth << ")";
		total_moves += moves;
	}

	std::cout << "[SelfPlayShallow] " << kGames << " games, avg "
	          << (kGames > 0 ? total_moves / kGames : 0) << " moves/game\n";
}

// 20 games at depth 5 — stronger play, verifies deeper search doesn't corrupt state.
TEST(MinimaxEngine, SelfPlayDeep) {
	constexpr int kGames    = 20;
	constexpr int kDepth    = 5;
	constexpr int kTimeMs   = 300;
	constexpr int kMaxMoves = 300;

	std::mt19937 rng(0xdeadbeefULL);

	int total_moves = 0;

	for (int game = 0; game < kGames; ++game) {
		GameState seed;
		int rand_plies = 2 + static_cast<int>(rng() % 4);
		for (int p = 0; p < rand_plies && !seed.gameOver; ++p) {
			auto legal = legalMovesNearCentre(seed);
			if (legal.empty()) break;
			seed.applyMove(legal[rng() % legal.size()]);
		}
		if (seed.gameOver) continue;

		int moves = 0;
		ASSERT_TRUE(playSelfPlayGame(game, seed, kDepth, kTimeMs, kMaxMoves, moves))
		    << "(depth=" << kDepth << ")";
		total_moves += moves;
	}

	std::cout << "[SelfPlayDeep] " << kGames << " games, avg "
	          << (kGames > 0 ? total_moves / kGames : 0) << " moves/game\n";
}

// ---------------------------------------------------------------------------
// Capture-win tactical tests
// ---------------------------------------------------------------------------

// Black has 4 captured pairs and a capturable W pair. Engine must capture it.
TEST(MinimaxEngine, FindsCaptureWinAtFourPairs) {
	// Pattern along row 5: B(2,5) W(3,5) W(4,5) — playing (5,5) wins.
	GameState state;
	state.board.place(2, 5, Player::Black);
	state.board.place(3, 5, Player::White);
	state.board.place(4, 5, Player::White);
	state.board.place(9, 9, Player::Black);
	state.board.place(9, 10, Player::White);
	state.blackCaptures = 4;
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 5);
	EXPECT_EQ(m.y, 5) << "Engine must capture (5,5) to win; played (" << m.x << "," << m.y << ")";
}

// White has 4 captured pairs and an exposed B pair. Black must plug the gap
// before White completes the 5th capture on its next turn.
TEST(MinimaxEngine, BlocksOpponentAtFourPairs) {
	// Exposed B pair: B(6,9) B(7,9), W(5,9) on left, (8,9) empty right anchor.
	// White plays (8,9) next → captures → wins. Black must play (8,9) first.
	GameState state;
	state.board.place(5, 9, Player::White);
	state.board.place(6, 9, Player::Black);
	state.board.place(7, 9, Player::Black);
	state.board.place(9, 9, Player::White);
	state.board.place(9, 10, Player::Black);
	state.whiteCaptures = 4;
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 8);
	EXPECT_EQ(m.y, 9) << "Engine must block (8,9) to prevent W's capture win; played ("
	                   << m.x << "," << m.y << ")";
}

// Black can capture two W pairs simultaneously with a single move.
TEST(MinimaxEngine, FindsDoubleCaptureMove) {
	// Horizontal: B(5,9) W(6,9) W(7,9) — needs (8,9)
	// Vertical:   B(8,5) W(8,6) W(8,7) — needs (8,9)  (shared anchor)
	// Playing (8,9) captures both pairs at once: blackCaptures 0 → 2.
	GameState state;
	state.board.place(5, 9, Player::Black);
	state.board.place(6, 9, Player::White);
	state.board.place(7, 9, Player::White);
	state.board.place(8, 6, Player::Black);
	state.board.place(8, 7, Player::White);
	state.board.place(8, 8, Player::White);
	state.currentPlayer = Player::Black;

	MinimaxEngine engine;
	engine.setDepth(3);
	engine.setTimeLimitMs(2000);

	Move m = engine.findBestMove(state);
	EXPECT_EQ(m.x, 8);
	EXPECT_EQ(m.y, 9) << "Engine must double-capture at (8,9); played (" << m.x << "," << m.y << ")";

	GameState after = state;
	after.applyMove(m);
	EXPECT_EQ(after.blackCaptures, 2) << "Double-capture must yield 2 pairs";
}
