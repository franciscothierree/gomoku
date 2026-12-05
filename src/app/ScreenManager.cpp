#include "app/ScreenManager.hpp"

namespace gomoku {

void ScreenManager::push(std::unique_ptr<IScreen> screen) {
	_stack.push_back(std::move(screen));
}

void ScreenManager::pop() {
	if (!_stack.empty())
		_pendingPop = true;
}

IScreen* ScreenManager::top() {
	return _stack.empty() ? nullptr : _stack.back().get();
}

void ScreenManager::handleEvent(const sf::Event& event) {
	if (!_stack.empty())
		_stack.back()->handleEvent(event);
}

void ScreenManager::update(float dt) {
	// Apply deferred pop so that a screen can pop itself during handleEvent
	// without invalidating the pointer mid-frame.
	if (_pendingPop) {
		_pendingPop = false;
		if (!_stack.empty())
			_stack.pop_back();
	}

	if (!_stack.empty())
		_stack.back()->update(dt);
}

void ScreenManager::render(sf::RenderWindow& window) {
	if (!_stack.empty())
		_stack.back()->render(window);
}

} // namespace gomoku
