#include "ai/MoveGenerator.hpp"

#include "core/GameState.hpp"

#include <algorithm>
#include <gtest/gtest.h>

using namespace gomoku;
using namespace gomoku::ai;

static bool contains(const std::vector<Move>& v, Move m) {
	return std::any_of(v.begin(), v.end(), [&](Move x) { return x == m; });
}

TEST(MoveGenerator, EmptyBoardReturnsCenter) {
	GameState state;
	auto moves = MoveGenerator::generate(state);
	ASSERT_EQ(moves.size(), 1u);
	EXPECT_EQ(moves[0].x, 9);
	EXPECT_EQ(moves[0].y, 9);
}

TEST(MoveGenerator, SingleStoneExpandsWithRadius1) {
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.currentPlayer = Player::White;

	auto moves = MoveGenerator::generate(state, 1);
	// All 8 neighbours of (9,9) should be candidates at radius 1.
	EXPECT_EQ(moves.size(), 8u);
	for (auto m : moves) {
		EXPECT_LE(std::abs(m.x - 9), 1);
		EXPECT_LE(std::abs(m.y - 9), 1);
		EXPECT_FALSE(m.x == 9 && m.y == 9); // occupied cell excluded
	}
}

TEST(MoveGenerator, Radius2CoversBroadArea) {
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.currentPlayer = Player::White;

	auto r1 = MoveGenerator::generate(state, 1);
	auto r2 = MoveGenerator::generate(state, 2);
	EXPECT_GT(r2.size(), r1.size());
	for (auto m : r2) {
		EXPECT_LE(std::abs(m.x - 9), 2);
		EXPECT_LE(std::abs(m.y - 9), 2);
	}
}

TEST(MoveGenerator, NoBoundsViolation) {
	GameState state;
	// Stone in a corner: neighbours must stay inside the board.
	state.board.place(0, 0, Player::Black);
	state.currentPlayer = Player::White;

	auto moves = MoveGenerator::generate(state, 2);
	for (auto m : moves)
		EXPECT_TRUE(Board::inBounds(m.x, m.y));
}

TEST(MoveGenerator, NoOccupiedCellsReturned) {
	GameState state;
	state.board.place(5, 5, Player::Black);
	state.board.place(6, 6, Player::White);
	state.currentPlayer = Player::Black;

	auto moves = MoveGenerator::generate(state);
	for (auto m : moves)
		EXPECT_TRUE(state.board.isEmpty(m.x, m.y));
}

TEST(MoveGenerator, NoDuplicates) {
	GameState state;
	// Two stones whose radius-2 regions overlap.
	state.board.place(5, 5, Player::Black);
	state.board.place(6, 5, Player::White);
	state.currentPlayer = Player::Black;

	auto moves = MoveGenerator::generate(state);
	std::sort(moves.begin(), moves.end(), [](Move a, Move b) {
		return a.x != b.x ? a.x < b.x : a.y < b.y;
	});
	auto it = std::unique(moves.begin(), moves.end());
	EXPECT_EQ(it, moves.end()) << "Duplicate moves found";
}

TEST(MoveGenerator, AllMovesAreLegal) {
	GameState state;
	state.board.place(9, 9, Player::Black);
	state.currentPlayer = Player::White;

	auto moves = MoveGenerator::generate(state);
	for (auto m : moves)
		EXPECT_TRUE(state.isLegal(m)) << "Illegal move: (" << m.x << "," << m.y << ")";
}

TEST(MoveGenerator, DoesNotIncludeDoublethreeMoves) {
	// Construct a position where placing a stone at a specific cell would
	// create two free-threes — isLegal() returns false for that cell,
	// so MoveGenerator must not return it.
	//
	// Simple scenario: Black already has open threes along row and column;
	// intersection point would create a double-three.
	GameState state;
	// Horizontal open-three: _ X X X _  on row 9, cols 6-8
	state.board.place(6, 9, Player::Black);
	state.board.place(7, 9, Player::Black);
	state.board.place(8, 9, Player::Black);
	// Vertical open-three: _ X X X _  on col 9, rows 6-8
	state.board.place(9, 6, Player::Black);
	state.board.place(9, 7, Player::Black);
	state.board.place(9, 8, Player::Black);
	state.currentPlayer = Player::Black;

	// (9,9) would complete both threes simultaneously → double-three → illegal.
	auto moves = MoveGenerator::generate(state);
	// If (9,9) is illegal, it should not appear in candidates.
	if (!state.isLegal({9, 9})) {
		EXPECT_FALSE(contains(moves, {9, 9}));
	}
}

TEST(MoveGenerator, ExpandsMultipleStones) {
	GameState state;
	state.board.place(3, 3, Player::Black);
	state.board.place(15, 15, Player::White);
	state.currentPlayer = Player::Black;

	auto moves = MoveGenerator::generate(state, 1);
	// Should have cells near (3,3) AND cells near (15,15).
	EXPECT_TRUE(contains(moves, {2, 3}) || contains(moves, {4, 3}));
	EXPECT_TRUE(contains(moves, {14, 15}) || contains(moves, {16, 15}));
}
