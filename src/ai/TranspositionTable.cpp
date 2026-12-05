#include "ai/TranspositionTable.hpp"

#include <algorithm>

namespace gomoku::ai {

TranspositionTable::TranspositionTable()
    : _entries(TT_SIZE) {}

void TranspositionTable::clear() noexcept {
	for (auto& e : _entries)
		e = TTEntry{};
}

void TranspositionTable::store(uint64_t hash,
                               int depth,
                               int score,
                               TTFlag flag,
                               Move bestMove) noexcept {
	TTEntry& slot = _entries[index(hash)];

	// Replacement policy:
	//   • Different hash → collision, always overwrite.
	//   • Same hash, new search is at least as deep → overwrite (fresher/deeper).
	//   • Same hash, new search is shallower → keep the existing entry.
	if (slot.depth >= 0 && slot.hash == hash && depth < slot.depth)
		return;

	slot.hash = hash;
	slot.score = score;
	slot.bestX = static_cast<int8_t>(bestMove.x);
	slot.bestY = static_cast<int8_t>(bestMove.y);
	slot.depth = static_cast<int8_t>(std::min(depth, 127));
	slot.flag = flag;
}

const TTEntry* TranspositionTable::probe(uint64_t hash, int minDepth) const noexcept {
	const TTEntry& slot = _entries[index(hash)];
	if (slot.depth >= minDepth && slot.hash == hash)
		return &slot;
	return nullptr;
}

} // namespace gomoku::ai
