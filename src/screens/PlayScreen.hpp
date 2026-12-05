#pragma once

#include "app/App.hpp"
#include "app/EngineProcess.hpp"
#include "app/IScreen.hpp"
#include "core/GameState.hpp"
#include "core/Move.hpp"
#include "protocol/Command.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gomoku {

enum class GameMode { HvH, HvAI, AIvAI };

class PlayScreen : public IScreen {
  public:
	explicit PlayScreen(AppContext ctx);

	void handleEvent(const sf::Event& event) override;
	void update(float dt) override;
	void render(sf::RenderWindow& window) override;

  private:
	AppContext _ctx;

	// --- Game state ---
	GameState _state{};
	sf::Vector2i _hover{-1, -1};

	// --- Settings ---
	GameMode _mode{GameMode::HvH};

	// --- Engine ---
	std::unique_ptr<EngineProcess> _engineBlack;
	std::unique_ptr<EngineProcess> _engineWhite;
	std::unique_ptr<EngineProcess> _hintEngine;
	bool _engineThinking{false};
	float _engineTimerSec{0.f};
	std::string _engineStatus{};
	// Captures from the most recent move, sent to the next engine with its TURN.
	std::vector<Move> _pendingCaptures{};
	bool _hintEngineReady{false};
	bool _hintPending{false};
	std::optional<Move> _suggestedMove{};
	std::string _hintStatus{};
	std::vector<protocol::Candidate> _candidates{};

	// --- UI state ---
	bool _gameStarted{false};
	std::string _statusMsg{};
	std::vector<int> _moveThinkMs{}; // parallel to _state.moveHistory
	int _pendingEngineThinkMs{0};    // from MESSAGE think_ms=XXX
	int _lastEngineDepth{0};         // from MESSAGE depth=N
	int _lastEngineNodes{0};         // from MESSAGE nodes=N

	// --- Logic helpers ---
	bool isHumanTurn() const;
	bool isEngineTurn() const;
	void startGame();
	void resetGame();
	void applyBoardClick(int col, int row);
	void tickEngine(float dt);
	void parseEngineResponse(const std::string& line, EngineProcess* src);
	bool ensureHintEngine();
	void requestSuggestion();
	void clearSuggestion();
	void parseHintResponse(const std::string& line);

	// --- Render helpers ---
	void drawPanel(sf::RenderWindow& window) const;
	void drawSettingsPanel(sf::RenderWindow& window) const;
	void drawHUDPanel(sf::RenderWindow& window) const;
	void drawBoard(sf::RenderWindow& window) const;
	void drawStones(sf::RenderWindow& window) const;
	void drawHover(sf::RenderWindow& window) const;
	void drawSuggestion(sf::RenderWindow& window) const;
	void drawCandidates(sf::RenderWindow& window) const;
	void drawLastMoveMarker(sf::RenderWindow& window) const;
	void saveCompletedGame();
};

} // namespace gomoku
