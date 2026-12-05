#include "ai/MinimaxEngine.hpp"
#include "core/GameState.hpp"
#include "protocol/Command.hpp"
#include "protocol/Parser.hpp"
#include "protocol/Serializer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include "compat/format.hpp"
#include <string>
#include <vector>

using namespace gomoku;
using namespace gomoku::protocol;
using namespace gomoku::ai;

// Read one line from stdin (strips '\r' and '\n'). Returns false on EOF.
static bool readLine(std::string& out) {
	out.clear();
	for (int c; (c = std::fgetc(stdin)) != EOF;) {
		if (c == '\n')
			return true;
		if (c != '\r')
			out += static_cast<char>(c);
	}
	return !out.empty();
}

// Apply the engine's chosen move: update game state and reply to GUI.
// Emits a CANDIDATES line (if available) before the move coordinate,
// so the GUI can overlay candidate scores in AnalysisScreen / HistoryScreen.
static void replyMove(GameState& state, MinimaxEngine& engine) {
	auto t0 = std::chrono::steady_clock::now();
	Move m = engine.findBestMove(state);
	auto ms =
	    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
	        .count();

	if (!m.isValid() || !state.isLegal(m)) {
		std::println("ERROR no legal move");
		return;
	}

	// Emit top candidate moves for analysis overlays.
	const auto& cands = engine.candidates();
	if (!cands.empty()) {
		CandidatesResponse cr;
		for (const auto& c : cands)
			cr.candidates.push_back({c.move.x, c.move.y, c.score});
		std::println("{}", serialize(EngineResponse{std::move(cr)}));
	}

	int searchDepth = engine.lastSearchDepth();
	int nodeCount = engine.lastNodeCount();
	state.applyMove(m);
	std::println(stderr,
	             "[engine] move ({},{}) depth={} nodes={} in {} ms",
	             m.x,
	             m.y,
	             searchDepth,
	             nodeCount,
	             ms);
	std::println("MESSAGE think_ms={}", ms);
	std::println("MESSAGE depth={}", searchDepth);
	std::println("MESSAGE nodes={}", nodeCount);
	std::println("{},{}", m.x, m.y);
}

static std::vector<std::string> readBoardBody() {
	std::vector<std::string> lines;
	std::string line;
	while (readLine(line)) {
		std::string upper = line;
		std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
		auto trim = upper.find_first_not_of(" \t");
		if (trim != std::string::npos && upper.substr(trim, 4) == "DONE")
			break;
		lines.push_back(line);
	}
	return lines;
}

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);

	GameState state;
	MinimaxEngine engine;
	engine.setDepth(10);
	engine.setTimeLimitMs(420);

	std::string line;
	while (readLine(line)) {
		// Determine leading verb (uppercase) for dispatch.
		std::string upper = line;
		std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
		auto trim = upper.find_first_not_of(" \t");
		if (trim == std::string::npos)
			continue;
		auto sp = upper.find(' ', trim);
		std::string verb =
		    upper.substr(trim, sp == std::string::npos ? std::string::npos : sp - trim);

		// BOARD is multi-line — handle before single-line parse.
		if (verb == "BOARD") {
			auto bodyLines = readBoardBody();
			auto result = parseBoardLines(bodyLines);
			if (!result) {
				std::println(stderr, "[engine] BOARD parse error: {}", result.error());
				std::println("ERROR {}", result.error());
				continue;
			}
			// Preserve capture counts sent by CAPTURES before this BOARD command.
			int savedBlack = state.blackCaptures;
			int savedWhite = state.whiteCaptures;
			state = GameState{};
			state.blackCaptures = savedBlack;
			state.whiteCaptures = savedWhite;
			for (const auto& entry : result->entries)
				if (state.isLegal({entry.x, entry.y}))
					state.applyMove({entry.x, entry.y});
			replyMove(state, engine);
			continue;
		}

		// Single-line commands.
		auto cmdResult = parseLine(line);
		if (!cmdResult) {
			std::println(stderr, "[engine] parse error: {}", cmdResult.error());
			std::println("UNKNOWN");
			continue;
		}

		std::visit(
		    [&](const auto& cmd) {
			    using T = std::decay_t<decltype(cmd)>;

			    if constexpr (std::is_same_v<T, StartCmd>) {
				    state = GameState{};
				    std::println(stderr, "[engine] START {}", cmd.size);
				    std::println("OK");
			    } else if constexpr (std::is_same_v<T, BeginCmd>) {
				    replyMove(state, engine); // engine plays first (Black)
			    } else if constexpr (std::is_same_v<T, TurnCmd>) {
				    if (state.isLegal({cmd.x, cmd.y}))
					    state.applyMove({cmd.x, cmd.y});
				    replyMove(state, engine);
			    } else if constexpr (std::is_same_v<T, EndCmd>) {
				    std::println(stderr, "[engine] END — exiting");
				    std::exit(0);
			    } else if constexpr (std::is_same_v<T, InfoCmd>) {
				    std::println(stderr, "[engine] INFO {} = {}", cmd.key, cmd.value);
				    if (cmd.key == "timeout_turn") {
					    int ms = std::stoi(cmd.value);
					    engine.setTimeLimitMs(std::max(10, ms - 50));
				    } else if (cmd.key == "max_depth") {
					    engine.setDepth(std::stoi(cmd.value));
				    }
			    } else if constexpr (std::is_same_v<T, CapturesCmd>) {
				    std::println(stderr,
				                 "[engine] CAPTURES black={} white={}",
				                 cmd.blackPairs,
				                 cmd.whitePairs);
				    state.blackCaptures = cmd.blackPairs;
				    state.whiteCaptures = cmd.whitePairs;
			    } else if constexpr (std::is_same_v<T, RemovedCmd>) {
				    std::println(stderr, "[engine] REMOVED {} stone(s)", cmd.stones.size());
			    } else if constexpr (std::is_same_v<T, BoardCmd>) {
				    std::println("ERROR unexpected BOARD state");
			    }
		    },
		    *cmdResult);
	}

	return 0;
}
