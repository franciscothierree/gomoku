#include "core/GameState.hpp"

#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

using namespace gomoku;

// ===========================================================================
// boardFromString — build a GameState from a compact ASCII diagram.
//
// Format: a sequence of rows separated by '\n'.  Each row is 19 characters:
//   '.' — empty
//   'B' — Black stone
//   'W' — White stone
//   ' ' — ignored (may appear as padding between columns for readability)
//
// Rows are in top-to-bottom order (row 0 = y=0).
// Columns left-to-right (col 0 = x=0).
//
// currentPlayer is inferred from stone counts:
//   #Black == #White → Black's turn (Black goes first)
//   #Black >  #White → White's turn
//
// Optional second argument: explicit capture counts "B=<n> W=<n>",
// set on the returned state before returning.
//
// Example — Black about to complete a horizontal five at (4,0):
//
//   auto gs = boardFromString(
//       "BBBB.............\n"   // row y=0: Black at x=0..3
//       ".................\n"
//       ...
//   );
// ===========================================================================

// forcePlayer: if not None, overrides the inferred current player.
GameState boardFromString(std::string_view diagram,
                          int blackCaptures = 0,
                          int whiteCaptures = 0,
                          Player forcePlayer = Player::None) {
	GameState gs;
	int y = 0;
	int x = 0;
	for (char ch : diagram) {
		if (ch == '\n') {
			++y;
			x = 0;
			continue;
		}
		if (ch == ' ') {
			continue;
		}
		if (x >= BOARD_SIZE || y >= BOARD_SIZE) {
			++x;
			continue;
		}
		if (ch == 'B')
			gs.board.place(x, y, Player::Black);
		else if (ch == 'W')
			gs.board.place(x, y, Player::White);
		++x;
	}
	int nb = gs.board.count(Player::Black);
	int nw = gs.board.count(Player::White);
	gs.currentPlayer =
	    (forcePlayer != Player::None) ? forcePlayer : (nb == nw ? Player::Black : Player::White);
	gs.blackCaptures = blackCaptures;
	gs.whiteCaptures = whiteCaptures;
	return gs;
}

// Helpers

class GameStateTest : public ::testing::Test {
  protected:
	GameState gs{};

	void place(int x, int y) { gs.applyMove({x, y}); }
};

// Initial state

TEST_F(GameStateTest, InitialCurrentPlayerIsBlack) {
	EXPECT_EQ(gs.currentPlayer, Player::Black);
}

TEST_F(GameStateTest, InitialNoCapturesNoWin) {
	EXPECT_EQ(gs.blackCaptures, 0);
	EXPECT_EQ(gs.whiteCaptures, 0);
	EXPECT_FALSE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::None);
}

// Turn alternation

TEST_F(GameStateTest, TurnsAlternate) {
	place(0, 0); // Black
	EXPECT_EQ(gs.currentPlayer, Player::White);
	place(1, 0); // White
	EXPECT_EQ(gs.currentPlayer, Player::Black);
}

TEST_F(GameStateTest, MoveHistoryGrows) {
	place(0, 0);
	place(1, 0);
	ASSERT_EQ(gs.moveHistory.size(), 2u);
	EXPECT_EQ(gs.moveHistory[0], (Move{0, 0}));
	EXPECT_EQ(gs.moveHistory[1], (Move{1, 0}));
}

// Capture mechanics

// Pattern: B W W B → placing the second B at x=3 captures W W at x=1,2.
TEST_F(GameStateTest, CaptureHorizontal) {
	gs.board.place(1, 0, Player::White);
	gs.board.place(2, 0, Player::White);
	gs.board.place(0, 0, Player::Black); // first Black anchor

	// Now Black places at 3,0 to complete B W W B
	auto captured = gs.applyMove({3, 0});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_EQ((gs.board(1, 0)), Player::None);
	EXPECT_EQ((gs.board(2, 0)), Player::None);
}

TEST_F(GameStateTest, NoCaptureIfNotPair) {
	// Only one opponent stone between two: B W B → no capture
	gs.board.place(1, 0, Player::White);
	gs.board.place(2, 0, Player::Black); // second Black

	auto captured = gs.applyMove({0, 0}); // places Black at 0,0
	EXPECT_EQ(captured.size(), 0u);
	EXPECT_EQ(gs.blackCaptures, 0);
}

TEST_F(GameStateTest, CaptureIncrementsCount) {
	// Place two separate B W W B captures
	for (int i = 0; i < 2; ++i) {
		int base = i * 5;
		gs.board.place(base + 1, i, Player::White);
		gs.board.place(base + 2, i, Player::White);
		gs.board.place(base + 0, i, Player::Black); // anchor
		gs.applyMove({base + 3, i});                // completing stone (Black)
		// After Black's move White plays somewhere innocuous
		if (!gs.gameOver)
			gs.applyMove({0, 10 + i}); // White plays off to side
	}
	EXPECT_EQ(gs.blackCaptures, 2);
}

// Win by alignment

TEST_F(GameStateTest, WinByFiveHorizontal) {
	// Black at (0,0)..(3,0) already placed; Black places at (4,0) for five.
	for (int x = 0; x < 4; ++x)
		gs.board.place(x, 0, Player::Black);

	gs.applyMove({4, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, WinByFiveVertical) {
	for (int y = 0; y < 4; ++y)
		gs.board.place(0, y, Player::Black);

	gs.applyMove({0, 4});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, WinByFiveDiagonal) {
	// Diagonal \: (5,5)(6,6)(7,7)(8,8), place at (9,9).
	for (int i = 5; i <= 8; ++i)
		gs.board.place(i, i, Player::Black);

	gs.applyMove({9, 9});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, WinByFiveAntiDiagonal) {
	// Anti-diagonal /: (5,9)(6,8)(7,7)(8,6), place at (9,5).
	gs.board.place(5, 9, Player::Black);
	gs.board.place(6, 8, Player::Black);
	gs.board.place(7, 7, Player::Black);
	gs.board.place(8, 6, Player::Black);

	gs.applyMove({9, 5});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, DiagonalFiveNotBlockedByEndgameCheck) {
	// Diagonal 5-in-a-row with no capturable pairs anywhere → must win immediately.
	// Board is otherwise empty (no adjacent opponent stones that could flank).
	for (int i = 0; i < 4; ++i)
		gs.board.place(i, i, Player::Black);

	gs.applyMove({4, 4}); // completes (0,0)..(4,4) diagonal
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, SixInARowAlsoWins) {
	for (int x = 0; x < 5; ++x)
		gs.board.place(x, 0, Player::Black);

	gs.applyMove({5, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
}

TEST_F(GameStateTest, FourInARowDoesNotWin) {
	for (int x = 0; x < 3; ++x)
		gs.board.place(x, 0, Player::Black);

	gs.applyMove({3, 0});
	EXPECT_FALSE(gs.gameOver);
}

// Win by captures

TEST_F(GameStateTest, WinByFivePairs) {
	// Give Black 4 pairs manually, then trigger a fifth via applyMove.
	gs.blackCaptures = 4;
	// Set up one more capture: B W W . (Black will place at x=3)
	gs.board.place(1, 0, Player::White);
	gs.board.place(2, 0, Player::White);
	gs.board.place(0, 0, Player::Black); // anchor

	gs.applyMove({3, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

// isLegal — basic checks

TEST_F(GameStateTest, IsLegalEmptyInBounds) {
	EXPECT_TRUE(gs.isLegal({9, 9}));
}

TEST_F(GameStateTest, IsLegalFalseWhenOccupied) {
	gs.board.place(9, 9, Player::Black);
	EXPECT_FALSE(gs.isLegal({9, 9}));
}

TEST_F(GameStateTest, IsLegalFalseOutOfBounds) {
	EXPECT_FALSE(gs.isLegal({-1, 0}));
	EXPECT_FALSE(gs.isLegal({19, 0}));
}

TEST_F(GameStateTest, IsLegalFalseWhenGameOver) {
	gs.gameOver = true;
	EXPECT_FALSE(gs.isLegal({0, 0}));
}

// ===========================================================================
// Double-three rule
// ===========================================================================

// Contiguous double-three

// Placing at (5,5) creates:
//   Horizontal three: (4,5)-(5,5)-(6,5), ends (3,5) and (7,5) open.
//   Vertical three:   (5,4)-(5,5)-(5,6), ends (5,3) and (5,7) open.
// Both qualify as free-threes → double-three → ILLEGAL.
TEST_F(GameStateTest, DoubleThreeHorizVertIllegal) {
	gs.board.place(4, 5, Player::Black);
	gs.board.place(6, 5, Player::Black);
	gs.board.place(5, 4, Player::Black);
	gs.board.place(5, 6, Player::Black);

	EXPECT_FALSE(gs.isLegal({5, 5}));
}

// Same setup, but opponent stone at (5,3) blocks the upper end of the
// vertical free-three → vertical no longer qualifies → only 1 free-three → LEGAL.
TEST_F(GameStateTest, SingleFreeThreeOpponentBlocksOneLegal) {
	gs.board.place(4, 5, Player::Black);
	gs.board.place(6, 5, Player::Black);
	gs.board.place(5, 4, Player::Black);
	gs.board.place(5, 6, Player::Black);
	gs.board.place(5, 3, Player::White); // blocks top of vertical free-three

	EXPECT_TRUE(gs.isLegal({5, 5}));
}

// Opponent stone blocks the bottom end instead.
TEST_F(GameStateTest, SingleFreeThreeBottomBlockedLegal) {
	gs.board.place(4, 5, Player::Black);
	gs.board.place(6, 5, Player::Black);
	gs.board.place(5, 4, Player::Black);
	gs.board.place(5, 6, Player::Black);
	gs.board.place(5, 7, Player::White); // blocks bottom of vertical free-three

	EXPECT_TRUE(gs.isLegal({5, 5}));
}

// OOB blocks free-three ends

// At (1,0): horizontal _ B B B _ is fine (open on both ends).
// Vertical (1,0)-(1,1)-(1,2) has OOB above (1,-1) → top end blocked → not free-three.
// → only 1 free-three → LEGAL.
TEST_F(GameStateTest, OOBBlocksVerticalFreeThreeAtTopRow) {
	gs.board.place(2, 0, Player::Black);
	gs.board.place(3, 0, Player::Black);
	gs.board.place(1, 1, Player::Black);
	gs.board.place(1, 2, Player::Black);
	// (1,0) horizontal: (1,0)-(2,0)-(3,0) with (0,0) empty and (4,0) empty → free-three.
	// (1,0) vertical:   (1,0)-(1,1)-(1,2) with OOB at (1,-1) → blocked, not free-three.
	EXPECT_TRUE(gs.isLegal({1, 0}));
}

// At (0,0): OOB on left blocks horizontal; OOB above blocks vertical.
// → 0 free-threes → LEGAL.
TEST_F(GameStateTest, OOBBlocksBothDirectionsAtCorner) {
	gs.board.place(1, 0, Player::Black);
	gs.board.place(2, 0, Player::Black);
	gs.board.place(0, 1, Player::Black);
	gs.board.place(0, 2, Player::Black);

	EXPECT_TRUE(gs.isLegal({0, 0}));
}

// Split free-three double-three

// Horizontal split free-three: _ B B _ B _ (B at x=1,2 and place at x=4).
// Vertical contiguous free-three: (4,3)-(4,4)-(4,5) with open ends.
// → double-three → ILLEGAL.
TEST_F(GameStateTest, SplitAndContiguousDoubleThreeIllegal) {
	gs.board.place(1, 5, Player::Black); // horizontal partner
	gs.board.place(2, 5, Player::Black); // horizontal partner
	gs.board.place(4, 3, Player::Black); // vertical partner
	gs.board.place(4, 4, Player::Black); // vertical partner
	// Place at (4,5):
	//   Horizontal window (0=_, 1=B, 2=B, 3=_, 4=B, 5=_) → free-three (split).
	//   Vertical window   (_, B(4,3), B(4,4), B(4,5), _, _) start=1 → free-three.
	EXPECT_FALSE(gs.isLegal({4, 5}));
}

// Horizontal split free-three only, vertical blocked by player's own stones
// forming a four (not a free-three) → 1 free-three → LEGAL.
TEST_F(GameStateTest, FourInRowPlusOneFreeThreeLegal) {
	// Horizontal: _ _ B B _ B _ → split free-three (B at 3,5; 4,5; 6,5; place at 5,5)
	// Wait, let's use a clean four scenario.
	// Horizontal four: (2,5)(3,5)(4,5) + place at (5,5) = 4 in a row (not a free-three).
	// Vertical free-three: (5,3)(5,4) + place at (5,5) with (5,2) and (5,6) empty.
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	gs.board.place(4, 5, Player::Black);
	gs.board.place(5, 3, Player::Black);
	gs.board.place(5, 4, Player::Black);
	// Place at (5,5):
	//   Horizontal: (2,5)(3,5)(4,5)(5,5) = 4-in-a-row → NOT a free-three (inner has 4 stones).
	//   Vertical:   (5,3)(5,4)(5,5) with (5,2) and (5,6) empty → free-three.
	EXPECT_TRUE(gs.isLegal({5, 5}));
}

// Diagonal double-three

// Diagonal (\) and anti-diagonal (/) double-three.
TEST_F(GameStateTest, DoubleThreDiagonalAndAntiDiagonalIllegal) {
	// SE diagonal (\): existing (4,4) and (6,6), place at (5,5).
	// Ends (3,3) and (7,7) are empty → free-three.
	gs.board.place(4, 4, Player::Black);
	gs.board.place(6, 6, Player::Black);
	// NE diagonal (/): existing (4,6) and (6,4), place at (5,5).
	// Ends (3,7) and (7,3) are empty → free-three.
	gs.board.place(4, 6, Player::Black);
	gs.board.place(6, 4, Player::Black);

	EXPECT_FALSE(gs.isLegal({5, 5}));
}

// White's double-three

TEST_F(GameStateTest, DoubleThreeWhiteIllegal) {
	gs.currentPlayer = Player::White;
	gs.board.place(4, 5, Player::White);
	gs.board.place(6, 5, Player::White);
	gs.board.place(5, 4, Player::White);
	gs.board.place(5, 6, Player::White);

	EXPECT_FALSE(gs.isLegal({5, 5}));
}

// Capture exception: double-three is legal when the move also captures

// Place at (5,5): creates horizontal+vertical double-three,
// but also captures White pair diagonally → capture exception → LEGAL.
TEST_F(GameStateTest, DoubleThreeCaptureExceptionLegal) {
	// Double-three setup (same as DoubleThreeHorizVertIllegal).
	gs.board.place(4, 5, Player::Black);
	gs.board.place(6, 5, Player::Black);
	gs.board.place(5, 4, Player::Black);
	gs.board.place(5, 6, Player::Black);

	// Capture setup in diagonal (1,1): White at (6,6)(7,7), Black anchor at (8,8).
	// Placing Black at (5,5) → pattern B(5,5) W(6,6) W(7,7) B(8,8) → captures!
	gs.board.place(6, 6, Player::White);
	gs.board.place(7, 7, Player::White);
	gs.board.place(8, 8, Player::Black);

	EXPECT_TRUE(gs.isLegal({5, 5}));
}

// Same-direction double-three: placed stone between two groups of two on the same axis.
// Board (row 9, 0-indexed cols):
//   col:  1 2 3 4 5 6 7 8 9
//         _ B B _ X _ B B _
// B at cols 2,3 (left group) and 7,8 (right group); X placed at col 5.
// Col 6 is empty — open right-end of free-three 1 AND the gap in free-three 2.
//
// Free-three 1 (key -3..0): outer=(col1,col6) both empty; stones at cols 2,3,5.
// Free-three 2 (key 0..+3): outer=(col4,col9) both empty; stones at cols 5,7,8.
// Different keys → 2 distinct horizontal free-threes → ILLEGAL.
TEST_F(GameStateTest, SameDirectionDoubleThreeIllegal) {
	gs.board.place(2, 9, Player::Black);
	gs.board.place(3, 9, Player::Black);
	gs.board.place(7, 9, Player::Black); // right group at cols 7,8 so col 6 stays empty
	gs.board.place(8, 9, Player::Black);
	// cols 1, 4, 6, 9 are empty on a fresh board — all outer ends open.
	EXPECT_FALSE(gs.isLegal({5, 9}));
}

// With the outer end of the left group blocked the count drops to 1 → legal.
TEST_F(GameStateTest, SameDirectionOneGroupBlockedLegal) {
	gs.board.place(2, 9, Player::Black);
	gs.board.place(3, 9, Player::Black);
	gs.board.place(7, 9, Player::Black);
	gs.board.place(8, 9, Player::Black);
	gs.board.place(1, 9, Player::White); // blocks col 1 → left free-three no longer open
	EXPECT_TRUE(gs.isLegal({5, 9}));
}

// applyMove respects double-three (isLegal gate)

// The double-three check is in isLegal; applyMove itself does not re-validate.
// Verify that a legal double-three-free move is applied normally.
TEST_F(GameStateTest, LegalMoveApplied) {
	gs.board.place(4, 5, Player::Black);
	gs.board.place(6, 5, Player::Black);
	// One free-three (horizontal), no second → legal.
	gs.applyMove({5, 5});
	EXPECT_EQ((gs.board(5, 5)), Player::Black);
	EXPECT_EQ(gs.currentPlayer, Player::White);
}

// ===========================================================================
// Endgame capture rule
// ===========================================================================

// Check 1: alignment can be broken by a capture → game continues

// Black aligns 5 at row 5 (x=0..4).
// Black also has a stone at (5,4).  White has (6,3).
// White can place at (3,6) to capture (4,5)+(5,4) diagonally,
// removing (4,5) from the alignment → alignment is defeasible.
TEST_F(GameStateTest, EndgameCheck1AlignmentDefeasibleGameContinues) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	gs.board.place(5, 4, Player::Black); // forms diagonal pair with (4,5)
	gs.board.place(6, 3, Player::White); // White anchor for diagonal capture

	gs.applyMove({4, 5}); // Black completes 5-in-a-row

	EXPECT_FALSE(gs.gameOver);
}

// Deferred win is enforced if the opponent does NOT capture on their turn.
TEST_F(GameStateTest, EndgameCheck1DeferredWinIfOpponentDoesNotCapture) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	gs.board.place(5, 4, Player::Black); // forms diagonal pair with (4,5)
	gs.board.place(6, 3, Player::White); // White anchor: White CAN capture at (3,6)

	gs.applyMove({4, 5}); // Black completes 5-in-a-row; deferred (White can capture)
	ASSERT_FALSE(gs.gameOver);
	ASSERT_EQ(gs.currentPlayer, Player::White);

	gs.applyMove({10, 10}); // White moves elsewhere — does NOT capture

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

// Same alignment, but no adjacent capturable pair → Black wins.
TEST_F(GameStateTest, EndgameCheck1NoCapturePossibleAlignmentWins) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	// No Black stones outside the alignment adjacent to White anchors.

	gs.applyMove({4, 5});

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

// White anchor is NOT adjacent to any alignment stone → check 1 does not fire.
TEST_F(GameStateTest, EndgameCheck1WhiteAnchorFarAwayAlignmentWins) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	// White far from alignment; (5,4) Black stone but no White anchor adjacent.
	gs.board.place(5, 4, Player::Black);
	gs.board.place(15, 15, Player::White); // far away, cannot capture alignment pair

	gs.applyMove({4, 5});

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

// Check 2: aligning player at 4 losses + opponent can capture → opponent wins

// Black aligns 5.  whiteCaptures == 4.
// Black has a vulnerable pair at (7,7)+(8,7); White at (9,7); (6,7) empty.
// White can place at (6,7) to capture → White wins with 5 pairs.
TEST_F(GameStateTest, EndgameCheck2OpponentCompletesFifthCaptureWins) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);

	gs.board.place(7, 7, Player::Black); // vulnerable Black pair
	gs.board.place(8, 7, Player::Black);
	gs.board.place(9, 7, Player::White); // White anchor (East of pair)
	// (6,7) is empty — White can place there to complete B W W B… wait,
	// capture pattern is W B B W: White(6,7) B(7,7) B(8,7) White(9,7). ✓

	gs.whiteCaptures = 4;

	gs.applyMove({4, 5}); // Black completes 5-in-a-row

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::White);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

// whiteCaptures == 4, but White has no valid capture → Black wins by alignment.
TEST_F(GameStateTest, EndgameCheck2NoCaptureAvailableAlignmentWins) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);
	// No Black pair + White anchor setup.

	gs.whiteCaptures = 4;

	gs.applyMove({4, 5});

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

// whiteCaptures == 3 (not 4): check 2 must NOT fire → Black wins alignment.
TEST_F(GameStateTest, EndgameCheck2OnlyTriggersAtFourCaptures) {
	gs.board.place(0, 5, Player::Black);
	gs.board.place(1, 5, Player::Black);
	gs.board.place(2, 5, Player::Black);
	gs.board.place(3, 5, Player::Black);

	gs.board.place(7, 7, Player::Black);
	gs.board.place(8, 7, Player::Black);
	gs.board.place(9, 7, Player::White);

	gs.whiteCaptures = 3; // not enough to trigger check 2

	gs.applyMove({4, 5});

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

// Check 2 for White's alignment: Black has 4 captures, Black can capture White pair.
TEST_F(GameStateTest, EndgameCheck2WorksForWhiteAlignment) {
	// White aligns 5 at y=10, x=0..3. Black has 4 captures.
	// White's turn: set currentPlayer to White.
	gs.currentPlayer = Player::White;

	gs.board.place(0, 10, Player::White);
	gs.board.place(1, 10, Player::White);
	gs.board.place(2, 10, Player::White);
	gs.board.place(3, 10, Player::White);

	gs.board.place(7, 7, Player::White); // vulnerable White pair
	gs.board.place(8, 7, Player::White);
	gs.board.place(9, 7, Player::Black); // Black anchor
	// Black can place at (6,7) to capture (7,7)+(8,7).

	gs.blackCaptures = 4;

	gs.applyMove({4, 10}); // White completes 5-in-a-row

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

// Regression: normal 5-in-a-row win still works with new checks in place

TEST_F(GameStateTest, NormalAlignmentWinUnaffected) {
	gs.board.place(0, 0, Player::Black);
	gs.board.place(1, 0, Player::Black);
	gs.board.place(2, 0, Player::Black);
	gs.board.place(3, 0, Player::Black);
	gs.applyMove({4, 0});

	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST_F(GameStateTest, NormalCaptureWinUnaffected) {
	gs.blackCaptures = 4;
	gs.board.place(1, 0, Player::White);
	gs.board.place(2, 0, Player::White);
	gs.board.place(0, 0, Player::Black);
	gs.applyMove({3, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

// ===========================================================================
// boardFromString — helper verification + string-based rule tests
// ===========================================================================

TEST(BoardFromString, ParsesBlackAndWhite) {
	auto gs = boardFromString("BW.................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	EXPECT_EQ((gs.board(0, 0)), Player::Black);
	EXPECT_EQ((gs.board(1, 0)), Player::White);
	EXPECT_EQ((gs.board(2, 0)), Player::None);
}

TEST(BoardFromString, InfersCurrentPlayerBlackWhenEqual) {
	// 1 Black, 1 White → equal → Black's turn
	auto gs = boardFromString("BW.................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	EXPECT_EQ(gs.currentPlayer, Player::Black);
}

TEST(BoardFromString, InfersCurrentPlayerWhiteWhenBlackAhead) {
	// 2 Black, 1 White → Black ahead → White's turn
	auto gs = boardFromString("BBW................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	EXPECT_EQ(gs.currentPlayer, Player::White);
}

TEST(BoardFromString, CaptureCountsPassedThrough) {
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          3,
	                          2);
	EXPECT_EQ(gs.blackCaptures, 3);
	EXPECT_EQ(gs.whiteCaptures, 2);
}

// ===========================================================================
// Capture mechanics — all four directions
// ===========================================================================

TEST(CaptureDirections, CaptureVertical) {
	// Column 0: B(0,0) W(0,1) W(0,2) . → Black places at (0,3)
	auto gs = boardFromString("B..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({0, 3});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_EQ((gs.board(0, 1)), Player::None);
	EXPECT_EQ((gs.board(0, 2)), Player::None);
}

TEST(CaptureDirections, CaptureDiagonal) {
	// Diagonal \: B(0,0) W(1,1) W(2,2) → Black places at (3,3)
	auto gs = boardFromString("B..................\n"
	                          ".W.................\n"
	                          "..W................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({3, 3});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_EQ((gs.board(1, 1)), Player::None);
	EXPECT_EQ((gs.board(2, 2)), Player::None);
}

TEST(CaptureDirections, CaptureAntiDiagonal) {
	// Anti-diagonal /: B(3,0) W(2,1) W(1,2) → Black places at (0,3)
	auto gs = boardFromString("...B...............\n"
	                          "..W................\n"
	                          ".W.................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({0, 3});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_EQ((gs.board(2, 1)), Player::None);
	EXPECT_EQ((gs.board(1, 2)), Player::None);
}

TEST(CaptureDirections, NoCaptureSingleOpponent) {
	// B W B — only 1 opponent stone, no capture
	auto gs = boardFromString("BW.................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	// Black places at (2,0): B W B — only 1 White between them
	auto captured = gs.applyMove({2, 0});
	EXPECT_EQ(captured.size(), 0u);
	EXPECT_EQ(gs.blackCaptures, 0);
}

TEST(CaptureDirections, NoCaptureTriple) {
	// B W W W B — 3 opponents between flanks, not a pair → no capture
	auto gs = boardFromString("B..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	auto captured = gs.applyMove({0, 4});
	EXPECT_EQ(captured.size(), 0u);
	EXPECT_EQ(gs.blackCaptures, 0);
}

TEST(CaptureDirections, MultipleCaptureSameMove) {
	// Placing Black at (4,5) captures two pairs simultaneously:
	//   Horizontal: B(1,5) W(2,5) W(3,5) B(4,5) → remove W(2,5) W(3,5)
	//   Vertical:   B(4,2) W(4,3) W(4,4) B(4,5) → remove W(4,3) W(4,4)
	auto gs = boardFromString(
	    "...................\n"
	    "...................\n"
	    "....B..............\n" // y=2: B at (4,2)
	    "....W..............\n" // y=3: W at (4,3)
	    "....W..............\n" // y=4: W at (4,4)
	    ".B.WW..............\n" // y=5: B at (1,5), W at (3,5), W... wait need W at (2,5)
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n"
	    "...................\n",
	    0,
	    0,
	    Player::Black);
	// Fix row y=5 by placing directly:
	gs.board.place(2, 5, Player::White);
	auto captured = gs.applyMove({4, 5});
	EXPECT_EQ(captured.size(), 4u); // 2 horizontal + 2 vertical
	EXPECT_EQ(gs.blackCaptures, 2);
}

// ===========================================================================
// Capture — edge cases from the spec
// ===========================================================================

// "Moving into a capturable position is legal" (spec).
// Placing B at (1,0) creates W B B W — B(1,0) B(2,0) flanked by W(0,0) W(3,0).
// That B is capturable next turn, but the PLACEMENT itself must be legal.
TEST(CaptureRules, MovingIntoCapturePositionIsLegal) {
	auto gs = boardFromString("W..W...............\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.board.place(2, 0, Player::Black); // B anchor already there
	// (1,0) empty; placing B creates W B B W → capturable next turn
	EXPECT_TRUE(gs.isLegal({1, 0}));
	// Verify the placement goes through without capture happening now
	auto captured = gs.applyMove({1, 0});
	EXPECT_EQ(captured.size(), 0u); // no capture at placement time
	EXPECT_EQ(gs.blackCaptures, 0);
}

// Capture at the left board edge: W W B ... Black places at x=0, y=0
// Pattern: .(0,0) W(1,0) W(2,0) B(3,0) → place B at (0,0)
TEST(CaptureRules, CaptureAtLeftEdge) {
	auto gs = boardFromString("...B...............\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.board.place(1, 0, Player::White);
	gs.board.place(2, 0, Player::White);
	auto captured = gs.applyMove({0, 0});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_TRUE(gs.board.isEmpty(1, 0));
	EXPECT_TRUE(gs.board.isEmpty(2, 0));
}

// Capture at the right board edge: B W W . → place B at x=18
TEST(CaptureRules, CaptureAtRightEdge) {
	auto gs =
	    boardFromString("B.................W\n" // B at x=0, W at x=18... no, need pattern B W W .
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n",
	                    0,
	                    0,
	                    Player::Black);
	// row y=0: B(15,0) W(16,0) W(17,0) .(18,0) → place B at (18,0)
	gs.board.place(15, 0, Player::Black);
	gs.board.place(16, 0, Player::White);
	gs.board.place(17, 0, Player::White);
	gs.currentPlayer = Player::Black;
	auto captured = gs.applyMove({18, 0});
	EXPECT_EQ(captured.size(), 2u);
	EXPECT_EQ(gs.blackCaptures, 1);
	EXPECT_TRUE(gs.board.isEmpty(16, 0));
	EXPECT_TRUE(gs.board.isEmpty(17, 0));
}

// Captured intersections become empty and can be played again.
TEST(CaptureRules, CapturedCellIsPlayableAgain) {
	auto gs = boardFromString("B..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({0, 3}); // Black captures W(0,1) and W(0,2)
	ASSERT_TRUE(gs.board.isEmpty(0, 1));
	ASSERT_TRUE(gs.board.isEmpty(0, 2));
	// White's turn — White can now play at the previously captured cell
	EXPECT_TRUE(gs.isLegal({0, 1}));
	EXPECT_TRUE(gs.isLegal({0, 2}));
}

// Each capture = 1 pair = 2 stones; count increments by 1 per pair, not per stone.
TEST(CaptureRules, CountIncrementsByPairNotByStone) {
	GameState gs;
	// Set up 3 captures: each is B W W B triggering once
	for (int row = 0; row < 3; ++row) {
		gs.board.place(0, row, Player::Black);
		gs.board.place(1, row, Player::White);
		gs.board.place(2, row, Player::White);
		// Black places at (3, row) to capture
		gs.currentPlayer = Player::Black;
		gs.applyMove({3, row});
		if (!gs.gameOver)
			gs.applyMove({9, row}); // White plays away
	}
	EXPECT_EQ(gs.blackCaptures, 3); // 3 pairs, not 6 stones
}

// White can win by capturing 5 pairs.
TEST(CaptureRules, WhiteWinsByFivePairs) {
	auto gs =
	    boardFromString("...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    ".BBW...............\n" // y=9: B(1,9)B(2,9)W(3,9) → White places at (0,9)
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n"
	                    "...................\n",
	                    0,
	                    4,
	                    Player::White // White already has 4 pairs; this capture wins
	    );
	gs.applyMove({0, 9});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::White);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

// Only a PAIR is captured — three consecutive opponent stones are NOT captured.
TEST(CaptureRules, TripleIsNotCaptured) {
	auto gs = boardFromString("B..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "W..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({0, 4});
	EXPECT_EQ(captured.size(), 0u);
	EXPECT_EQ(gs.blackCaptures, 0);
	// All three White stones still on board
	EXPECT_EQ((gs.board(0, 1)), Player::White);
	EXPECT_EQ((gs.board(0, 2)), Player::White);
	EXPECT_EQ((gs.board(0, 3)), Player::White);
}

// A single opponent stone flanked by two of mine is NOT captured.
TEST(CaptureRules, SingleIsNotCaptured) {
	auto gs = boardFromString("B..................\n"
	                          "W..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({0, 2}); // B(0,0) W(0,1) B(0,2)
	EXPECT_EQ(captured.size(), 0u);
	EXPECT_EQ((gs.board(0, 1)), Player::White); // still there
}

// Two pairs captured simultaneously in the same move: pair count = 2.
TEST(CaptureRules, TwoPairsOneMoveCountsAsTwo) {
	// Horizontal: B(0,5) W(1,5) W(2,5) place B(3,5)
	// Vertical:   B(3,2) W(3,3) W(3,4) place B(3,5)
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...B...............\n"
	                          "...W...............\n"
	                          "...W...............\n"
	                          "BWW................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	auto captured = gs.applyMove({3, 5});
	EXPECT_EQ(captured.size(), 4u); // 4 stones removed
	EXPECT_EQ(gs.blackCaptures, 2); // but 2 pairs counted
}

// ===========================================================================
// Win by alignment — boardFromString versions
// ===========================================================================

TEST(WinAlignment, HorizontalFiveFromString) {
	auto gs = boardFromString("BBBB...............\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({4, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST(WinAlignment, VerticalFiveFromString) {
	auto gs = boardFromString("B..................\n"
	                          "B..................\n"
	                          "B..................\n"
	                          "B..................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({0, 4});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST(WinAlignment, DiagonalFiveFromString) {
	auto gs = boardFromString("B..................\n"
	                          ".B.................\n"
	                          "..B................\n"
	                          "...B...............\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({4, 4});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST(WinAlignment, AntiDiagonalFiveFromString) {
	auto gs = boardFromString("....B..............\n"
	                          "...B...............\n"
	                          "..B................\n"
	                          ".B.................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({0, 4});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST(WinAlignment, SixInRowWins) {
	auto gs = boardFromString("BBBBB..............\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({5, 0});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
}

TEST(WinAlignment, FourDoesNotWin) {
	auto gs = boardFromString("BBB................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({3, 0});
	EXPECT_FALSE(gs.gameOver);
}

// ===========================================================================
// Double-three — boardFromString versions
// ===========================================================================

TEST(DoubleThree, HorizVertDoubleThreeIllegal) {
	// Black to place at (9,9): horizontal (8,9)(9,9)(10,9) + vertical (9,8)(9,9)(9,10)
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".........B.........\n" // y=8: (9,8)
	                          "........B.B........\n" // y=9: (8,9) and (10,9) — place at (9,9)
	                          ".........B.........\n" // y=10: (9,10)
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	EXPECT_FALSE(gs.isLegal({9, 9}));
}

TEST(DoubleThree, CaptureExceptionAllowsDoubleThree) {
	// Same double-three setup but move also captures a White pair → legal
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".........B.........\n"
	                          "........B.B........\n"
	                          ".........B.........\n"
	                          "..........W........\n" // y=11: White at (10,11)
	                          "...........W.......\n" // y=12: White at (11,12)
	                          "............B......\n" // y=13: Black anchor at (12,13)
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	// (9,9) captures W(10,10)?  No. Let's place diagonal capture:
	// Need: Black(9,9) W(10,10) W(11,11) B(12,12) — but (10,11) and (11,12) are not diagonal (1,1)
	// Actually (10,10) is empty in the above. Let me just verify capture setup works.
	// The point is: if wouldCapture returns true, isLegal skips the double-three check.
	// Manually set a proper capture: B(9,9) W(10,10) W(11,11) B(12,12)
	gs.board.place(10, 10, Player::White);
	gs.board.place(11, 11, Player::White);
	gs.board.place(12, 12, Player::Black);
	EXPECT_TRUE(gs.isLegal({9, 9}));
}

TEST(DoubleThree, OpponentBlockMakesLegal) {
	// White stone at (9,7) blocks the top of the vertical free-three → only 1 free-three → legal
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".........W.........\n" // y=7: White blocks vertical top
	                          ".........B.........\n" // y=8
	                          "........B.B........\n" // y=9: place at (9,9)
	                          ".........B.........\n" // y=10
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	EXPECT_TRUE(gs.isLegal({9, 9}));
}

// ===========================================================================
// Endgame capture rule — boardFromString versions
// ===========================================================================

TEST(EndgameCapture, Check1DefeasibleContinues) {
	// Black aligns 5 horizontally y=9 x=5..8, completing at x=9.
	// Black has stone at (10,8); White at (11,7) — White can capture (9,9)+(10,8) diag.
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...........W.......\n" // y=7: White anchor (11,7)
	                          "..........B........\n" // y=8: Black at (10,8)
	                          ".....BBBB..........\n" // y=9: Black x=5..8, place at x=9
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n");
	gs.applyMove({9, 9});
	EXPECT_FALSE(gs.gameOver);
}

TEST(EndgameCapture, Check1NoCapturePossibleWins) {
	// 5-in-a-row, no adjacent capturable pair → immediate win
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".....BBBB..........\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          0,
	                          Player::Black);
	gs.applyMove({9, 9});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Alignment);
}

TEST(EndgameCapture, Check2OpponentWinsWithFifthCapture) {
	// Black aligns 5 at y=5, x=5..8, placing at (9,5).
	// whiteCaptures=4. Black has a vulnerable pair at (7,9)+(8,9), White anchor at (9,9).
	// White can place at (6,9) to capture → White wins with 5 pairs.
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".....BBBB..........\n" // y=5: Black x=5..8, place at (9,5)
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          ".......BBW.........\n" // y=9: Black(7,9)Black(8,9) White(9,9)
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          0,
	                          4,
	                          Player::Black);
	gs.applyMove({9, 5});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::White);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}

TEST(EndgameCapture, WinByCaptureReaches5Pairs) {
	// B(0,9) W(1,9) W(2,9) . → Black places at (3,9), captures pair, reaches 5 pairs → wins
	auto gs = boardFromString("...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "BWW................\n" // y=9: B(0,9) W(1,9) W(2,9)
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n"
	                          "...................\n",
	                          4,
	                          0,
	                          Player::Black);
	gs.applyMove({3, 9});
	EXPECT_TRUE(gs.gameOver);
	EXPECT_EQ(gs.winner, Player::Black);
	EXPECT_EQ(gs.endReason, EndReason::Captures);
}
