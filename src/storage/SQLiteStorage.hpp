#pragma once

#include "core/GameRecord.hpp"
#include "core/IStorage.hpp"

#include "compat/expected.hpp"
#include <string>
#include <vector>

struct sqlite3;

namespace gomoku {

class SQLiteStorage : public IStorage {
  public:
	// Opens (or creates) ~/.gomoku/history.db and initialises the schema.
	static std::expected<SQLiteStorage, std::string> open();

	~SQLiteStorage() override;

	// Non-copyable, movable.
	SQLiteStorage(const SQLiteStorage&) = delete;
	SQLiteStorage& operator=(const SQLiteStorage&) = delete;
	SQLiteStorage(SQLiteStorage&&) noexcept;
	SQLiteStorage& operator=(SQLiteStorage&&) noexcept;

	// IStorage implementation
	std::expected<int64_t, std::string> saveGame(const GameRecord& record) override;

	std::expected<std::vector<GameRecord>, std::string> loadAllGames() override;

	std::expected<GameRecord, std::string> loadGame(int64_t id) override;

  private:
	explicit SQLiteStorage(sqlite3* db);

	std::expected<void, std::string> initSchema();

	sqlite3* _db{nullptr};
};

} // namespace gomoku
