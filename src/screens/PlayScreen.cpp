#include "screens/PlayScreen.hpp"

#include "core/GameRecord.hpp"
#include "protocol/Command.hpp"
#include "protocol/Parser.hpp"
#include "protocol/Serializer.hpp"
#include "screens/Theme.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Window/Event.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include "compat/format.hpp"
#include <numeric>
#include <optional>
#include <unistd.h>

namespace gomoku {

namespace {

// Settings layout constants — shared by drawSettingsPanel and handleEvent.
constexpr float PANEL_START_Y = 60.f; // y where mode selector row begins
constexpr float ROW_HEIGHT = 60.f;    // height of the mode-selector row

// Star-point positions on a 19×19 board (0-indexed col, row).
constexpr int STAR_POINTS[][2] =
    {{3, 3}, {9, 3}, {15, 3}, {3, 9}, {9, 9}, {15, 9}, {3, 15}, {9, 15}, {15, 15}};

constexpr float SUGGEST_BTN_X = 16.f;
constexpr float SUGGEST_BTN_Y = 560.f;
constexpr float SUGGEST_BTN_W = 140.f;
constexpr float SUGGEST_BTN_H = 38.f;

// Name helpers

const char* modeName(GameMode m) {
	switch (m) {
	case GameMode::HvH:
		return "Human vs Human";
	case GameMode::HvAI:
		return "Human vs AI";
	case GameMode::AIvAI:
		return "AI vs AI";
	}
	return "";
}

std::string findEnginePath() {
	// GOMOKU_ENGINE_PATH is defined at compile time by CMake as the absolute
	// path to GomokuEngine inside the build directory. Fall back to a
	// same-directory search in case the binary was moved after building.
	for (const char* p : {GOMOKU_ENGINE_PATH, "./GomokuEngine"}) {
		if (access(p, X_OK) == 0)
			return p;
	}
	return {};
}

protocol::BoardCmd buildBoardCommand(const GameState& state) {
	protocol::BoardCmd board;
	const auto& history = state.moveHistory;
	board.entries.reserve(history.size());
	for (std::size_t i = 0; i < history.size(); ++i)
		board.entries.push_back({history[i].x, history[i].y, (i % 2 == 0) ? 1 : 2});
	return board;
}

// Layout helpers

bool hitLeftArrow(float mx, float panelW) {
	return mx < panelW / 2.f - 40.f;
}
bool hitRightArrow(float mx, float panelW) {
	return mx > panelW / 2.f + 40.f;
}

void cycleMode(GameMode& m, int dir) {
	m = static_cast<GameMode>((static_cast<int>(m) + 3 + dir) % 3);
}

// Rendering primitives

// Arrow selector row: small label above, centred value with < > arrows.
void drawArrowSelector(sf::RenderWindow& window,
                       const sf::Font& font,
                       float y,
                       const char* label,
                       const std::string& value,
                       float panelW) {
	auto lbl = theme::makeText(font, label, 13, theme::TEXT_DIM);
	lbl.setPosition({16.f, y});
	window.draw(lbl);

	auto val = theme::makeText(font, value, 16, theme::TEXT);
	auto vb = val.getLocalBounds();
	val.setPosition({(panelW - vb.size.x) / 2.f - vb.position.x, y + 18.f});
	window.draw(val);

	auto larr = theme::makeText(font, "<", 20, theme::ACCENT);
	larr.setPosition({panelW / 2.f - vb.size.x / 2.f - 30.f, y + 14.f});
	window.draw(larr);

	auto rarr = theme::makeText(font, ">", 20, theme::ACCENT);
	rarr.setPosition({panelW / 2.f + vb.size.x / 2.f + 14.f, y + 14.f});
	window.draw(rarr);
}

} // namespace

// ===========================================================================
// PlayScreen
// ===========================================================================

PlayScreen::PlayScreen(AppContext ctx)
    : _ctx{ctx} {}

// Input

void PlayScreen::handleEvent(const sf::Event& event) {
	if (const auto* m = event.getIf<sf::Event::MouseMoved>()) {
		sf::Vector2f pos{static_cast<float>(m->position.x), static_cast<float>(m->position.y)};
		_hover = (pos.x > theme::PANEL_W) ? theme::toBoard(pos.x, pos.y) : sf::Vector2i{-1, -1};
	}

	if (const auto* m = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (m->button != sf::Mouse::Button::Left)
			return;
		const float mx = static_cast<float>(m->position.x);
		const float my = static_cast<float>(m->position.y);
		const float pw = theme::PANEL_W;

		// Back / reset — always active
		if (mx < 80.f && my < 40.f) {
			_ctx.screenManager.pop();
			return;
		}

		if (!_gameStarted) {
			// settings panel click detection — mirrors drawSettingsPanel layout
			float y = PANEL_START_Y;

			// Mode selector
			if (my >= y && my < y + ROW_HEIGHT && mx < pw) {
				int dir = hitLeftArrow(mx, pw) ? -1 : hitRightArrow(mx, pw) ? +1 : 0;
				if (dir)
					cycleMode(_mode, dir);
			}
			y += ROW_HEIGHT + 12.f; // gap before Start button
			if (my >= y && my < y + 46.f && mx < pw)
				startGame();

		} else {
			// in-game panel
			// New Game button (fixed at bottom of panel)
			if (mx < theme::PANEL_W && my > 640.f && my < 680.f) {
				resetGame();
				return;
			}
			if (_mode == GameMode::HvH && mx >= SUGGEST_BTN_X && mx < SUGGEST_BTN_X + SUGGEST_BTN_W &&
			    my >= SUGGEST_BTN_Y && my < SUGGEST_BTN_Y + SUGGEST_BTN_H && !_state.gameOver) {
				requestSuggestion();
				return;
			}
			// Board click
			if (mx > theme::PANEL_W && !_state.gameOver && isHumanTurn()) {
				auto bc = theme::toBoard(mx, my);
				if (bc.x >= 0 && _state.isLegal({bc.x, bc.y}))
					applyBoardClick(bc.x, bc.y);
			}
		}
	}
}

// Update

void PlayScreen::update(float dt) {
	if (!_gameStarted || _state.gameOver)
		return;
	tickEngine(dt);
}

void PlayScreen::tickEngine(float dt) {
	if (_engineThinking)
		_engineTimerSec += dt;

	auto processEngine = [&](EngineProcess* eng) {
		if (!eng || !eng->isRunning())
			return;
		while (eng->hasResponse())
			parseEngineResponse(eng->readResponse(), eng);
	};
	processEngine(_engineBlack.get());
	processEngine(_engineWhite.get());

	if (_hintEngine && !_hintEngine->isRunning()) {
		_hintPending = false;
		_hintEngineReady = false;
		if (_hintStatus.empty())
			_hintStatus = "Suggestion engine unavailable";
	}
	if (_hintEngine && _hintEngine->isRunning()) {
		while (_hintEngine->hasResponse())
			parseHintResponse(_hintEngine->readResponse());
	}

	if (!_engineThinking && isEngineTurn() && !_state.gameOver) {
		EngineProcess* eng =
		    (_state.currentPlayer == Player::Black) ? _engineBlack.get() : _engineWhite.get();
		if (eng && eng->isRunning()) {
			using namespace protocol;
			if (!_state.moveHistory.empty()) {
				const auto& last = _state.moveHistory.back();
				eng->send(serialize(GUICommand{TurnCmd{last.x, last.y}}));
				if (!_pendingCaptures.empty()) {
					RemovedCmd rm;
					for (const auto& c : _pendingCaptures)
						rm.stones.push_back({c.x, c.y});
					eng->send(serialize(
					    GUICommand{CapturesCmd{_state.blackCaptures, _state.whiteCaptures}}));
					eng->send(serialize(GUICommand{rm}));
					_pendingCaptures.clear();
				}
			} else {
				eng->send(serialize(GUICommand{BeginCmd{}}));
			}
			_engineThinking = true;
			_engineTimerSec = 0.f;
			_engineStatus = "Thinking…";
			_candidates.clear();
		} else {
			_engineStatus = "Engine not available";
		}
	}
}

void PlayScreen::parseEngineResponse(const std::string& line, EngineProcess* /*src*/) {
	auto result = protocol::parseResponse(line);
	if (!result)
		return; // unparseable line — ignore

	if (const auto* m = std::get_if<protocol::MoveResponse>(&*result)) {
		_engineThinking = false;
		_engineStatus = std::format("{:.3f}s", _engineTimerSec);
		if (!_state.isLegal({m->x, m->y})) {
			_statusMsg = "Engine returned illegal move!";
			return;
		}
		_pendingCaptures = _state.applyMove({m->x, m->y});
		_moveThinkMs.push_back(_pendingEngineThinkMs);
		_pendingEngineThinkMs = 0;
		if (_state.gameOver) {
			_statusMsg = std::format("{} wins by {}!",
			                         playerName(_state.winner),
			                         toString(_state.endReason));
			saveCompletedGame();
		}
	} else if (const auto* msg = std::get_if<protocol::MsgResponse>(&*result)) {
		// Parse engine self-reported think time: "think_ms=NNN"
		if (msg->text.rfind("think_ms=", 0) == 0) {
			try {
				_pendingEngineThinkMs = std::stoi(msg->text.substr(9));
			} catch (...) {}
		} else if (msg->text.rfind("depth=", 0) == 0) {
			try {
				_lastEngineDepth = std::stoi(msg->text.substr(6));
			} catch (...) {}
		} else if (msg->text.rfind("nodes=", 0) == 0) {
			try {
				_lastEngineNodes = std::stoi(msg->text.substr(6));
			} catch (...) {}
		} else {
			_engineStatus = msg->text;
		}
	} else if (const auto* err = std::get_if<protocol::ErrorResponse>(&*result)) {
		if (!err->message.empty())
			_statusMsg = std::format("Engine: {}", err->message);
		_engineThinking = false;
	} else if (const auto* cands = std::get_if<protocol::CandidatesResponse>(&*result)) {
		_candidates = cands->candidates;
	}
	// OKResponse, UnknownResponse — silently ignored
}

bool PlayScreen::ensureHintEngine() {
	if (_mode != GameMode::HvH)
		return false;
	if (_hintEngine && _hintEngine->isRunning())
		return true;

	const std::string path = findEnginePath();
	if (path.empty()) {
		_hintStatus = "GomokuEngine not found";
		return false;
	}

	_hintEngine = std::make_unique<EngineProcess>();
	if (!_hintEngine->launch(path)) {
		_hintEngine.reset();
		_hintStatus = "Suggestion engine launch failed";
		return false;
	}

	using namespace protocol;
	_hintEngine->send(serialize(GUICommand{StartCmd{19}}));
	_hintEngine->send(serialize(GUICommand{InfoCmd{"timeout_turn", "480"}}));
	_hintEngine->send(serialize(GUICommand{InfoCmd{"max_depth", "10"}}));
	_hintEngine->send(serialize(GUICommand{InfoCmd{"max_memory", "0"}}));
	_hintEngineReady = false;
	_hintPending = false;
	_hintStatus = "Preparing suggestion engine";
	return true;
}

void PlayScreen::requestSuggestion() {
	if (_mode != GameMode::HvH || _state.gameOver || _hintPending)
		return;
	clearSuggestion();
	if (!ensureHintEngine())
		return;
	if (!_hintEngineReady) {
		_hintStatus = "Preparing suggestion engine";
		return;
	}

	_hintEngine->send(protocol::serialize(protocol::GUICommand{buildBoardCommand(_state)}));
	_hintPending = true;
	_hintStatus = "Analysing...";
}

void PlayScreen::clearSuggestion() {
	_suggestedMove.reset();
	_hintPending = false;
	if (_hintStatus == "Suggestion ready")
		_hintStatus.clear();
}

void PlayScreen::parseHintResponse(const std::string& line) {
	auto result = protocol::parseResponse(line);
	if (!result) {
		_hintPending = false;
		_hintStatus = "Suggestion engine error";
		return;
	}

	std::visit(
	    [this](const auto& resp) {
		    using T = std::decay_t<decltype(resp)>;
		    if constexpr (std::is_same_v<T, protocol::OKResponse>) {
			    _hintEngineReady = true;
			    if (!_hintPending && _suggestedMove.has_value() == false)
				    _hintStatus = "Suggestion engine ready";
		    } else if constexpr (std::is_same_v<T, protocol::CandidatesResponse>) {
			    _hintPending = false;
			    _suggestedMove.reset();
			    if (!resp.candidates.empty()) {
				    Move best{resp.candidates.front().x, resp.candidates.front().y};
				    if (_state.isLegal(best)) {
					    _suggestedMove = best;
					    _hintStatus = "Suggestion ready";
				    } else {
					    _hintStatus = "Suggestion unavailable";
				    }
			    } else {
				    _hintStatus = "Suggestion unavailable";
			    }
		    } else if constexpr (std::is_same_v<T, protocol::ErrorResponse>) {
			    _hintPending = false;
			    _hintStatus =
			        resp.message.empty() ? "Suggestion engine error"
			                             : std::format("Suggestion: {}", resp.message);
		    } else if constexpr (std::is_same_v<T, protocol::UnknownResponse>) {
			    _hintPending = false;
			    _hintStatus = "Suggestion engine error";
		    } else {
			    // MoveResponse/MsgResponse are non-fatal here.
		    }
	    },
	    *result);
}

// Game control

bool PlayScreen::isHumanTurn() const {
	if (_state.gameOver)
		return false;
	if (_mode == GameMode::HvH)
		return true;
	if (_mode == GameMode::AIvAI)
		return false;
	return _state.currentPlayer == Player::Black; // HvAI: human = Black
}

bool PlayScreen::isEngineTurn() const {
	if (_state.gameOver)
		return false;
	if (_mode == GameMode::AIvAI)
		return true;
	if (_mode == GameMode::HvAI)
		return _state.currentPlayer == Player::White;
	return false;
}

void PlayScreen::startGame() {
	_state = GameState{};
	_gameStarted = true;
	_engineThinking = false;
	_engineTimerSec = 0.f;
	_statusMsg = "";
	_pendingCaptures.clear();
	_moveThinkMs.clear();
	_pendingEngineThinkMs = 0;
	_lastEngineDepth = 0;
	_lastEngineNodes = 0;
	_hintStatus.clear();
	clearSuggestion();

	if (_mode == GameMode::HvH) {
		_engineStatus = "";
		ensureHintEngine();
		return;
	}

	const std::string path = findEnginePath();
	if (path.empty()) {
		_engineStatus = "GomokuEngine not found";
		return;
	}

	auto launchEngine = [&](std::unique_ptr<EngineProcess>& eng) {
		eng = std::make_unique<EngineProcess>();
		if (!eng->launch(path)) {
			eng.reset();
			return false;
		}
		using namespace protocol;
		eng->send(serialize(GUICommand{StartCmd{19}}));
		eng->send(serialize(GUICommand{InfoCmd{"timeout_turn", "500"}}));
		eng->send(serialize(GUICommand{InfoCmd{"max_depth", "10"}}));
		return true;
	};

	if (_mode == GameMode::AIvAI) {
		bool okB = launchEngine(_engineBlack);
		bool okW = launchEngine(_engineWhite);
		bool ok = okB && okW;
		_engineStatus = ok ? "Engines ready" : "Engine launch failed";
	} else { // HvAI
		bool ok = launchEngine(_engineWhite);
		_engineStatus = ok ? "Engine ready" : "Engine launch failed";
	}
}

void PlayScreen::resetGame() {
	using namespace protocol;
	auto shutdownEngine = [](std::unique_ptr<EngineProcess>& eng) {
		if (!eng)
			return;
		if (eng->isRunning())
			eng->send(serialize(GUICommand{EndCmd{}}));
		eng->kill();
		eng.reset();
	};
	shutdownEngine(_engineBlack);
	shutdownEngine(_engineWhite);
	shutdownEngine(_hintEngine);
	_gameStarted = false;
	_state = GameState{};
	_hover = {-1, -1};
	_statusMsg = "";
	_engineStatus = "";
	_pendingCaptures.clear();
	_moveThinkMs.clear();
	_pendingEngineThinkMs = 0;
	_lastEngineDepth = 0;
	_lastEngineNodes = 0;
	_hintEngineReady = false;
	_hintStatus.clear();
	clearSuggestion();
}

void PlayScreen::applyBoardClick(int col, int row) {
	clearSuggestion();
	_pendingCaptures = _state.applyMove({col, row});
	_moveThinkMs.push_back(0); // human move — no think time
	if (_state.gameOver) {
		_statusMsg =
		    std::format("{} wins by {}!", playerName(_state.winner), toString(_state.endReason));
		saveCompletedGame();
	}
	// tickEngine picks up isEngineTurn() on the next frame and sends
	// TURN + CAPTURES + REMOVED in the correct order.
}

void PlayScreen::saveCompletedGame() {
	if (!_ctx.storage)
		return;

	// ISO 8601 date/time string.
	auto now = std::chrono::system_clock::now();
	std::time_t t = std::chrono::system_clock::to_time_t(now);
	char dateBuf[32];
	std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%dT%H:%M:%S", std::localtime(&t));

	const auto& history = _state.moveHistory;

	GameRecord rec;
	rec.date = dateBuf;
	rec.winner = std::string(playerName(_state.winner));
	rec.totalMoves = static_cast<int>(history.size());
	rec.blackCaptures = _state.blackCaptures;
	rec.whiteCaptures = _state.whiteCaptures;
	rec.algorithm = "Minimax";

	switch (_mode) {
	case GameMode::HvH:
		rec.mode = "HvH";
		break;
	case GameMode::HvAI:
		rec.mode = "HvAI";
		break;
	case GameMode::AIvAI:
		rec.mode = "AIvAI";
		break;
	}

	// Build move records. _moveThinkMs is parallel to history (same size if
	// the game ended normally; guard against any size mismatch).
	int totalEngineMs = 0;
	int engineMoveCount = 0;
	for (int i = 0; i < rec.totalMoves; ++i) {
		MoveRecord mr;
		mr.moveNumber = i + 1;
		mr.player = (i % 2 == 0) ? Player::Black : Player::White;
		mr.x = history[i].x;
		mr.y = history[i].y;
		mr.thinkMs = (i < static_cast<int>(_moveThinkMs.size())) ? _moveThinkMs[i] : 0;
		if (mr.thinkMs > 0) {
			totalEngineMs += mr.thinkMs;
			++engineMoveCount;
		}
		rec.moves.push_back(mr);
	}
	rec.avgThinkMs =
	    engineMoveCount > 0 ? static_cast<double>(totalEngineMs) / engineMoveCount : 0.0;

	_ctx.storage->saveGame(rec); // ignore error — best-effort
}

// Rendering

void PlayScreen::render(sf::RenderWindow& window) {
	window.draw(theme::fillRect(0, 0, 1280, 720, theme::BG_DARK));
	drawPanel(window);

	if (_gameStarted) {
		drawBoard(window);
		drawStones(window);
		drawCandidates(window);
		drawSuggestion(window);
		drawHover(window);
		drawLastMoveMarker(window);
	} else {
		// Placeholder in the right area while on the settings screen
		auto hint =
		    theme::makeText(_ctx.font, "Configure settings and press Start", 17, theme::TEXT_DIM);
		auto hb = hint.getLocalBounds();
		float cx = theme::PANEL_W + (1280.f - theme::PANEL_W) / 2.f;
		hint.setPosition({cx - hb.size.x / 2.f - hb.position.x, 340.f});
		window.draw(hint);
	}
}

void PlayScreen::drawPanel(sf::RenderWindow& window) const {
	const float pw = theme::PANEL_W;
	window.draw(theme::fillRect(0, 0, pw, 720, theme::BG_MED));
	window.draw(theme::fillRect(pw, 0, 1, 720, theme::SEPARATOR));

	auto back = theme::makeText(_ctx.font, "< Back", 16, theme::TEXT_DIM);
	back.setPosition({10.f, 10.f});
	window.draw(back);

	if (!_gameStarted)
		drawSettingsPanel(window);
	else
		drawHUDPanel(window);
}

void PlayScreen::drawSettingsPanel(sf::RenderWindow& window) const {
	const float pw = theme::PANEL_W;
	float y = PANEL_START_Y;

	drawArrowSelector(window, _ctx.font, y, "Mode", modeName(_mode), pw);
	y += ROW_HEIGHT + 12.f;
	window.draw(theme::hLine(16.f, y - 6.f, pw - 32.f));

	// Start Game button
	window.draw(
	    theme::outlineRect(pw / 2.f - 100.f, y, 200.f, 46.f, theme::ACCENT, theme::ACCENT_DIM));
	auto sl = theme::makeText(_ctx.font, "Start Game", 20, theme::BG_DARK);
	auto sb = sl.getLocalBounds();
	sl.setPosition(
	    {pw / 2.f - sb.size.x / 2.f - sb.position.x, y + (46.f - sb.size.y) / 2.f - sb.position.y});
	window.draw(sl);
}

void PlayScreen::drawHUDPanel(sf::RenderWindow& window) const {
	const float pw = theme::PANEL_W;
	float y = 60.f;

	// Current player indicator
	{
		sf::Color sc =
		    (_state.currentPlayer == Player::Black) ? theme::BLACK_STONE : theme::WHITE_STONE;
		sf::CircleShape dot(10.f);
		dot.setFillColor(sc);
		dot.setOutlineColor(theme::SEPARATOR);
		dot.setOutlineThickness(1.f);
		dot.setPosition({16.f, y + 2.f});
		window.draw(dot);

		auto tp = theme::makeText(_ctx.font,
		                          std::string(playerName(_state.currentPlayer)) +
		                              (_state.gameOver ? " — Game over" : "'s turn"),
		                          16,
		                          theme::TEXT);
		tp.setPosition({40.f, y});
		window.draw(tp);
	}
	y += 36.f;
	window.draw(theme::hLine(16.f, y, pw - 32.f));
	y += 12.f;

	// Capture counts
	auto capLine = [&](const char* name, int caps, sf::Color stone) {
		sf::CircleShape dot(8.f);
		dot.setFillColor(stone);
		dot.setOutlineColor(theme::SEPARATOR);
		dot.setOutlineThickness(1.f);
		dot.setPosition({16.f, y + 2.f});
		window.draw(dot);
		auto t = theme::makeText(_ctx.font,
		                         std::format("{}: {} pair{}", name, caps, caps == 1 ? "" : "s"),
		                         15,
		                         theme::TEXT);
		t.setPosition({36.f, y});
		window.draw(t);
		y += 28.f;
	};
	capLine("Black", _state.blackCaptures, theme::BLACK_STONE);
	capLine("White", _state.whiteCaptures, theme::WHITE_STONE);

	y += 8.f;
	window.draw(theme::hLine(16.f, y, pw - 32.f));
	y += 16.f;

	// AI Timer + search depth (mandatory display)
	if (_mode != GameMode::HvH) {
		auto timerLabel = theme::makeText(_ctx.font, "AI Timer", 13, theme::TEXT_DIM);
		timerLabel.setPosition({16.f, y});
		window.draw(timerLabel);
		y += 20.f;

		std::string timerStr = _engineThinking ? std::format("{:.3f}s", _engineTimerSec)
		                                       : (_engineStatus.empty() ? "—" : _engineStatus);
		auto tv = theme::makeText(_ctx.font,
		                          timerStr,
		                          28,
		                          _engineThinking ? theme::TEXT_WARN : theme::TEXT);
		tv.setPosition({16.f, y});
		window.draw(tv);
		y += 36.f;

		// Max depth searched + node count — shown below the timer value
		std::string depthStr =
		    _lastEngineDepth > 0 ? std::format("depth {}", _lastEngineDepth) : "depth —";
		auto dv = theme::makeText(_ctx.font, depthStr, 14, theme::TEXT_DIM);
		dv.setPosition({16.f, y});
		window.draw(dv);
		y += 18.f;

		std::string nodeStr =
		    _lastEngineNodes > 0 ? std::format("{} nodes", _lastEngineNodes) : "nodes —";
		auto nv = theme::makeText(_ctx.font, nodeStr, 13, theme::TEXT_DIM);
		nv.setPosition({16.f, y});
		window.draw(nv);
		y += 18.f;

		window.draw(theme::hLine(16.f, y, pw - 32.f));
		y += 12.f;
	}

	// Config summary line
	{
		auto info = theme::makeText(_ctx.font, modeName(_mode), 13, theme::TEXT_DIM);
		info.setPosition({10.f, y});
		window.draw(info);
		y += 20.f;
	}

	// Status message (win/illegal move)
	if (!_statusMsg.empty()) {
		auto sm = theme::makeText(_ctx.font, _statusMsg, 15, theme::ACCENT);
		auto sb = sm.getLocalBounds();
		sm.setPosition({(pw - sb.size.x) / 2.f - sb.position.x, 560.f});
		window.draw(sm);
	}

	if (_mode == GameMode::HvH) {
		sf::Color border = _hintPending ? theme::ACCENT : theme::SEPARATOR;
		window.draw(theme::outlineRect(
		    SUGGEST_BTN_X, SUGGEST_BTN_Y, SUGGEST_BTN_W, SUGGEST_BTN_H, theme::BG_LIGHT, border));
		auto label = theme::makeText(_ctx.font, "Suggest Move", 15, theme::TEXT);
		auto lb = label.getLocalBounds();
		label.setPosition({SUGGEST_BTN_X + (SUGGEST_BTN_W - lb.size.x) / 2.f - lb.position.x,
		                   SUGGEST_BTN_Y + (SUGGEST_BTN_H - lb.size.y) / 2.f - lb.position.y});
		window.draw(label);

		std::string hintLine = _hintStatus.empty() ? "Need a nudge? Ask for a move." : _hintStatus;
		auto hintText = theme::makeText(_ctx.font, hintLine, 13, theme::TEXT_DIM);
		hintText.setPosition({16.f, 606.f});
		window.draw(hintText);
	}

	// New Game button
	window.draw(
	    theme::outlineRect(pw / 2.f - 80.f, 640.f, 160.f, 40.f, theme::BG_LIGHT, theme::SEPARATOR));
	auto ng = theme::makeText(_ctx.font, "New Game", 16, theme::TEXT);
	auto nb = ng.getLocalBounds();
	ng.setPosition({pw / 2.f - nb.size.x / 2.f - nb.position.x,
	                640.f + (40.f - nb.size.y) / 2.f - nb.position.y});
	window.draw(ng);
}

void PlayScreen::drawBoard(sf::RenderWindow& window) const {
	using namespace theme;

	window.draw(fillRect(
	    BOARD_X - CELL, BOARD_Y - CELL, BOARD_W + 2.f * CELL, BOARD_W + 2.f * CELL, BOARD_BG));

	for (int i = 0; i < 19; ++i) {
		float x = BOARD_X + i * CELL;
		sf::RectangleShape line{{1.f, BOARD_W}};
		line.setPosition({x, BOARD_Y});
		line.setFillColor(BOARD_LINE);
		window.draw(line);
	}
	for (int i = 0; i < 19; ++i) {
		float y = BOARD_Y + i * CELL;
		sf::RectangleShape line{{BOARD_W, 1.f}};
		line.setPosition({BOARD_X, y});
		line.setFillColor(BOARD_LINE);
		window.draw(line);
	}

	for (const auto& sp : STAR_POINTS) {
		sf::CircleShape dot(3.5f);
		dot.setFillColor(STAR_POINT);
		auto p = toPixel(sp[0], sp[1]);
		dot.setPosition({p.x - 3.5f, p.y - 3.5f});
		window.draw(dot);
	}
}

void PlayScreen::drawStones(sf::RenderWindow& window) const {
	const auto& board = _state.board;
	for (int y = 0; y < 19; ++y) {
		for (int x = 0; x < 19; ++x) {
			Player p = board(x, y);
			if (p == Player::None)
				continue;

			auto px = theme::toPixel(x, y);
			sf::Color col = (p == Player::Black) ? theme::BLACK_STONE : theme::WHITE_STONE;
			sf::Color out = (p == Player::Black) ? sf::Color{60, 60, 60} : sf::Color{80, 80, 80};

			sf::CircleShape shadow(theme::STONE_R + 1.f);
			shadow.setFillColor(theme::STONE_SHADOW);
			shadow.setPosition({px.x - theme::STONE_R + 1.f, px.y - theme::STONE_R + 2.f});
			window.draw(shadow);

			sf::CircleShape stone(theme::STONE_R);
			stone.setFillColor(col);
			stone.setOutlineColor(out);
			stone.setOutlineThickness(1.f);
			stone.setPosition({px.x - theme::STONE_R, px.y - theme::STONE_R});
			window.draw(stone);
		}
	}
}

void PlayScreen::drawHover(sf::RenderWindow& window) const {
	if (_state.gameOver || !isHumanTurn())
		return;
	if (_hover.x < 0 || !_state.isLegal({_hover.x, _hover.y}))
		return;

	sf::Color hc = (_state.currentPlayer == Player::Black) ? theme::HOVER_BLK : theme::HOVER_WHT;
	sf::CircleShape stone(theme::STONE_R);
	stone.setFillColor(hc);
	auto px = theme::toPixel(_hover.x, _hover.y);
	stone.setPosition({px.x - theme::STONE_R, px.y - theme::STONE_R});
	window.draw(stone);
}

void PlayScreen::drawSuggestion(sf::RenderWindow& window) const {
	if (!_suggestedMove.has_value())
		return;
	const Move& move = *_suggestedMove;
	if (!_state.board.isEmpty(move.x, move.y))
		return;

	auto px = theme::toPixel(move.x, move.y);
	sf::CircleShape overlay(theme::STONE_R - 2.f);
	overlay.setFillColor(theme::CANDIDATE);
	overlay.setPosition({px.x - theme::STONE_R + 2.f, px.y - theme::STONE_R + 2.f});
	window.draw(overlay);

	auto label = theme::makeText(_ctx.font, "?", 16, theme::BG_DARK);
	auto lb = label.getLocalBounds();
	label.setPosition(
	    {px.x - lb.size.x / 2.f - lb.position.x, px.y - lb.size.y / 2.f - lb.position.y});
	window.draw(label);
}

void PlayScreen::drawCandidates(sf::RenderWindow& window) const {
	if (_mode != GameMode::AIvAI || _candidates.empty())
		return;
	for (const auto& c : _candidates) {
		if (!_state.board.isEmpty(c.x, c.y))
			continue;
		auto px = theme::toPixel(c.x, c.y);

		sf::CircleShape overlay(theme::STONE_R - 2.f);
		overlay.setFillColor(theme::CANDIDATE);
		overlay.setPosition({px.x - theme::STONE_R + 2.f, px.y - theme::STONE_R + 2.f});
		window.draw(overlay);

		auto label = theme::makeText(_ctx.font, std::format("{:.0f}", static_cast<float>(c.score)), 10, theme::BG_DARK);
		auto lb = label.getLocalBounds();
		label.setPosition(
		    {px.x - lb.size.x / 2.f - lb.position.x, px.y - lb.size.y / 2.f - lb.position.y});
		window.draw(label);
	}
}

void PlayScreen::drawLastMoveMarker(sf::RenderWindow& window) const {
	if (_state.moveHistory.empty())
		return;
	const auto& last = _state.moveHistory.back();
	auto px = theme::toPixel(last.x, last.y);

	sf::RectangleShape hline{{8.f, 1.f}};
	hline.setFillColor(theme::TEXT_WARN);
	hline.setPosition({px.x - 4.f, px.y});
	window.draw(hline);

	sf::RectangleShape vline{{1.f, 8.f}};
	vline.setFillColor(theme::TEXT_WARN);
	vline.setPosition({px.x, px.y - 4.f});
	window.draw(vline);
}

} // namespace gomoku
