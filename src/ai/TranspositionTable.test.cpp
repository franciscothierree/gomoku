#include "ai/TranspositionTable.hpp"

#include <gtest/gtest.h>

using namespace gomoku::ai;

TEST(TranspositionTable, EmptyTableReturnsNullptr) {
	TranspositionTable tt;
	EXPECT_EQ(tt.probe(0x1234'5678'9abc'def0ULL, 0), nullptr);
	EXPECT_EQ(tt.probe(0xdeadbeefULL, 5), nullptr);
}

TEST(TranspositionTable, StoreAndProbeExact) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0xABCDEF01ULL;
	constexpr int depth = 4;
	constexpr int score = 12345;

	tt.store(hash, depth, score, TTFlag::Exact, {});

	const TTEntry* e = tt.probe(hash, depth);
	ASSERT_NE(e, nullptr);
	EXPECT_EQ(e->hash, hash);
	EXPECT_EQ(e->score, score);
	EXPECT_EQ(e->flag, TTFlag::Exact);
}

TEST(TranspositionTable, StoreAndProbeLowerBound) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0xCAFEBABEULL;
	tt.store(hash, 3, -500, TTFlag::LowerBound, {});

	const TTEntry* e = tt.probe(hash, 3);
	ASSERT_NE(e, nullptr);
	EXPECT_EQ(e->flag, TTFlag::LowerBound);
}

TEST(TranspositionTable, StoreAndProbeUpperBound) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0xDEAD'C0DEULL;
	tt.store(hash, 2, 9999, TTFlag::UpperBound, {});

	const TTEntry* e = tt.probe(hash, 2);
	ASSERT_NE(e, nullptr);
	EXPECT_EQ(e->flag, TTFlag::UpperBound);
}

TEST(TranspositionTable, ProbeRejectsInsufficientDepth) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0x1111'2222'3333'4444ULL;
	tt.store(hash, 3, 100, TTFlag::Exact, {});

	// Stored depth is 3; requesting minDepth 4 → miss.
	EXPECT_EQ(tt.probe(hash, 4), nullptr);
}

TEST(TranspositionTable, ProbeAcceptsEqualDepth) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0x5555'6666'7777'8888ULL;
	tt.store(hash, 5, 42, TTFlag::Exact, {});

	EXPECT_NE(tt.probe(hash, 5), nullptr);
}

TEST(TranspositionTable, ProbeAcceptsShallowerRequest) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0xAAAA'BBBB'CCCC'DDDDULL;
	tt.store(hash, 7, 77, TTFlag::Exact, {});

	// Stored depth 7 satisfies minDepth 2.
	EXPECT_NE(tt.probe(hash, 2), nullptr);
}

TEST(TranspositionTable, ProbeMissesOnHashMismatch) {
	TranspositionTable tt;
	constexpr uint64_t hashA = 0xAAAA'AAAA'AAAA'AAAAULL;
	constexpr uint64_t hashB = 0xBBBB'BBBB'BBBB'BBBBULL;

	tt.store(hashA, 3, 10, TTFlag::Exact, {});
	EXPECT_EQ(tt.probe(hashB, 3), nullptr);
}

TEST(TranspositionTable, DeeperEntryReplacesShallower) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0xFEED'FACE'CAFE'BEEFULL;

	tt.store(hash, 2, 100, TTFlag::Exact, {});
	tt.store(hash, 6, 999, TTFlag::Exact, {}); // deeper — should replace

	const TTEntry* e = tt.probe(hash, 6);
	ASSERT_NE(e, nullptr);
	EXPECT_EQ(e->score, 999);
}

TEST(TranspositionTable, ShallowerEntryDoesNotReplaceDeeper) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0x1234'ABCD'5678'EF00ULL;

	tt.store(hash, 8, 555, TTFlag::Exact, {});
	tt.store(hash, 2, 111, TTFlag::Exact, {}); // shallower — should NOT replace

	const TTEntry* e = tt.probe(hash, 8);
	ASSERT_NE(e, nullptr);
	EXPECT_EQ(e->score, 555); // original value preserved
}

TEST(TranspositionTable, DifferentHashAlwaysReplaces) {
	// Two hashes that map to the same slot: second always evicts the first.
	// We can't guarantee a collision without knowing the table size, so we
	// just verify that storing a completely different hash overwrites the slot.
	TranspositionTable tt;
	constexpr uint64_t hashA = 0x0000'0000'0000'0001ULL;
	constexpr uint64_t hashB = hashA + TranspositionTable::TT_SIZE; // same slot

	tt.store(hashA, 5, 10, TTFlag::Exact, {});
	tt.store(hashB, 1, 20, TTFlag::Exact, {}); // collision — different hash, always replace

	// hashA entry should be gone (evicted by hashB).
	EXPECT_EQ(tt.probe(hashA, 5), nullptr);
	// hashB entry should now be present.
	EXPECT_NE(tt.probe(hashB, 1), nullptr);
}

TEST(TranspositionTable, ClearInvalidatesAllEntries) {
	TranspositionTable tt;
	constexpr uint64_t hash = 0x9999'8888'7777'6666ULL;

	tt.store(hash, 3, 42, TTFlag::Exact, {});
	ASSERT_NE(tt.probe(hash, 3), nullptr);

	tt.clear();
	EXPECT_EQ(tt.probe(hash, 3), nullptr);
}
