#pragma once

#include "app/App.hpp"
#include "app/EngineProcess.hpp"
#include "app/IScreen.hpp"
#include "core/GameRecord.hpp"
#include "core/GameState.hpp"
#include "protocol/Command.hpp"

#include <string>
#include <vector>

namespace gomoku {

class HistoryScreen : public IScreen {
  public:
	explicit HistoryScreen(AppContext ctx);

	void handleEvent(const sf::Event& event) override;
	void update(float dt) override;
	void render(sf::RenderWindow& window) override;

  private:
	AppContext _ctx;

	// --- List mode ---
	std::vector<GameRecord> _games{};
	int _selectedIdx{-1};
	int _scrollOffset{0}; // first visible game index
	std::string _loadError{};

	// --- Replay mode ---
	bool _replayMode{false};
	GameRecord _replayRecord{};
	GameState _replayState{};
	int _replayStep{0}; // how many moves applied

	// Engine for replay analysis.
	EngineProcess _engine{};
	bool _engineReady{false};
	bool _awaitingCandidates{false};
	std::vector<protocol::Candidate> _replayCandidates{};

	static constexpr float ENTRY_H = 72.f;
	static constexpr int VISIBLE_N = 9;

	void loadGames();
	void enterReplay(int idx);
	void exitReplay();
	void stepForward();
	void stepBackward();
	void jumpToStart();
	void jumpToEnd();

	void rebuildReplayState();

	// Send current replayState_ to engine for candidate analysis.
	void requestReplayAnalysis();

	void renderList(sf::RenderWindow& window);
	void renderReplay(sf::RenderWindow& window);
	void drawBoard(sf::RenderWindow& window, float scale, float ox, float oy) const;
	void drawStones(sf::RenderWindow& window, float scale, float ox, float oy) const;
	void drawReplayCandidates(sf::RenderWindow& window, float scale, float ox, float oy) const;
};

} // namespace gomoku
