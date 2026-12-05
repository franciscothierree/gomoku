#include "ai/ZobristTable.hpp"

#include "core/GameState.hpp"

#include <gtest/gtest.h>

using namespace gomoku;
using namespace gomoku::ai;

static GameState makeState(Player current = Player::Black, int blackCaps = 0, int whiteCaps = 0) {
	GameState s;
	s.currentPlayer = current;
	s.blackCaptures = blackCaps;
	s.whiteCaptures = whiteCaps;
	return s;
}

TEST(ZobristTable, InstanceIsSingleton) {
	const ZobristTable& a = ZobristTable::instance();
	const ZobristTable& b = ZobristTable::instance();
	EXPECT_EQ(&a, &b);
}

TEST(ZobristTable, EmptyBoardHashIsDeterministic) {
	GameState s = makeState();
	uint64_t h1 = ZobristTable::instance().compute(s);
	uint64_t h2 = ZobristTable::instance().compute(s);
	EXPECT_EQ(h1, h2);
}

TEST(ZobristTable, AddingBlackStoneChangesHash) {
	GameState before = makeState();
	uint64_t h0 = ZobristTable::instance().compute(before);

	GameState after = before;
	after.board.place(5, 5, Player::Black);
	uint64_t h1 = ZobristTable::instance().compute(after);

	EXPECT_NE(h0, h1);
}

TEST(ZobristTable, AddingWhiteStoneChangesHash) {
	GameState before = makeState();
	uint64_t h0 = ZobristTable::instance().compute(before);

	GameState after = before;
	after.board.place(3, 7, Player::White);
	uint64_t h1 = ZobristTable::instance().compute(after);

	EXPECT_NE(h0, h1);
}

TEST(ZobristTable, BlackAndWhiteAtSameCellProduceDifferentHashes) {
	GameState s;
	s.board.place(9, 9, Player::Black);
	uint64_t hBlack = ZobristTable::instance().compute(s);

	s.board.place(9, 9, Player::White);
	uint64_t hWhite = ZobristTable::instance().compute(s);

	EXPECT_NE(hBlack, hWhite);
}

TEST(ZobristTable, SamePositionSameHash) {
	GameState a, b;
	a.board.place(4, 4, Player::Black);
	a.board.place(5, 5, Player::White);
	b.board.place(4, 4, Player::Black);
	b.board.place(5, 5, Player::White);

	EXPECT_EQ(ZobristTable::instance().compute(a), ZobristTable::instance().compute(b));
}

TEST(ZobristTable, DifferentPositionsDifferentHashes) {
	GameState a, b;
	a.board.place(1, 1, Player::Black);
	b.board.place(2, 2, Player::Black);

	EXPECT_NE(ZobristTable::instance().compute(a), ZobristTable::instance().compute(b));
}

TEST(ZobristTable, SideToMoveAffectsHash) {
	GameState black = makeState(Player::Black);
	GameState white = makeState(Player::White);

	// Both boards empty, only the current player differs.
	EXPECT_NE(ZobristTable::instance().compute(black), ZobristTable::instance().compute(white));
}

TEST(ZobristTable, BlackCaptureCountAffectsHash) {
	GameState s0 = makeState(Player::Black, 0);
	GameState s1 = makeState(Player::Black, 1);
	EXPECT_NE(ZobristTable::instance().compute(s0), ZobristTable::instance().compute(s1));
}

TEST(ZobristTable, WhiteCaptureCountAffectsHash) {
	GameState s0 = makeState(Player::Black, 0, 0);
	GameState s1 = makeState(Player::Black, 0, 3);
	EXPECT_NE(ZobristTable::instance().compute(s0), ZobristTable::instance().compute(s1));
}

TEST(ZobristTable, CaptureCountBeyondMaxClamped) {
	// Counts 5 and 6 should produce the same key (clamped to MAX_CAPS = 5).
	const ZobristTable& zt = ZobristTable::instance();
	EXPECT_EQ(zt.captureKey(0, 5), zt.captureKey(0, 6));
	EXPECT_EQ(zt.captureKey(0, 5), zt.captureKey(0, 99));
}

TEST(ZobristTable, PlaceAndRemoveRestoresHash) {
	const ZobristTable& zt = ZobristTable::instance();

	GameState s;
	uint64_t h0 = zt.compute(s);

	s.board.place(7, 3, Player::Black);
	s.board.remove(7, 3);
	uint64_t h1 = zt.compute(s);

	EXPECT_EQ(h0, h1);
}
