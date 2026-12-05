#include "ai/Heuristic.hpp"

#include "core/GameState.hpp"

#include <gtest/gtest.h>

using namespace gomoku;
using namespace gomoku::ai;

// Place a stone for `player` without advancing currentPlayer.
static void rawPlace(GameState& s, int x, int y, Player p) {
	s.board.place(x, y, p);
}

TEST(Heuristic, EmptyBoardIsZero) {
	GameState state;
	EXPECT_EQ(Heuristic::evaluate(state), 0);
}

TEST(Heuristic, WinnerCurrentPlayerReturnsPositiveWinScore) {
	GameState state;
	state.gameOver = true;
	state.winner = Player::Black;
	state.currentPlayer = Player::Black; // currentPlayer == winner (as set by applyMove)

	EXPECT_EQ(Heuristic::evaluate(state), WIN_SCORE);
}

TEST(Heuristic, LoserCurrentPlayerReturnsNegativeWinScore) {
	GameState state;
	state.gameOver = true;
	state.winner = Player::Black;
	state.currentPlayer = Player::White; // currentPlayer lost

	EXPECT_EQ(Heuristic::evaluate(state), -WIN_SCORE);
}

TEST(Heuristic, OpenFourScoresHighForCurrentPlayer) {
	GameState state;
	// White open four: _ W W W W _, both ends (2,3) and (7,3) are empty.
	for (int i = 3; i <= 6; ++i)
		rawPlace(state, i, 3, Player::White);
	state.currentPlayer = Player::White;

	int score = Heuristic::evaluate(state);
	EXPECT_GE(score, 1'000'000) << "Open four should score at least 1M";
}

TEST(Heuristic, OpponentOpenFourScoresNegativeForCurrentPlayer) {
	GameState state;
	for (int i = 3; i <= 6; ++i)
		rawPlace(state, i, 3, Player::White);
	state.currentPlayer = Player::Black; // Black's turn, White has open four

	int score = Heuristic::evaluate(state);
	EXPECT_LT(score, 0) << "Open four for opponent should be negative";
}

TEST(Heuristic, FiveInARowScoresWinLevel) {
	GameState state;
	for (int i = 0; i < 5; ++i)
		rawPlace(state, i, 0, Player::Black);
	state.currentPlayer = Player::Black;

	// No gameOver set (raw placement) — heuristic returns WIN_SCORE-1 (not WIN_SCORE)
	// to distinguish a non-terminal five-in-a-row from a confirmed terminal win.
	int score = Heuristic::evaluate(state);
	EXPECT_GE(score, WIN_SCORE - 1);
	EXPECT_LT(score, WIN_SCORE);
}

TEST(Heuristic, CapturesIncreaseScore) {
	GameState base;
	base.currentPlayer = Player::Black;

	GameState withCaptures = base;
	withCaptures.blackCaptures = 3;

	EXPECT_GT(Heuristic::evaluate(withCaptures), Heuristic::evaluate(base));
}

TEST(Heuristic, FourCapturesScoresMuchHigherThanThree) {
	GameState state3, state4;
	state3.currentPlayer = state4.currentPlayer = Player::Black;
	state3.blackCaptures = 3;
	state4.blackCaptures = 4;

	EXPECT_GT(Heuristic::evaluate(state4), Heuristic::evaluate(state3));
	// The jump from 3→4 should be large (one capture away from winning).
	EXPECT_GE(Heuristic::evaluate(state4) - Heuristic::evaluate(state3), 100'000);
}

TEST(Heuristic, ExposedPairPenalisedWhenOpponentCanCapture) {
	// Build: B W W .  along row y=5 (opponent=Black, player=White)
	// White has a vulnerable pair at (5,5)-(6,5) flanked by Black at (4,5).
	GameState state;
	state.currentPlayer = Player::White;
	rawPlace(state, 4, 5, Player::Black); // opponent flank
	rawPlace(state, 5, 5, Player::White); // pair start
	rawPlace(state, 6, 5, Player::White); // pair end
	// (7,5) is empty — opponent can play there to capture

	// Mirror: White as current player also has an exposed pair → White's score
	// should be lower than if no vulnerable pair existed.
	GameState safe;
	safe.currentPlayer = Player::White;
	// Only place the pair, no flanking opponent stone — not capturable.
	rawPlace(safe, 5, 5, Player::White);
	rawPlace(safe, 6, 5, Player::White);

	EXPECT_LT(Heuristic::evaluate(state), Heuristic::evaluate(safe))
	    << "Exposed pair (flanked on one side) should penalise the score";
}

TEST(Heuristic, CaptureScoreEscalatesExponentially) {
	// 1 pair < 2 pairs < 3 pairs: gaps should grow, not stay flat.
	GameState s1, s2, s3;
	s1.currentPlayer = s2.currentPlayer = s3.currentPlayer = Player::Black;
	s1.blackCaptures = 1;
	s2.blackCaptures = 2;
	s3.blackCaptures = 3;

	int gap12 = Heuristic::evaluate(s2) - Heuristic::evaluate(s1);
	int gap23 = Heuristic::evaluate(s3) - Heuristic::evaluate(s2);
	EXPECT_GT(gap23, gap12) << "Gap from 2→3 pairs should exceed gap from 1→2";
}

TEST(Heuristic, AntiSymmetry) {
	// If Black has an open three and we flip colours, the score from each
	// player's own perspective should be identical.
	GameState black3;
	rawPlace(black3, 5, 5, Player::Black);
	rawPlace(black3, 5, 6, Player::Black);
	rawPlace(black3, 5, 7, Player::Black);
	black3.currentPlayer = Player::Black;

	GameState white3;
	rawPlace(white3, 5, 5, Player::White);
	rawPlace(white3, 5, 6, Player::White);
	rawPlace(white3, 5, 7, Player::White);
	white3.currentPlayer = Player::White;

	EXPECT_EQ(Heuristic::evaluate(black3), Heuristic::evaluate(white3));
}

// ---------------------------------------------------------------------------
// potentialSize check: dead runs must score 0
// ---------------------------------------------------------------------------

// W B B B . W — potentialSize = 0+3+1 = 4 < 5 → must score 0.
// Before the fix, this returned closed3 = 4000.
TEST(Heuristic, DeadRunDoesNotScore) {
	GameState state;
	state.currentPlayer = Player::Black;
	rawPlace(state, 2, 5, Player::White); // left blocker
	rawPlace(state, 3, 5, Player::Black);
	rawPlace(state, 4, 5, Player::Black);
	rawPlace(state, 5, 5, Player::Black);
	// (6,5) empty
	rawPlace(state, 7, 5, Player::White); // right blocker
	// Only one empty cell between the run and the right White → can never reach 5.
	EXPECT_EQ(Heuristic::evaluate(state), 0) << "Dead run (W BBB.W) must score 0";
}

// ---------------------------------------------------------------------------
// Gap pattern support
// ---------------------------------------------------------------------------

// _ B B _ B _ (open on both sides, 3 stones with one gap) → should score ≥ open3.
TEST(Heuristic, GapThreeOpenScores) {
	GameState state;
	state.currentPlayer = Player::Black;
	// Row y=9: columns 4=empty, 5=B, 6=B, 7=empty(gap), 8=B, 9=empty
	rawPlace(state, 5, 9, Player::Black);
	rawPlace(state, 6, 9, Player::Black);
	rawPlace(state, 8, 9, Player::Black);
	// Both ends open: col 4 and col 9 are empty.
	int score = Heuristic::evaluate(state);
	EXPECT_GE(score, kDefaultWeights.open3)
	    << "Open gap-three (_ BB_B _) should score at least open3";
}

// B B _ B _ (blocked on left by board edge / run starts at col 0, gap at col 2)
// open on right only → closed3 range.
TEST(Heuristic, GapThreeClosedScores) {
	GameState state;
	state.currentPlayer = Player::Black;
	// Row y=2: col 0=B, 1=B, 2=empty(gap), 3=B, 4=empty (right open)
	rawPlace(state, 0, 2, Player::Black);
	rawPlace(state, 1, 2, Player::Black);
	rawPlace(state, 3, 2, Player::Black);
	// Left end: col 0 is the board edge → not open.  Right end: col 4 is empty → open.
	int score = Heuristic::evaluate(state);
	EXPECT_GT(score, 0) << "Closed gap-three (BB_B_) should score > 0";
	EXPECT_LT(score, kDefaultWeights.open3) << "Closed gap-three should score < open3";
}

// B _ _ B: two separate 1-stone runs with a double gap.
// Neither run alone has potentialSize ≥ 5 (leadEmpty=0/1, size=1, trailEmpty=1/0).
// Should NOT trigger gap logic (only one gap allowed).
TEST(Heuristic, TwoGapRunDoesNotTriggerGap) {
	GameState state;
	state.currentPlayer = Player::Black;
	// Isolated pair separated by 2 empties: B(3,3) _ _ B(6,3)
	rawPlace(state, 3, 3, Player::Black);
	rawPlace(state, 6, 3, Player::Black);
	// With no surrounding empties these two 1-stone runs can't form 5 → each scores 0.
	// (potentialSize for B at col3: lead=0, size=1, trail=2 → 3; for B at col6: lead=2, size=1, trail=0 → 3)
	EXPECT_EQ(Heuristic::evaluate(state), 0)
	    << "Double-gap B _ _ B should score 0 (each run potentialSize < 5)";
}

TEST(Heuristic, LongerRunScoresHigherThanShorter) {
	// An open four should outscore an open three.
	GameState three, four;
	three.currentPlayer = four.currentPlayer = Player::Black;

	rawPlace(three, 3, 3, Player::Black);
	rawPlace(three, 4, 3, Player::Black);
	rawPlace(three, 5, 3, Player::Black);

	rawPlace(four, 3, 3, Player::Black);
	rawPlace(four, 4, 3, Player::Black);
	rawPlace(four, 5, 3, Player::Black);
	rawPlace(four, 6, 3, Player::Black);

	EXPECT_GT(Heuristic::evaluate(four), Heuristic::evaluate(three));
}
