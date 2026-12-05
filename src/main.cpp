#include "app/App.hpp"
#include "storage/SQLiteStorage.hpp"

#include <cstdio>

int main() {
	// Open (or create) the history database.
	// If it fails the app runs in degraded mode — no history, but playable.
	gomoku::IStorage* storage = nullptr;
	auto maybeStorage = gomoku::SQLiteStorage::open();
	if (!maybeStorage)
		std::fprintf(stderr, "Gomoku: storage unavailable: %s\n", maybeStorage.error().c_str());
	else
		storage = &*maybeStorage;

	gomoku::App app(storage);
	app.run();
}
