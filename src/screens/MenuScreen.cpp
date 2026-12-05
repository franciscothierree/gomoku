#include "screens/MenuScreen.hpp"

#include "screens/AnalysisScreen.hpp"
#include "screens/HistoryScreen.hpp"
#include "screens/PlayScreen.hpp"
#include "screens/Theme.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>

namespace gomoku {

namespace {

constexpr float BTN_W = 280.f;
constexpr float BTN_H = 56.f;
constexpr float BTN_GAP = 20.f;
constexpr float TITLE_Y = 180.f;
constexpr float FIRST_BTN_Y = 300.f;

constexpr std::size_t N_BTNS = MenuScreen::NUM_BUTTONS;
constexpr const char* LABELS[N_BTNS] = {"Play", "Analysis", "History", "Quit"};

} // namespace

MenuScreen::MenuScreen(AppContext ctx)
    : _ctx{ctx} {
	buildButtons();
}

void MenuScreen::buildButtons() {
	const float cx = 1280.f / 2.f;
	for (std::size_t i = 0; i < NUM_BUTTONS; ++i) {
		float bx = cx - BTN_W / 2.f;
		float by = FIRST_BTN_Y + static_cast<float>(i) * (BTN_H + BTN_GAP);
		// Quit button gets a dimmer border to mark it as secondary
		sf::Color border = (i == NUM_BUTTONS - 1) ? theme::SEPARATOR : theme::ACCENT;
		_buttons[i].shape = theme::outlineRect(bx, by, BTN_W, BTN_H, theme::BG_MED, border);
		_buttons[i].label = LABELS[i];
	}
}

void MenuScreen::handleEvent(const sf::Event& event) {
	if (const auto* m = event.getIf<sf::Event::MouseMoved>()) {
		_hoveredIdx = -1;
		for (int i = 0; i < static_cast<int>(NUM_BUTTONS); ++i) {
			if (_buttons[static_cast<std::size_t>(i)].shape.getGlobalBounds().contains(
			        sf::Vector2f{static_cast<float>(m->position.x),
			                     static_cast<float>(m->position.y)})) {
				_hoveredIdx = i;
				break;
			}
		}
	}

	if (const auto* m = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (m->button == sf::Mouse::Button::Left) {
			for (int i = 0; i < static_cast<int>(NUM_BUTTONS); ++i) {
				if (_buttons[static_cast<std::size_t>(i)].shape.getGlobalBounds().contains(
				        sf::Vector2f{static_cast<float>(m->position.x),
				                     static_cast<float>(m->position.y)})) {
					onButtonClick(i);
					return;
				}
			}
		}
	}
}

void MenuScreen::update(float /*dt*/) {
	for (std::size_t i = 0; i < NUM_BUTTONS; ++i) {
		auto& btn = _buttons[i];
		bool hov = (static_cast<int>(i) == _hoveredIdx);
		btn.shape.setFillColor(hov ? theme::BG_LIGHT : theme::BG_MED);
	}
}

void MenuScreen::render(sf::RenderWindow& window) {
	window.draw(theme::fillRect(0, 0, 1280, 720, theme::BG_DARK));
	window.draw(theme::fillRect(0, 0, 4, 720, theme::ACCENT));

	// Title
	{
		auto title = theme::makeText(_ctx.font, "GOMOKU", 64, theme::ACCENT);
		auto tb = title.getLocalBounds();
		title.setPosition({(1280.f - tb.size.x) / 2.f - tb.position.x, TITLE_Y - tb.position.y});
		window.draw(title);
	}

	// Subtitle
	{
		auto sub = theme::makeText(_ctx.font, "Five in a row", 18, theme::TEXT_DIM);
		auto sb = sub.getLocalBounds();
		sub.setPosition({(1280.f - sb.size.x) / 2.f - sb.position.x, TITLE_Y + 72.f});
		window.draw(sub);
	}

	window.draw(theme::hLine((1280.f - 200.f) / 2.f, TITLE_Y + 100.f, 200.f, theme::ACCENT_DIM));

	// Buttons with labels built fresh each frame
	for (std::size_t i = 0; i < NUM_BUTTONS; ++i) {
		const auto& btn = _buttons[i];
		bool hov = (static_cast<int>(i) == _hoveredIdx);
		window.draw(btn.shape);

		sf::Color lc = hov ? theme::ACCENT : theme::TEXT;
		auto lbl = theme::makeText(_ctx.font, btn.label, 22, lc);
		auto lb = lbl.getLocalBounds();
		const auto& r = btn.shape;
		lbl.setPosition({r.getPosition().x + (BTN_W - lb.size.x) / 2.f - lb.position.x,
		                 r.getPosition().y + (BTN_H - lb.size.y) / 2.f - lb.position.y});
		window.draw(lbl);
	}
}

void MenuScreen::onButtonClick(int idx) {
	switch (idx) {
	case 0:
		_ctx.screenManager.push(std::make_unique<PlayScreen>(_ctx));
		break;
	case 1:
		_ctx.screenManager.push(std::make_unique<AnalysisScreen>(_ctx));
		break;
	case 2:
		_ctx.screenManager.push(std::make_unique<HistoryScreen>(_ctx));
		break;
	case 3:
		_ctx.screenManager.pop();
		break; // empties stack → App closes window
	default:
		break;
	}
}

} // namespace gomoku
