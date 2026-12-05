#include "app/ScreenManager.hpp"

#include <gtest/gtest.h>

using namespace gomoku;

// Minimal mock — implementations are empty because tests exercise the stack
// logic, not rendering.
struct MockScreen : IScreen {
	void handleEvent(const sf::Event&) override {}
	void update(float) override {}
	void render(sf::RenderWindow&) override {}
};

TEST(ScreenManager, EmptyOnConstruction) {
	ScreenManager sm;
	EXPECT_TRUE(sm.empty());
	EXPECT_EQ(sm.top(), nullptr);
}

TEST(ScreenManager, PushMakesNonEmpty) {
	ScreenManager sm;
	sm.push(std::make_unique<MockScreen>());
	EXPECT_FALSE(sm.empty());
	EXPECT_NE(sm.top(), nullptr);
}

TEST(ScreenManager, TopIsLastPushed) {
	ScreenManager sm;

	auto a = std::make_unique<MockScreen>();
	auto* pa = a.get();
	sm.push(std::move(a));

	auto b = std::make_unique<MockScreen>();
	auto* pb = b.get();
	sm.push(std::move(b));

	EXPECT_EQ(sm.top(), pb);
	sm.pop();
	// pop is deferred — apply via update
	sm.update(0.f);
	EXPECT_EQ(sm.top(), pa);
}

TEST(ScreenManager, PopOnSingleScreenLeavesEmpty) {
	ScreenManager sm;
	sm.push(std::make_unique<MockScreen>());
	sm.pop();
	sm.update(0.f); // flush deferred pop
	EXPECT_TRUE(sm.empty());
	EXPECT_EQ(sm.top(), nullptr);
}

TEST(ScreenManager, PopOnEmptyIsNoop) {
	ScreenManager sm;
	sm.pop();
	sm.update(0.f);
	EXPECT_TRUE(sm.empty());
}

TEST(ScreenManager, MultiplePushPop) {
	ScreenManager sm;
	sm.push(std::make_unique<MockScreen>());
	sm.push(std::make_unique<MockScreen>());
	sm.push(std::make_unique<MockScreen>());
	sm.pop();
	sm.update(0.f);
	sm.pop();
	sm.update(0.f);
	EXPECT_FALSE(sm.empty());
	sm.pop();
	sm.update(0.f);
	EXPECT_TRUE(sm.empty());
}
