#include "app/App.hpp"

#include "screens/MenuScreen.hpp"

#include <SFML/Graphics/View.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/Event.hpp>
#include <array>
#include <cstdio>

namespace gomoku {

namespace {

// Logical canvas size — all screens are authored at this resolution.
constexpr float CANVAS_W = 1280.f;
constexpr float CANVAS_H = 720.f;

// letterbox view: preserve aspect ratio when the window is resized
sf::View computeLetterboxView(sf::Vector2u windowSize) {
	float winW = static_cast<float>(windowSize.x);
	float winH = static_cast<float>(windowSize.y);

	sf::View view(sf::FloatRect({0.f, 0.f}, {CANVAS_W, CANVAS_H}));

	float winAspect = winW / winH;
	float logicalAspect = CANVAS_W / CANVAS_H;

	if (winAspect > logicalAspect) {
		// Window wider — letterbox left/right
		float vpW = logicalAspect / winAspect;
		view.setViewport(sf::FloatRect({(1.f - vpW) / 2.f, 0.f}, {vpW, 1.f}));
	} else {
		// Window taller — letterbox top/bottom
		float vpH = winAspect / logicalAspect;
		view.setViewport(sf::FloatRect({0.f, (1.f - vpH) / 2.f}, {1.f, vpH}));
	}

	return view;
}

// remap mouse coords in an event from window pixels to the logical 1280x720 space
sf::Event mapMouseToLogical(const sf::Event& event, const sf::RenderWindow& window) {
	auto remap = [&](sf::Vector2i px) -> sf::Vector2i {
		auto f = window.mapPixelToCoords(px);
		return {static_cast<int>(f.x), static_cast<int>(f.y)};
	};

	if (const auto* m = event.getIf<sf::Event::MouseButtonPressed>())
		return sf::Event::MouseButtonPressed{m->button, remap(m->position)};
	if (const auto* m = event.getIf<sf::Event::MouseButtonReleased>())
		return sf::Event::MouseButtonReleased{m->button, remap(m->position)};
	if (const auto* m = event.getIf<sf::Event::MouseMoved>())
		return sf::Event::MouseMoved{remap(m->position)};
	if (const auto* m = event.getIf<sf::Event::MouseWheelScrolled>())
		return sf::Event::MouseWheelScrolled{m->wheel, m->delta, remap(m->position)};

	return event;
}

// Ordered list of font paths to try at startup.
constexpr std::array FONT_PATHS{
    // Relative to working directory (set by CMake post-build copy)
    "assets/fonts/DejaVuSans.ttf",
    // Linux system fonts
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
    // macOS
    "/Library/Fonts/Arial.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "/System/Library/Fonts/Helvetica.ttc",
};

} // namespace

App::App(IStorage* storage)
    : _window(sf::VideoMode({1280u, 720u}),
              "Gomoku",
              sf::Style::Titlebar | sf::Style::Resize | sf::Style::Close),
      _storage{storage} {
	_window.setFramerateLimit(60);
}

bool App::loadFont() {
	// SFML 3.0.x: openFromFile is an instance method returning bool.
	for (const auto* path : FONT_PATHS) {
		if (_font.openFromFile(path))
			return true;
	}
	std::fprintf(stderr,
	             "Gomoku: could not load any font. "
	             "Place DejaVuSans.ttf in assets/fonts/ next to the binary.\n");
	return false;
}

void App::pushInitialScreen() {
	AppContext ctx{_font, _screenManager, _storage};
	_screenManager.push(std::make_unique<MenuScreen>(ctx));
}

void App::run() {
	if (!loadFont())
		return;

	pushInitialScreen();

	_window.setView(computeLetterboxView(_window.getSize()));

	sf::Clock clock;
	while (_window.isOpen()) {
		while (const auto ev = _window.pollEvent()) {
			if (ev->is<sf::Event::Closed>()) {
				_window.close();
				break;
			}
			if (const auto* r = ev->getIf<sf::Event::Resized>()) {
				_window.setView(computeLetterboxView(r->size));
				continue; // screens don't need this event
			}
			_screenManager.handleEvent(mapMouseToLogical(*ev, _window));
		}

		float dt = clock.restart().asSeconds();
		_screenManager.update(dt);

		if (_screenManager.empty())
			_window.close();

		_window.clear(sf::Color{25, 25, 35});
		_screenManager.render(_window);
		_window.display();
	}
}

} // namespace gomoku
