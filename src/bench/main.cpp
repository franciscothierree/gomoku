#include "ai/Heuristic.hpp"
#include "ai/MinimaxEngine.hpp"
#include "ai/MoveGenerator.hpp"
#include "core/GameState.hpp"
#include "core/Player.hpp"

#include <chrono>
#include <cstring>
#include <numeric>
#include "compat/format.hpp"
#include <random>
#include <string>
#include <vector>

using namespace gomoku;
using namespace gomoku::ai;

// ---------------------------------------------------------------------------
// Weight helpers
// ---------------------------------------------------------------------------
static void applyWeight(HeuristicWeights& w, const std::string& key, int val) {
	if (key == "open4")
		w.open4 = val;
	else if (key == "closed4")
		w.closed4 = val;
	else if (key == "open3")
		w.open3 = val;
	else if (key == "closed3")
		w.closed3 = val;
	else if (key == "open2")
		w.open2 = val;
	else if (key == "closed2")
		w.closed2 = val;
	else if (key == "cap1")
		w.cap[1] = val;
	else if (key == "cap2")
		w.cap[2] = val;
	else if (key == "cap3")
		w.cap[3] = val;
	else if (key == "cap4")
		w.cap[4] = val;
	else if (key == "vuln0")
		w.vuln[0] = val;
	else if (key == "vuln1")
		w.vuln[1] = val;
	else if (key == "vuln2")
		w.vuln[2] = val;
	else if (key == "vuln3")
		w.vuln[3] = val;
	else if (key == "vuln4")
		w.vuln[4] = val;
	else
		std::println(stderr, "Unknown weight key '{}' — ignored", key);
}

// Parse "key=value" and apply to `w`.
static void parseKV(HeuristicWeights& w, const char* arg) {
	std::string s{arg};
	auto eq = s.find('=');
	if (eq == std::string::npos) {
		std::println(stderr, "Bad weight argument '{}' — expected key=value", s);
		return;
	}
	applyWeight(w, s.substr(0, eq), std::stoi(s.substr(eq + 1)));
}

// Print only the fields that differ from the defaults.
static void printWeights(const HeuristicWeights& w, char label) {
	const HeuristicWeights def{};
	bool any = false;

	auto chk = [&](const char* key, int val, int dval) {
		if (val != dval) {
			if (!any) {
				std::print("  Engine {}: ", label);
				any = true;
			}
			std::print("{}={} ", key, val);
		}
	};

	chk("open4", w.open4, def.open4);
	chk("closed4", w.closed4, def.closed4);
	chk("open3", w.open3, def.open3);
	chk("closed3", w.closed3, def.closed3);
	chk("open2", w.open2, def.open2);
	chk("closed2", w.closed2, def.closed2);
	chk("cap1", w.cap[1], def.cap[1]);
	chk("cap2", w.cap[2], def.cap[2]);
	chk("cap3", w.cap[3], def.cap[3]);
	chk("cap4", w.cap[4], def.cap[4]);
	chk("vuln0", w.vuln[0], def.vuln[0]);
	chk("vuln1", w.vuln[1], def.vuln[1]);
	chk("vuln2", w.vuln[2], def.vuln[2]);
	chk("vuln3", w.vuln[3], def.vuln[3]);
	chk("vuln4", w.vuln[4], def.vuln[4]);

	if (!any)
		std::println("  Engine {}: default weights", label);
	else
		std::println("");
}

// ---------------------------------------------------------------------------
// Config
// ---------------------------------------------------------------------------
struct Config {
	int games = 10;
	int depthA = 10;
	int depthB = 10;
	int timeLimitMs = 450;
	int opening = 4; // random moves played before engines take over
	unsigned seed = std::random_device{}();
	bool quiet = false; // suppress per-move lines
	HeuristicWeights weightsA{};
	HeuristicWeights weightsB{};
};

static Config parseArgs(int argc, char* argv[]) {
	Config cfg;
	for (int i = 1; i < argc; ++i) {
		if (std::strcmp(argv[i], "--games") == 0 && i + 1 < argc)
			cfg.games = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--depth") == 0 && i + 1 < argc)
			cfg.depthA = cfg.depthB = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--depth-a") == 0 && i + 1 < argc)
			cfg.depthA = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--depth-b") == 0 && i + 1 < argc)
			cfg.depthB = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--time-ms") == 0 && i + 1 < argc)
			cfg.timeLimitMs = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--wa") == 0 && i + 1 < argc)
			parseKV(cfg.weightsA, argv[++i]);
		else if (std::strcmp(argv[i], "--wb") == 0 && i + 1 < argc)
			parseKV(cfg.weightsB, argv[++i]);
		else if (std::strcmp(argv[i], "--opening") == 0 && i + 1 < argc)
			cfg.opening = std::stoi(argv[++i]);
		else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
			cfg.seed = static_cast<unsigned>(std::stoul(argv[++i]));
		else if (std::strcmp(argv[i], "--quiet") == 0)
			cfg.quiet = true;
	}
	return cfg;
}

// ---------------------------------------------------------------------------
// Game result
// ---------------------------------------------------------------------------
struct GameResult {
	Player winner; // None = draw / board full
	int moves;
	double avgThinkA; // ms
	double avgThinkB;
	std::string endReason;
};

// ---------------------------------------------------------------------------
// Play `n` random legal moves into `state` using `rng`.
// ---------------------------------------------------------------------------
static void playRandomOpening(GameState& state, int n, std::mt19937& rng) {
	for (int i = 0; i < n && !state.gameOver; ++i) {
		auto moves = MoveGenerator::generate(state);
		if (moves.empty())
			break;
		std::uniform_int_distribution<std::size_t> dist(0, moves.size() - 1);
		state.applyMove(moves[dist(rng)]);
	}
}

// ---------------------------------------------------------------------------
// Play one game. engineA plays as colorA; engineB plays the other color.
// ---------------------------------------------------------------------------
static GameResult playGame(MinimaxEngine& engineA,
                           MinimaxEngine& engineB,
                           Player colorA,
                           bool quiet,
                           int gameIndex,
                           int openingMoves,
                           std::mt19937& rng) {
	GameState state;
	playRandomOpening(state, openingMoves, rng);
	if (!quiet && openingMoves > 0)
		std::println("  opening: {} random move(s)", static_cast<int>(state.moveHistory.size()));

	std::vector<long long> thinkA, thinkB;
	constexpr int MAX_MOVES = 361; // safety valve: full 19x19 board

	while (!state.gameOver && static_cast<int>(state.moveHistory.size()) < MAX_MOVES) {
		bool isA = (state.currentPlayer == colorA);
		MinimaxEngine& eng = isA ? engineA : engineB;

		auto t0 = std::chrono::steady_clock::now();
		Move m = eng.findBestMove(state);
		auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
		              std::chrono::steady_clock::now() - t0)
		              .count();

		(isA ? thinkA : thinkB).push_back(ms);

		if (!m.isValid() || !state.isLegal(m)) {
			if (!quiet)
				std::println("  [game {}] engine {} has no legal move", gameIndex, isA ? 'A' : 'B');
			auto avgVec = [](const std::vector<long long>& v) -> double {
				if (v.empty())
					return 0.0;
				return static_cast<double>(std::accumulate(v.begin(), v.end(), 0LL)) /
				       static_cast<double>(v.size());
			};
			return {Player::None,
			        static_cast<int>(state.moveHistory.size()),
			        avgVec(thinkA),
			        avgVec(thinkB),
			        "no-legal-move"};
		}

		state.applyMove(m);

		if (!quiet) {
			std::println("  {:3}. {} ({:2},{:2})  depth={} {:3}ms",
			             static_cast<int>(state.moveHistory.size()),
			             isA ? 'A' : 'B',
			             m.x,
			             m.y,
			             eng.lastSearchDepth(),
			             ms);
		}
	}

	auto avgVec = [](const std::vector<long long>& v) -> double {
		if (v.empty())
			return 0.0;
		return static_cast<double>(std::accumulate(v.begin(), v.end(), 0LL)) /
		       static_cast<double>(v.size());
	};

	Player winner = state.gameOver ? state.winner : Player::None;
	std::string reason = state.gameOver ? std::string(toString(state.endReason)) : "board-full";
	return {
	    winner, static_cast<int>(state.moveHistory.size()), avgVec(thinkA), avgVec(thinkB), reason};
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[]) {
	Config cfg = parseArgs(argc, argv);

	bool abTest =
	    (cfg.depthA != cfg.depthB || cfg.weightsA.open3 != cfg.weightsB.open3 ||
	     cfg.weightsA.open4 != cfg.weightsB.open4 || cfg.weightsA.closed3 != cfg.weightsB.closed3 ||
	     cfg.weightsA.closed4 != cfg.weightsB.closed4 || cfg.weightsA.open2 != cfg.weightsB.open2 ||
	     cfg.weightsA.closed2 != cfg.weightsB.closed2 || cfg.weightsA.cap != cfg.weightsB.cap ||
	     cfg.weightsA.vuln != cfg.weightsB.vuln);

	std::println("GomokuBench — {} game(s)  time-limit={}ms  opening={}  seed={}",
	             cfg.games,
	             cfg.timeLimitMs,
	             cfg.opening,
	             cfg.seed);
	std::println("Mode: {}", abTest ? "A/B test" : "self-play (same config, alternating colours)");
	printWeights(cfg.weightsA, 'A');
	if (abTest)
		printWeights(cfg.weightsB, 'B');
	std::println("  depth A={}  depth B={}", cfg.depthA, cfg.depthB);
	std::println("{}", std::string(60, '-'));

	MinimaxEngine engineA, engineB;
	engineA.setDepth(cfg.depthA);
	engineA.setTimeLimitMs(cfg.timeLimitMs);
	engineA.setWeights(cfg.weightsA);
	engineB.setDepth(cfg.depthB);
	engineB.setTimeLimitMs(cfg.timeLimitMs);
	engineB.setWeights(cfg.weightsB);

	std::mt19937 rng{cfg.seed};

	int winsA = 0, winsB = 0, draws = 0;
	std::vector<double> thinkA, thinkB;
	std::vector<int> moveCounts;

	for (int g = 0; g < cfg.games; ++g) {
		// Alternate which engine plays Black to cancel first-move advantage.
		Player colorA = (g % 2 == 0) ? Player::Black : Player::White;
		std::println("\n[Game {:2}]  A={}", g + 1, colorA == Player::Black ? "Black" : "White");

		engineA.clearTT();
		engineB.clearTT();
		GameResult r = playGame(engineA, engineB, colorA, cfg.quiet, g + 1, cfg.opening, rng);

		moveCounts.push_back(r.moves);
		thinkA.push_back(r.avgThinkA);
		thinkB.push_back(r.avgThinkB);

		std::string outcome;
		if (r.winner == Player::None) {
			++draws;
			outcome = "Draw";
		} else if (r.winner == colorA) {
			++winsA;
			outcome = "A wins";
		} else {
			++winsB;
			outcome = "B wins";
		}

		std::println("  => {}  |  {} moves  |  A avg {:.0f}ms  B avg {:.0f}ms  |  {}",
		             outcome,
		             r.moves,
		             r.avgThinkA,
		             r.avgThinkB,
		             r.endReason);
	}

	// Summary
	auto avg = [](const std::vector<double>& v) -> double {
		if (v.empty())
			return 0.0;
		return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
	};
	auto avgI = [](const std::vector<int>& v) -> double {
		if (v.empty())
			return 0.0;
		return static_cast<double>(std::accumulate(v.begin(), v.end(), 0)) /
		       static_cast<double>(v.size());
	};

	double total = static_cast<double>(cfg.games);
	std::println("\n{}", std::string(60, '='));
	std::println("SUMMARY  ({} games)", cfg.games);
	std::println("  A wins : {:2}  ({:.0f}%)", winsA, 100.0 * winsA / total);
	std::println("  B wins : {:2}  ({:.0f}%)", winsB, 100.0 * winsB / total);
	std::println("  Draws  : {:2}  ({:.0f}%)", draws, 100.0 * draws / total);
	std::println("  Avg moves per game : {:.1f}", avgI(moveCounts));
	std::println("  Avg think  A : {:.1f} ms", avg(thinkA));
	std::println("  Avg think  B : {:.1f} ms", avg(thinkB));

	return 0;
}
