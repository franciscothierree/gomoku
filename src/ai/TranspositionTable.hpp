#pragma once

#include "core/Move.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gomoku::ai {

// Classification of a stored score relative to the search window [alpha, beta].
enum class TTFlag : uint8_t {
	Exact,      // score is exact — both bounds were not violated
	LowerBound, // score >= beta  — a beta cut-off occurred (cut-node)
	UpperBound, // score <= alpha — no move improved alpha (all-node)
};

// One slot in the transposition table.
// Packed to 16 bytes (hash 8, score 4, bestX 1, bestY 1, depth 1, flag 1).
struct TTEntry {
	uint64_t hash{0};
	int score{0};
	int8_t bestX{-1}; // best move found at this node (-1 = none stored)
	int8_t bestY{-1};
	int8_t depth{-1}; // -1 = empty slot
	TTFlag flag{TTFlag::Exact};
};

// Fixed-size transposition table using power-of-2 direct addressing.
// Replacement policy: always replace when hash differs; depth-preferred otherwise.
// Not thread-safe — each engine instance owns its own table.
class TranspositionTable {
  public:
	// 1 M entries × 16 B = 16 MB — fits comfortably in L3 / RAM.
	static constexpr std::size_t TT_SIZE = 1u << 20;

	TranspositionTable();

	// Invalidate all entries (call at the start of each new game).
	void clear() noexcept;

	// Store a result for position `hash` found at search `depth`.
	// `bestMove` is the move that produced the best score at this node (used for
	// move ordering in subsequent iterations — the TT-move ordering hint).
	void store(uint64_t hash, int depth, int score, TTFlag flag, Move bestMove) noexcept;

	// Probe. Returns nullptr if the slot does not match `hash` or
	// the stored depth is less than `minDepth`.
	const TTEntry* probe(uint64_t hash, int minDepth) const noexcept;

  private:
	std::vector<TTEntry> _entries;

	std::size_t index(uint64_t hash) const noexcept {
		return static_cast<std::size_t>(hash) & (TT_SIZE - 1);
	}
};

} // namespace gomoku::ai
