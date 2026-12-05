#include "storage/SQLiteStorage.hpp"

#include "sqlite3.h"

#include <chrono>
#include <filesystem>
#include "compat/format.hpp"

namespace gomoku {

namespace {

std::expected<std::string, std::string> dbPath() {
	const char* home = std::getenv("HOME");
	if (!home)
		return std::unexpected("$HOME is not set");

	std::filesystem::path dir = std::filesystem::path{home} / ".gomoku";
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	if (ec)
		return std::unexpected(std::format("cannot create {}: {}", dir.string(), ec.message()));

	return (dir / "history.db").string();
}

constexpr const char* kSchema = R"sql(
CREATE TABLE IF NOT EXISTS games (
    id              INTEGER PRIMARY KEY,
    date            TEXT    NOT NULL,
    mode            TEXT    NOT NULL,
    winner          TEXT    NOT NULL,
    total_moves     INTEGER NOT NULL,
    black_captures  INTEGER NOT NULL DEFAULT 0,
    white_captures  INTEGER NOT NULL DEFAULT 0,
    algorithm       TEXT    NOT NULL DEFAULT '',
    avg_think_ms    REAL    NOT NULL DEFAULT 0.0
);

CREATE TABLE IF NOT EXISTS moves (
    id          INTEGER PRIMARY KEY,
    game_id     INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,
    move_number INTEGER NOT NULL,
    player      TEXT    NOT NULL,
    x           INTEGER NOT NULL,
    y           INTEGER NOT NULL,
    think_ms    INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_moves_game_id ON moves(game_id);
)sql";

// RAII wrapper for sqlite3_stmt
struct Stmt {
	sqlite3_stmt* ptr{nullptr};
	~Stmt() { sqlite3_finalize(ptr); }
};

} // namespace

// Construction / destruction

SQLiteStorage::SQLiteStorage(sqlite3* db)
    : _db{db} {}

SQLiteStorage::~SQLiteStorage() {
	if (_db)
		sqlite3_close(_db);
}

SQLiteStorage::SQLiteStorage(SQLiteStorage&& other) noexcept
    : _db{other._db} {
	other._db = nullptr;
}

SQLiteStorage& SQLiteStorage::operator=(SQLiteStorage&& other) noexcept {
	if (this != &other) {
		if (_db)
			sqlite3_close(_db);
		_db = other._db;
		other._db = nullptr;
	}
	return *this;
}

// Factory

std::expected<SQLiteStorage, std::string> SQLiteStorage::open() {
	auto path = dbPath();
	if (!path)
		return std::unexpected(path.error());

	sqlite3* db = nullptr;
	if (sqlite3_open(path->c_str(), &db) != SQLITE_OK) {
		std::string err = sqlite3_errmsg(db);
		sqlite3_close(db);
		return std::unexpected(std::format("sqlite3_open({}): {}", *path, err));
	}

	SQLiteStorage storage{db};
	if (auto result = storage.initSchema(); !result)
		return std::unexpected(result.error());

	return storage;
}

// Schema

std::expected<void, std::string> SQLiteStorage::initSchema() {
	char* errmsg = nullptr;
	if (sqlite3_exec(_db, kSchema, nullptr, nullptr, &errmsg) != SQLITE_OK) {
		std::string err{errmsg};
		sqlite3_free(errmsg);
		return std::unexpected(std::format("schema init failed: {}", err));
	}
	sqlite3_exec(_db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
	return {};
}

// IStorage — saveGame

std::expected<int64_t, std::string> SQLiteStorage::saveGame(const GameRecord& record) {
	// Insert into games
	constexpr const char* kInsertGame =
	    "INSERT INTO games"
	    " (date, mode, winner, total_moves, black_captures, white_captures,"
	    "  algorithm, avg_think_ms)"
	    " VALUES (?,?,?,?,?,?,?,?);";

	Stmt stmt;
	if (sqlite3_prepare_v2(_db, kInsertGame, -1, &stmt.ptr, nullptr) != SQLITE_OK)
		return std::unexpected(std::format("prepare saveGame: {}", sqlite3_errmsg(_db)));

	sqlite3_bind_text(stmt.ptr, 1, record.date.c_str(), -1, SQLITE_STATIC);
	sqlite3_bind_text(stmt.ptr, 2, record.mode.c_str(), -1, SQLITE_STATIC);
	sqlite3_bind_text(stmt.ptr, 3, record.winner.c_str(), -1, SQLITE_STATIC);
	sqlite3_bind_int(stmt.ptr, 4, record.totalMoves);
	sqlite3_bind_int(stmt.ptr, 5, record.blackCaptures);
	sqlite3_bind_int(stmt.ptr, 6, record.whiteCaptures);
	sqlite3_bind_text(stmt.ptr, 7, record.algorithm.c_str(), -1, SQLITE_STATIC);
	sqlite3_bind_double(stmt.ptr, 8, record.avgThinkMs);

	if (sqlite3_step(stmt.ptr) != SQLITE_DONE)
		return std::unexpected(std::format("step saveGame: {}", sqlite3_errmsg(_db)));

	int64_t gameId = sqlite3_last_insert_rowid(_db);

	// Insert moves
	constexpr const char* kInsertMove =
	    "INSERT INTO moves (game_id, move_number, player, x, y, think_ms)"
	    " VALUES (?,?,?,?,?,?);";

	for (const auto& m : record.moves) {
		Stmt ms;
		if (sqlite3_prepare_v2(_db, kInsertMove, -1, &ms.ptr, nullptr) != SQLITE_OK)
			return std::unexpected(std::format("prepare saveMove: {}", sqlite3_errmsg(_db)));

		sqlite3_bind_int64(ms.ptr, 1, gameId);
		sqlite3_bind_int(ms.ptr, 2, m.moveNumber);
		sqlite3_bind_text(ms.ptr, 3, playerName(m.player), -1, SQLITE_STATIC);
		sqlite3_bind_int(ms.ptr, 4, m.x);
		sqlite3_bind_int(ms.ptr, 5, m.y);
		sqlite3_bind_int(ms.ptr, 6, m.thinkMs);

		if (sqlite3_step(ms.ptr) != SQLITE_DONE)
			return std::unexpected(std::format("step saveMove: {}", sqlite3_errmsg(_db)));
	}

	return gameId;
}

// IStorage — loadAllGames (no move list for performance)

std::expected<std::vector<GameRecord>, std::string> SQLiteStorage::loadAllGames() {
	constexpr const char* kQuery = "SELECT id, date, mode, winner, total_moves,"
	                               "       black_captures, white_captures, algorithm, avg_think_ms"
	                               " FROM games ORDER BY id DESC;";

	Stmt stmt;
	if (sqlite3_prepare_v2(_db, kQuery, -1, &stmt.ptr, nullptr) != SQLITE_OK)
		return std::unexpected(std::format("prepare loadAllGames: {}", sqlite3_errmsg(_db)));

	std::vector<GameRecord> result;
	while (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
		GameRecord g;
		g.id = sqlite3_column_int64(stmt.ptr, 0);
		g.date = reinterpret_cast<const char*>(sqlite3_column_text(stmt.ptr, 1));
		g.mode = reinterpret_cast<const char*>(sqlite3_column_text(stmt.ptr, 2));
		g.winner = reinterpret_cast<const char*>(sqlite3_column_text(stmt.ptr, 3));
		g.totalMoves = sqlite3_column_int(stmt.ptr, 4);
		g.blackCaptures = sqlite3_column_int(stmt.ptr, 5);
		g.whiteCaptures = sqlite3_column_int(stmt.ptr, 6);
		g.algorithm = reinterpret_cast<const char*>(sqlite3_column_text(stmt.ptr, 7));
		g.avgThinkMs = sqlite3_column_double(stmt.ptr, 8);
		result.push_back(std::move(g));
	}
	return result;
}

// IStorage — loadGame (with move list)

std::expected<GameRecord, std::string> SQLiteStorage::loadGame(int64_t id) {
	constexpr const char* kGame = "SELECT id, date, mode, winner, total_moves,"
	                              "       black_captures, white_captures, algorithm, avg_think_ms"
	                              " FROM games WHERE id=?;";

	Stmt sg;
	if (sqlite3_prepare_v2(_db, kGame, -1, &sg.ptr, nullptr) != SQLITE_OK)
		return std::unexpected(std::format("prepare loadGame: {}", sqlite3_errmsg(_db)));

	sqlite3_bind_int64(sg.ptr, 1, id);
	if (sqlite3_step(sg.ptr) != SQLITE_ROW)
		return std::unexpected(std::format("game {} not found", id));

	GameRecord g;
	g.id = sqlite3_column_int64(sg.ptr, 0);
	g.date = reinterpret_cast<const char*>(sqlite3_column_text(sg.ptr, 1));
	g.mode = reinterpret_cast<const char*>(sqlite3_column_text(sg.ptr, 2));
	g.winner = reinterpret_cast<const char*>(sqlite3_column_text(sg.ptr, 3));
	g.totalMoves = sqlite3_column_int(sg.ptr, 4);
	g.blackCaptures = sqlite3_column_int(sg.ptr, 5);
	g.whiteCaptures = sqlite3_column_int(sg.ptr, 6);
	g.algorithm = reinterpret_cast<const char*>(sqlite3_column_text(sg.ptr, 7));
	g.avgThinkMs = sqlite3_column_double(sg.ptr, 8);

	// Load moves
	constexpr const char* kMoves = "SELECT move_number, player, x, y, think_ms"
	                               " FROM moves WHERE game_id=? ORDER BY move_number;";

	Stmt sm;
	if (sqlite3_prepare_v2(_db, kMoves, -1, &sm.ptr, nullptr) != SQLITE_OK)
		return std::unexpected(std::format("prepare loadMoves: {}", sqlite3_errmsg(_db)));

	sqlite3_bind_int64(sm.ptr, 1, id);
	while (sqlite3_step(sm.ptr) == SQLITE_ROW) {
		MoveRecord mr;
		mr.moveNumber = sqlite3_column_int(sm.ptr, 0);
		std::string pname = reinterpret_cast<const char*>(sqlite3_column_text(sm.ptr, 1));
		mr.player = (pname == "Black") ? Player::Black : Player::White;
		mr.x = sqlite3_column_int(sm.ptr, 2);
		mr.y = sqlite3_column_int(sm.ptr, 3);
		mr.thinkMs = sqlite3_column_int(sm.ptr, 4);
		g.moves.push_back(mr);
	}

	return g;
}

} // namespace gomoku
