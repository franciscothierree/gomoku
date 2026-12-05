#include "screens/AnalysisScreen.hpp"

#include "protocol/Command.hpp"
#include "protocol/Parser.hpp"
#include "protocol/Serializer.hpp"
#include "screens/Theme.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Window/Event.hpp>
#include "compat/format.hpp"

#ifndef GOMOKU_ENGINE_PATH
#define GOMOKU_ENGINE_PATH ""
#endif

namespace gomoku {

namespace {

constexpr int kStarPoints[][2] =
    {{3, 3}, {9, 3}, {15, 3}, {3, 9}, {9, 9}, {15, 9}, {3, 15}, {9, 15}, {15, 15}};

} // namespace

AnalysisScreen::AnalysisScreen(AppContext ctx)
    : _ctx{ctx} {
	using namespace protocol;
	if (_engine.launch(GOMOKU_ENGINE_PATH)) {
		_engine.send(serialize(protocol::GUICommand{protocol::StartCmd{19}}));
		// _engineReady set to true when we receive OK
	}
}

// Input

void AnalysisScreen::handleEvent(const sf::Event& event) {
	if (const auto* m = event.getIf<sf::Event::MouseMoved>()) {
		auto pos =
		    sf::Vector2f{static_cast<float>(m->position.x), static_cast<float>(m->position.y)};
		_hover = (pos.x > theme::PANEL_W) ? theme::toBoard(pos.x, pos.y) : sf::Vector2i{-1, -1};
	}

	if (const auto* m = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (m->button != sf::Mouse::Button::Left)
			return;
		float mx = static_cast<float>(m->position.x);
		float my = static_cast<float>(m->position.y);

		// Back button
		if (mx < 80.f && my < 40.f) {
			_ctx.screenManager.pop();
			return;
		}

		// Undo button (x=16–136, y=80–116)
		if (mx >= 16.f && mx < 136.f && my > 80.f && my < 116.f) {
			undoLastMove();
			return;
		}

		// Reset button (x=150–270, y=80–116)
		if (mx >= 150.f && mx < 270.f && my > 80.f && my < 116.f) {
			_state = GameState{};
			_candidates = {};
			_statusMsg = "";
			_awaitingCandidates = false;
			return;
		}

		// Board click
		if (mx > theme::PANEL_W && !_state.gameOver) {
			auto bc = theme::toBoard(mx, my);
			if (bc.x >= 0 && _state.isLegal({bc.x, bc.y}))
				applyClick(bc.x, bc.y);
		}
	}
}

// Update

void AnalysisScreen::update(float /*dt*/) {
	using namespace protocol;
	while (_engine.hasResponse()) {
		auto line = _engine.readResponse();
		auto result = parseResponse(line);
		if (!result)
			continue;
		std::visit(
		    [this](const auto& r) {
			    using T = std::decay_t<decltype(r)>;
			    if constexpr (std::is_same_v<T, OKResponse>) {
				    _engineReady = true;
				    _awaitingCandidates = false;
			    } else if constexpr (std::is_same_v<T, CandidatesResponse>) {
				    _candidates.clear();
				    for (const auto& c : r.candidates)
					    _candidates.push_back({c.x, c.y, static_cast<float>(c.score)});
				    _awaitingCandidates = false;
				    if (_statusMsg == "Analysing...")
					    _statusMsg.clear();
			    }
			    // MoveResponse, MsgResponse, etc. — silently ignored in analysis mode
		    },
		    *result);
	}
}

// Game logic

void AnalysisScreen::applyClick(int col, int row) {
	_state.applyMove({col, row});
	_candidates = {}; // clear stale candidates

	if (_state.gameOver) {
		_statusMsg =
		    std::format("{} wins by {}!", playerName(_state.winner), toString(_state.endReason));
		return;
	}

	// Send full board history to the engine for candidate analysis.
	if (_engineReady && !_awaitingCandidates) {
		protocol::BoardCmd board;
		const auto& hist = _state.moveHistory;
		for (std::size_t i = 0; i < hist.size(); ++i)
			board.entries.push_back({hist[i].x, hist[i].y, (i % 2 == 0) ? 1 : 2});
		_engine.send(protocol::serialize(protocol::GUICommand{board}));
		_awaitingCandidates = true;
		_statusMsg = "Analysing...";
	}
}

void AnalysisScreen::undoLastMove() {
	// Replay from scratch up to (n-1) moves — simple but correct.
	if (_state.moveHistory.empty())
		return;
	auto history = _state.moveHistory;
	history.pop_back();
	_state = GameState{};
	_candidates = {};
	_statusMsg = "";
	for (const auto& mv : history)
		_state.applyMove(mv);
}

// Rendering

void AnalysisScreen::render(sf::RenderWindow& window) {
	window.draw(theme::fillRect(0, 0, 1280, 720, theme::BG_DARK));
	drawPanel(window);
	drawBoard(window);
	drawStones(window);
	drawCandidates(window);
	drawHover(window);
	drawLastMoveMarker(window);
}

void AnalysisScreen::drawPanel(sf::RenderWindow& window) const {
	const float pw = theme::PANEL_W;
	window.draw(theme::fillRect(0, 0, pw, 720, theme::BG_MED));
	window.draw(theme::fillRect(pw, 0, 1, 720, theme::SEPARATOR));

	// Back button
	auto back = theme::makeText(_ctx.font, "< Back", 16, theme::TEXT_DIM);
	back.setPosition({10.f, 10.f});
	window.draw(back);

	// Title
	auto title = theme::makeText(_ctx.font, "Analysis Mode", 20, theme::ACCENT);
	title.setPosition({16.f, 40.f});
	window.draw(title);

	// Undo button
	window.draw(theme::outlineRect(16.f, 80.f, 120.f, 36.f, theme::BG_LIGHT, theme::SEPARATOR));
	auto undo = theme::makeText(_ctx.font, "Undo", 15, theme::TEXT);
	undo.setPosition({16.f + 30.f, 88.f});
	window.draw(undo);

	// Reset button
	window.draw(theme::outlineRect(150.f, 80.f, 120.f, 36.f, theme::BG_LIGHT, theme::SEPARATOR));
	auto rst = theme::makeText(_ctx.font, "Reset", 15, theme::TEXT);
	rst.setPosition({150.f + 28.f, 88.f});
	window.draw(rst);

	window.draw(theme::hLine(16.f, 168.f, pw - 32.f));

	// Turn indicator
	{
		float y = 180.f;
		sf::Color sc =
		    (_state.currentPlayer == Player::Black) ? theme::BLACK_STONE : theme::WHITE_STONE;
		sf::CircleShape dot(9.f);
		dot.setFillColor(sc);
		dot.setOutlineColor(theme::SEPARATOR);
		dot.setOutlineThickness(1.f);
		dot.setPosition({16.f, y + 2.f});
		window.draw(dot);

		auto tp = theme::makeText(_ctx.font,
		                          std::string(playerName(_state.currentPlayer)) +
		                              (_state.gameOver ? " — Game over" : " to play"),
		                          16,
		                          theme::TEXT);
		tp.setPosition({38.f, y});
		window.draw(tp);
	}

	// Captures
	{
		float y = 220.f;
		auto bc = theme::makeText(_ctx.font,
		                          std::format("Black captures: {}", _state.blackCaptures),
		                          14,
		                          theme::TEXT_DIM);
		bc.setPosition({16.f, y});
		window.draw(bc);
		y += 22.f;
		auto wc = theme::makeText(_ctx.font,
		                          std::format("White captures: {}", _state.whiteCaptures),
		                          14,
		                          theme::TEXT_DIM);
		wc.setPosition({16.f, y});
		window.draw(wc);
		y += 22.f;
		auto mv = theme::makeText(_ctx.font,
		                          std::format("Moves played: {}", _state.moveHistory.size()),
		                          14,
		                          theme::TEXT_DIM);
		mv.setPosition({16.f, y});
		window.draw(mv);
	}

	window.draw(theme::hLine(16.f, 296.f, pw - 32.f));

	// Candidate legend
	{
		auto leg = theme::makeText(_ctx.font, "Candidates (engine)", 13, theme::TEXT_DIM);
		leg.setPosition({16.f, 308.f});
		window.draw(leg);

		if (_candidates.empty()) {
			auto nc = theme::makeText(_ctx.font, "—", 13, theme::TEXT_DIM);
			nc.setPosition({16.f, 328.f});
			window.draw(nc);
		} else {
			float y = 328.f;
			for (std::size_t i = 0; i < _candidates.size() && i < 5; ++i) {
				const auto& c = _candidates[i];
				auto ct = theme::makeText(_ctx.font,
				                          std::format("({},{}) {:.1f}", c.x, c.y, c.score),
				                          13,
				                          theme::TEXT_DIM);
				ct.setPosition({16.f, y});
				window.draw(ct);
				y += 18.f;
			}
		}
	}

	// Status
	if (!_statusMsg.empty()) {
		auto sm = theme::makeText(_ctx.font, _statusMsg, 16, theme::ACCENT);
		sm.setPosition({16.f, 580.f});
		window.draw(sm);
	}
}

void AnalysisScreen::drawBoard(sf::RenderWindow& window) const {
	using namespace theme;
	window.draw(fillRect(
	    BOARD_X - CELL, BOARD_Y - CELL, BOARD_W + 2.f * CELL, BOARD_W + 2.f * CELL, BOARD_BG));

	for (int i = 0; i < 19; ++i) {
		sf::RectangleShape vl{{1.f, BOARD_W}};
		vl.setPosition({BOARD_X + i * CELL, BOARD_Y});
		vl.setFillColor(BOARD_LINE);
		window.draw(vl);

		sf::RectangleShape hl{{BOARD_W, 1.f}};
		hl.setPosition({BOARD_X, BOARD_Y + i * CELL});
		hl.setFillColor(BOARD_LINE);
		window.draw(hl);
	}

	for (const auto& sp : kStarPoints) {
		sf::CircleShape dot(3.5f);
		dot.setFillColor(STAR_POINT);
		auto p = toPixel(sp[0], sp[1]);
		dot.setPosition({p.x - 3.5f, p.y - 3.5f});
		window.draw(dot);
	}
}

void AnalysisScreen::drawStones(sf::RenderWindow& window) const {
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

void AnalysisScreen::drawHover(sf::RenderWindow& window) const {
	if (_state.gameOver || _hover.x < 0)
		return;
	if (!_state.isLegal({_hover.x, _hover.y}))
		return;
	sf::Color hc = (_state.currentPlayer == Player::Black) ? theme::HOVER_BLK : theme::HOVER_WHT;
	sf::CircleShape stone(theme::STONE_R);
	stone.setFillColor(hc);
	auto px = theme::toPixel(_hover.x, _hover.y);
	stone.setPosition({px.x - theme::STONE_R, px.y - theme::STONE_R});
	window.draw(stone);
}

void AnalysisScreen::drawCandidates(sf::RenderWindow& window) const {
	for (const auto& c : _candidates) {
		if (!_state.board.isEmpty(c.x, c.y))
			continue;
		auto px = theme::toPixel(c.x, c.y);

		sf::CircleShape overlay(theme::STONE_R - 2.f);
		overlay.setFillColor(theme::CANDIDATE);
		overlay.setPosition({px.x - theme::STONE_R + 2.f, px.y - theme::STONE_R + 2.f});
		window.draw(overlay);

		auto label = theme::makeText(_ctx.font, std::format("{:.0f}", c.score), 10, theme::BG_DARK);
		auto lb = label.getLocalBounds();
		label.setPosition(
		    {px.x - lb.size.x / 2.f - lb.position.x, px.y - lb.size.y / 2.f - lb.position.y});
		window.draw(label);
	}
}

void AnalysisScreen::drawLastMoveMarker(sf::RenderWindow& window) const {
	if (_state.moveHistory.empty())
		return;
	const auto& last = _state.moveHistory.back();
	auto px = theme::toPixel(last.x, last.y);

	sf::RectangleShape h{{8.f, 1.f}};
	h.setFillColor(theme::TEXT_WARN);
	h.setPosition({px.x - 4.f, px.y});
	window.draw(h);

	sf::RectangleShape v{{1.f, 8.f}};
	v.setFillColor(theme::TEXT_WARN);
	v.setPosition({px.x, px.y - 4.f});
	window.draw(v);
}

} // namespace gomoku
