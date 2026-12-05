#pragma once

#include "app/ScreenManager.hpp"
#include "core/IStorage.hpp"

#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <optional>

namespace gomoku {

// Context passed to every screen. Screens use it for navigation and storage.
struct AppContext {
	sf::Font& font;
	ScreenManager& screenManager;
	IStorage* storage; // may be nullptr if DB could not be opened
};

class App {
  public:
	// storage may be nullptr — app runs in degraded mode without history.
	explicit App(IStorage* storage);

	void run();

  private:
	sf::RenderWindow _window;
	sf::Font _font;
	ScreenManager _screenManager;
	IStorage* _storage;

	bool loadFont();
	void pushInitialScreen();
};

} // namespace gomoku
