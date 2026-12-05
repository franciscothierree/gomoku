#include "screens/HistoryScreen.hpp"

#include "protocol/Parser.hpp"
#include "protocol/Serializer.hpp"
#include "screens/Theme.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Window/Event.hpp>
#include <algorithm>
#include "compat/format.hpp"

#ifndef GOMOKU_ENGINE_PATH
#define GOMOKU_ENGINE_PATH ""
#endif

namespace gomoku {

namespace {

constexpr int kReplayStarPoints[][2] =
    {{3, 3}, {9, 3}, {15, 3}, {3, 9}, {9, 9}, {15, 9}, {3, 15}, {9, 15}, {15, 15}};

} // namespace

HistoryScreen::HistoryScreen(AppContext ctx)
    : _ctx{ctx} {
	loadGames();
	using namespace protocol;
	if (_engine.launch(GOMOKU_ENGINE_PATH)) {
		_engine.send(protocol::serialize(protocol::GUICommand{protocol::StartCmd{19}}));
		// _engineReady set to true when we receive OK
	}
}

void HistoryScreen::loadGames() {
	if (!_ctx.storage) {
		_loadError = "Storage not available";
		return;
	}
	auto result = _ctx.storage->loadAllGames();
	if (result)
		_games = std::move(*result);
	else
		_loadError = result.error();
}

// Input

void HistoryScreen::handleEvent(const sf::Event& event) {
	if (const auto* m = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (m->button != sf::Mouse::Button::Left)
			return;
		float mx = static_cast<float>(m->position.x);
		float my = static_cast<float>(m->position.y);

		// Back button
		if (mx < 80.f && my < 40.f) {
			if (_replayMode)
				exitReplay();
			else
				_ctx.screenManager.pop();
			return;
		}

		if (!_replayMode) {
			// List entry click
			float listY = 60.f;
			int visIdx = static_cast<int>((my - listY) / ENTRY_H);
			int absIdx = visIdx + _scrollOffset;
			if (visIdx >= 0 && absIdx < static_cast<int>(_games.size()) && my > listY &&
			    my < listY + VISIBLE_N * ENTRY_H)
				enterReplay(absIdx);
		} else {
			// Replay controls — centred at y≈650
			constexpr float cy = 650.f;
			constexpr float bw = 80.f, bh = 36.f, gap = 8.f;
			float totalW = 4.f * bw + 3.f * gap;
			float startX = (1280.f - totalW) / 2.f;

			if (my > cy - bh / 2.f && my < cy + bh / 2.f) {
				if (mx > startX && mx < startX + bw)
					jumpToStart();
				else if (mx > startX + bw + gap && mx < startX + 2 * bw + gap)
					stepBackward();
				else if (mx > startX + 2 * (bw + gap) && mx < startX + 3 * bw + 2 * gap)
					stepForward();
				else if (mx > startX + 3 * (bw + gap) && mx < startX + 4 * bw + 3 * gap)
					jumpToEnd();
			}
		}
	}

	if (const auto* w = event.getIf<sf::Event::MouseWheelScrolled>()) {
		if (!_replayMode) {
			_scrollOffset -= static_cast<int>(w->delta);
			int maxOff = std::max(0, static_cast<int>(_games.size()) - VISIBLE_N);
			_scrollOffset = std::clamp(_scrollOffset, 0, maxOff);
		}
	}

	if (const auto* k = event.getIf<sf::Event::KeyPressed>()) {
		if (_replayMode) {
			if (k->code == sf::Keyboard::Key::Right)
				stepForward();
			if (k->code == sf::Keyboard::Key::Left)
				stepBackward();
			if (k->code == sf::Keyboard::Key::Home)
				jumpToStart();
			if (k->code == sf::Keyboard::Key::End)
				jumpToEnd();
			if (k->code == sf::Keyboard::Key::Escape)
				exitReplay();
		}
	}
}

void HistoryScreen::update(float /*dt*/) {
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
				    _replayCandidates = r.candidates;
				    _awaitingCandidates = false;
			    }
			    // MoveResponse, MsgResponse, etc. — silently ignored
		    },
		    *result);
	}
}

// Replay logic

void HistoryScreen::enterReplay(int idx) {
	auto result = _ctx.storage
	                  ? _ctx.storage->loadGame(_games[idx].id)
	                  : std::expected<GameRecord, std::string>{std::unexpected("no storage")};
	if (!result)
		return;
	_replayRecord = std::move(*result);
	_replayStep = 0;
	_replayState = GameState{};
	_replayCandidates = {};
	_replayMode = true;
}

void HistoryScreen::exitReplay() {
	_replayMode = false;
}

void HistoryScreen::rebuildReplayState() {
	_replayState = GameState{};
	int limit = std::min(_replayStep, static_cast<int>(_replayRecord.moves.size()));
	for (int i = 0; i < limit; ++i) {
		const auto& mr = _replayRecord.moves[static_cast<std::size_t>(i)];
		_replayState.applyMove({mr.x, mr.y});
	}
}

void HistoryScreen::requestReplayAnalysis() {
	if (!_engineReady || _awaitingCandidates || _replayState.gameOver)
		return;

	_replayCandidates.clear();

	protocol::BoardCmd board;
	const auto& hist = _replayState.moveHistory;
	for (std::size_t i = 0; i < hist.size(); ++i)
		board.entries.push_back({hist[i].x, hist[i].y, (i % 2 == 0) ? 1 : 2});
	_engine.send(protocol::serialize(protocol::GUICommand{board}));
	_awaitingCandidates = true;
}

void HistoryScreen::stepForward() {
	if (_replayStep < static_cast<int>(_replayRecord.moves.size())) {
		++_replayStep;
		rebuildReplayState();
		requestReplayAnalysis();
	}
}

void HistoryScreen::stepBackward() {
	if (_replayStep > 0) {
		--_replayStep;
		rebuildReplayState();
		requestReplayAnalysis();
	}
}

void HistoryScreen::jumpToStart() {
	_replayStep = 0;
	_replayState = GameState{};
	_replayCandidates = {};
	_awaitingCandidates = false;
}

void HistoryScreen::jumpToEnd() {
	_replayStep = static_cast<int>(_replayRecord.moves.size());
	rebuildReplayState();
	requestReplayAnalysis();
}

// Rendering — list

void HistoryScreen::render(sf::RenderWindow& window) {
	window.draw(theme::fillRect(0, 0, 1280, 720, theme::BG_DARK));

	if (_replayMode)
		renderReplay(window);
	else
		renderList(window);
}

void HistoryScreen::renderList(sf::RenderWindow& window) {
	// Header
	window.draw(theme::fillRect(0, 0, 1280, 50, theme::BG_MED));
	window.draw(theme::hLine(0, 50, 1280, theme::SEPARATOR));

	auto back = theme::makeText(_ctx.font, "< Back", 16, theme::TEXT_DIM);
	back.setPosition({10.f, 14.f});
	window.draw(back);

	auto title = theme::makeText(_ctx.font, "Game History", 22, theme::ACCENT);
	auto tb = title.getLocalBounds();
	title.setPosition({(1280.f - tb.size.x) / 2.f - tb.position.x, 12.f});
	window.draw(title);

	if (!_loadError.empty()) {
		auto err = theme::makeText(_ctx.font, _loadError, 16, theme::TEXT_WARN);
		err.setPosition({20.f, 80.f});
		window.draw(err);
		return;
	}

	if (_games.empty()) {
		auto empty = theme::makeText(_ctx.font, "No games recorded yet.", 18, theme::TEXT_DIM);
		auto eb = empty.getLocalBounds();
		empty.setPosition({(1280.f - eb.size.x) / 2.f - eb.position.x, 300.f});
		window.draw(empty);
		return;
	}

	// Column headers
	float y = 55.f;
	{
		auto hdr = theme::makeText(_ctx.font,
		                           "Date               Mode         Winner   Moves   Avg AI (ms)",
		                           13,
		                           theme::TEXT_DIM);
		hdr.setPosition({20.f, y});
		window.draw(hdr);
		y += 18.f;
		window.draw(theme::hLine(0, y, 1280, theme::SEPARATOR));
		y += 4.f;
	}

	int end = std::min(_scrollOffset + VISIBLE_N, static_cast<int>(_games.size()));
	for (int i = _scrollOffset; i < end; ++i) {
		const auto& g = _games[static_cast<std::size_t>(i)];
		bool sel = (i == _selectedIdx);
		sf::Color bg = sel ? theme::BG_LIGHT : (i % 2 == 0 ? theme::BG_DARK : theme::BG_MED);
		window.draw(theme::fillRect(0, y, 1280, ENTRY_H - 1.f, bg));

		// Winner dot
		sf::CircleShape dot(10.f);
		dot.setFillColor(g.winner == "Black"   ? theme::BLACK_STONE
		                 : g.winner == "White" ? theme::WHITE_STONE
		                                       : theme::TEXT_DIM);
		dot.setOutlineColor(theme::SEPARATOR);
		dot.setOutlineThickness(1.f);
		dot.setPosition({20.f, y + (ENTRY_H - 22.f) / 2.f});
		window.draw(dot);

		// Date + mode
		auto line1 =
		    theme::makeText(_ctx.font, std::format("{}  {}", g.date, g.mode), 15, theme::TEXT);
		line1.setPosition({48.f, y + 10.f});
		window.draw(line1);

		// Winner + stats
		auto line2 = theme::makeText(_ctx.font,
		                             std::format("{} wins  |  {} moves  |  {:.1f} ms avg",
		                                         g.winner,
		                                         g.totalMoves,
		                                         g.avgThinkMs),
		                             13,
		                             theme::TEXT_DIM);
		line2.setPosition({48.f, y + 34.f});
		window.draw(line2);

		window.draw(theme::hLine(0, y + ENTRY_H - 1.f, 1280, theme::SEPARATOR));
		y += ENTRY_H;
	}

	// Scroll hint
	if (static_cast<int>(_games.size()) > VISIBLE_N) {
		auto sh = theme::makeText(_ctx.font, "Scroll to see more", 12, theme::TEXT_DIM);
		sh.setPosition({20.f, 700.f});
		window.draw(sh);
	}
}

// Rendering — replay

void HistoryScreen::renderReplay(sf::RenderWindow& window) {
	// Header
	window.draw(theme::fillRect(0, 0, 1280, 50, theme::BG_MED));
	window.draw(theme::hLine(0, 50, 1280, theme::SEPARATOR));

	auto back = theme::makeText(_ctx.font, "< List", 16, theme::TEXT_DIM);
	back.setPosition({10.f, 14.f});
	window.draw(back);

	auto title =
	    theme::makeText(_ctx.font,
	                    std::format("Replay — {} | {}", _replayRecord.mode, _replayRecord.date),
	                    18,
	                    theme::ACCENT);
	title.setPosition({120.f, 14.f});
	window.draw(title);

	// Move indicator
	auto mv = theme::makeText(_ctx.font,
	                          std::format("Move {}/{}",
	                                      _replayStep,
	                                      static_cast<int>(_replayRecord.moves.size())),
	                          16,
	                          theme::TEXT);
	auto mb = mv.getLocalBounds();
	mv.setPosition({1280.f - mb.size.x - mb.position.x - 16.f, 14.f});
	window.draw(mv);

	// Board — centred below the header, scaled down
	constexpr float SCALE = 24.f / 36.f; // 24px cells → 432px board
	constexpr float BSIZE = 18.f * 24.f; // 432
	constexpr float BOX = BSIZE + 2.f * 24.f;
	constexpr float OX = (1280.f - BOX) / 2.f + 24.f;
	constexpr float OY = 70.f + 24.f;

	// Board background
	window.draw(theme::fillRect(OX - 24.f, OY - 24.f, BOX, BOX, theme::BOARD_BG));

	drawBoard(window, SCALE, OX, OY);
	drawStones(window, SCALE, OX, OY);
	drawReplayCandidates(window, SCALE, OX, OY);

	// Capture / winner info
	{
		float y = 590.f;
		auto info =
		    theme::makeText(_ctx.font,
		                    std::format("Black captures: {}   White captures: {}   Winner: {}",
		                                _replayState.blackCaptures,
		                                _replayState.whiteCaptures,
		                                _replayRecord.winner),
		                    14,
		                    theme::TEXT_DIM);
		auto ib = info.getLocalBounds();
		info.setPosition({(1280.f - ib.size.x) / 2.f - ib.position.x, y});
		window.draw(info);
	}

	// Replay controls
	constexpr float cy = 650.f;
	constexpr float bw = 80.f, bh = 36.f, gap = 8.f;
	float totalW = 4.f * bw + 3.f * gap;
	float sx = (1280.f - totalW) / 2.f;

	auto drawBtn = [&](float x, const char* label) {
		window.draw(theme::outlineRect(x, cy - bh / 2.f, bw, bh, theme::BG_MED, theme::SEPARATOR));
		auto t = theme::makeText(_ctx.font, label, 14, theme::TEXT);
		auto tb = t.getLocalBounds();
		t.setPosition(
		    {x + (bw - tb.size.x) / 2.f - tb.position.x, cy - tb.size.y / 2.f - tb.position.y});
		window.draw(t);
	};

	drawBtn(sx, "|<");
	drawBtn(sx + bw + gap, "<");
	drawBtn(sx + 2.f * (bw + gap), ">");
	drawBtn(sx + 3.f * (bw + gap), ">|");

	auto hint = theme::makeText(_ctx.font,
	                            "Arrow keys to step  |  Esc to return to list",
	                            12,
	                            theme::TEXT_DIM);
	auto hb = hint.getLocalBounds();
	hint.setPosition({(1280.f - hb.size.x) / 2.f - hb.position.x, 696.f});
	window.draw(hint);
}

void HistoryScreen::drawBoard(sf::RenderWindow& window, float scale, float ox, float oy) const {
	float cell = 36.f * scale;
	float bw = 18.f * cell;

	sf::Color lineCol{80, 55, 20};

	for (int i = 0; i < 19; ++i) {
		sf::RectangleShape vl{{1.f, bw}};
		vl.setPosition({ox + i * cell, oy});
		vl.setFillColor(lineCol);
		window.draw(vl);

		sf::RectangleShape hl{{bw, 1.f}};
		hl.setPosition({ox, oy + i * cell});
		hl.setFillColor(lineCol);
		window.draw(hl);
	}

	float r = 2.f;
	for (const auto& sp : kReplayStarPoints) {
		sf::CircleShape dot(r);
		dot.setFillColor({60, 40, 10});
		dot.setPosition({ox + sp[0] * cell - r, oy + sp[1] * cell - r});
		window.draw(dot);
	}
}

void HistoryScreen::drawStones(sf::RenderWindow& window, float scale, float ox, float oy) const {
	float cell = 36.f * scale;
	float sr = theme::STONE_R * scale;
	const auto& board = _replayState.board;

	for (int y = 0; y < 19; ++y) {
		for (int x = 0; x < 19; ++x) {
			Player p = board(x, y);
			if (p == Player::None)
				continue;
			sf::Color col = (p == Player::Black) ? theme::BLACK_STONE : theme::WHITE_STONE;
			sf::Color out = (p == Player::Black) ? sf::Color{60, 60, 60} : sf::Color{80, 80, 80};

			float px = ox + x * cell;
			float py = oy + y * cell;

			sf::CircleShape stone(sr);
			stone.setFillColor(col);
			stone.setOutlineColor(out);
			stone.setOutlineThickness(1.f);
			stone.setPosition({px - sr, py - sr});
			window.draw(stone);
		}
	}
}

void HistoryScreen::drawReplayCandidates(sf::RenderWindow& window,
                                         float scale,
                                         float ox,
                                         float oy) const {
	if (_replayCandidates.empty())
		return;

	float cell = 36.f * scale;
	float sr = (theme::STONE_R - 2.f) * scale;

	for (const auto& c : _replayCandidates) {
		if (!_replayState.board.isEmpty(c.x, c.y))
			continue;

		float px = ox + c.x * cell;
		float py = oy + c.y * cell;

		sf::CircleShape overlay(sr);
		overlay.setFillColor(theme::CANDIDATE);
		overlay.setPosition({px - sr, py - sr});
		window.draw(overlay);

		auto label =
		    theme::makeText(_ctx.font, std::format("{}", c.score / 1000), 9, theme::BG_DARK);
		auto lb = label.getLocalBounds();
		label.setPosition(
		    {px - lb.size.x / 2.f - lb.position.x, py - lb.size.y / 2.f - lb.position.y});
		window.draw(label);
	}
}

} // namespace gomoku
