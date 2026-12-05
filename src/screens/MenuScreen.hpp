#pragma once

#include "app/App.hpp"
#include "app/IScreen.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <array>
#include <string>

namespace gomoku {

class MenuScreen : public IScreen {
  public:
	static constexpr std::size_t NUM_BUTTONS = 4;

	explicit MenuScreen(AppContext ctx);

	void handleEvent(const sf::Event& event) override;
	void update(float dt) override;
	void render(sf::RenderWindow& window) override;

  private:
	AppContext _ctx;

	// sf::Text has no default constructor, so store label as std::string
	// and build sf::Text on the fly during render().
	struct Button {
		sf::RectangleShape shape;
		std::string label;
		bool hovered{false};
	};

	std::array<Button, NUM_BUTTONS> _buttons;
	int _hoveredIdx{-1};

	void buildButtons();
	void onButtonClick(int idx);
};

} // namespace gomoku
