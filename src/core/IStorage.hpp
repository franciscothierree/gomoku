#pragma once

#include "core/GameRecord.hpp"

#include <cstdint>
#include "compat/expected.hpp"
#include <string>
#include <vector>

namespace gomoku {

class IStorage {
  public:
	virtual ~IStorage() = default;

	// Persist a completed game. Returns the assigned database id.
	virtual std::expected<int64_t, std::string> saveGame(const GameRecord& record) = 0;

	// Load all games (without per-game moves — lightweight for list view).
	virtual std::expected<std::vector<GameRecord>, std::string> loadAllGames() = 0;

	// Load a single game including its move list.
	virtual std::expected<GameRecord, std::string> loadGame(int64_t id) = 0;
};

} // namespace gomoku
