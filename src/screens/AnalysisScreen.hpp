#pragma once

#include "app/App.hpp"
#include "app/EngineProcess.hpp"
#include "app/IScreen.hpp"
#include "core/GameState.hpp"

#include <string>
#include <vector>

namespace gomoku {

struct Candidate {
	int x{0};
	int y{0};
	float score{0.f};
};

class AnalysisScreen : public IScreen {
  public:
	explicit AnalysisScreen(AppContext ctx);

	void handleEvent(const sf::Event& event) override;
	void update(float dt) override;
	void render(sf::RenderWindow& window) override;

  private:
	AppContext _ctx;
	GameState _state{};
	sf::Vector2i _hover{-1, -1};
	std::vector<Candidate> _candidates{};
	std::string _statusMsg{};

	// Engine subprocess for candidate analysis.
	EngineProcess _engine{};
	bool _engineReady{false};
	bool _awaitingCandidates{false};

	void applyClick(int col, int row);
	void undoLastMove();

	void drawPanel(sf::RenderWindow& window) const;
	void drawBoard(sf::RenderWindow& window) const;
	void drawStones(sf::RenderWindow& window) const;
	void drawHover(sf::RenderWindow& window) const;
	void drawCandidates(sf::RenderWindow& window) const;
	void drawLastMoveMarker(sf::RenderWindow& window) const;
};

} // namespace gomoku
