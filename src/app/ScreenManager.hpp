#pragma once

#include "app/IScreen.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <memory>
#include <vector>

namespace gomoku {

class ScreenManager {
  public:
	ScreenManager() = default;

	// Push a new screen on top of the stack. Ownership is transferred.
	void push(std::unique_ptr<IScreen> screen);

	// Remove the top screen. No-op if the stack is empty.
	void pop();

	// Raw pointer to the top screen, or nullptr if the stack is empty.
	IScreen* top();

	bool empty() const noexcept { return _stack.empty(); }

	// Delegate to the top screen.
	void handleEvent(const sf::Event& event);
	void update(float dt);
	void render(sf::RenderWindow& window);

  private:
	std::vector<std::unique_ptr<IScreen>> _stack;
	bool _pendingPop{false};
};

} // namespace gomoku
