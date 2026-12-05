#include "core/Board.hpp"

#include <gtest/gtest.h>

using namespace gomoku;

// GTest macros parse commas as argument separators, so wrap any
// multidimensional subscript expression in an extra set of parentheses.
// e.g.  EXPECT_EQ((b(x, y)), ...)

// Basic properties

TEST(Board, InitiallyAllEmpty) {
	Board b;
	for (int y = 0; y < BOARD_SIZE; ++y)
		for (int x = 0; x < BOARD_SIZE; ++x)
			EXPECT_EQ((b(x, y)), Player::None);
}

TEST(Board, CountZeroInitially) {
	Board b;
	EXPECT_EQ(b.count(Player::Black), 0);
	EXPECT_EQ(b.count(Player::White), 0);
	EXPECT_EQ(b.count(Player::None), BOARD_SIZE * BOARD_SIZE);
}

// Placement and retrieval

TEST(Board, PlaceAndGet) {
	Board b;
	b.place(3, 5, Player::Black);
	EXPECT_EQ((b(3, 5)), Player::Black);
}

TEST(Board, PlaceWhite) {
	Board b;
	b.place(9, 9, Player::White);
	EXPECT_EQ((b(9, 9)), Player::White);
	EXPECT_EQ((b(9, 8)), Player::None); // neighbours untouched
	EXPECT_EQ((b(8, 9)), Player::None);
}

TEST(Board, CountAfterPlace) {
	Board b;
	b.place(0, 0, Player::Black);
	b.place(1, 0, Player::Black);
	b.place(0, 1, Player::White);
	EXPECT_EQ(b.count(Player::Black), 2);
	EXPECT_EQ(b.count(Player::White), 1);
	EXPECT_EQ(b.count(Player::None), BOARD_SIZE * BOARD_SIZE - 3);
}

// Remove

TEST(Board, RemoveMakesEmpty) {
	Board b;
	b.place(4, 4, Player::Black);
	b.remove(4, 4);
	EXPECT_EQ((b(4, 4)), Player::None);
	EXPECT_TRUE(b.isEmpty(4, 4));
}

// Bounds

TEST(Board, InBoundsCorners) {
	EXPECT_TRUE(Board::inBounds(0, 0));
	EXPECT_TRUE(Board::inBounds(18, 18));
	EXPECT_TRUE(Board::inBounds(0, 18));
	EXPECT_TRUE(Board::inBounds(18, 0));
}

TEST(Board, OutOfBoundsNegative) {
	EXPECT_FALSE(Board::inBounds(-1, 0));
	EXPECT_FALSE(Board::inBounds(0, -1));
}

TEST(Board, OutOfBoundsTooLarge) {
	EXPECT_FALSE(Board::inBounds(19, 0));
	EXPECT_FALSE(Board::inBounds(0, 19));
}

TEST(Board, IsEmptyFalseWhenOccupied) {
	Board b;
	b.place(5, 7, Player::White);
	EXPECT_FALSE(b.isEmpty(5, 7));
	EXPECT_TRUE(b.isEmpty(5, 8));
}

// Equality

TEST(Board, DefaultBoardsEqual) {
	Board a, b;
	EXPECT_EQ(a, b);
}

TEST(Board, DifferentBoardsNotEqual) {
	Board a, b;
	a.place(0, 0, Player::Black);
	EXPECT_NE(a, b);
}
