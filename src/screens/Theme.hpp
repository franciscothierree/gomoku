#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/System/Vector2.hpp>
#include <cmath>

namespace gomoku::theme {

// Colour palette

inline constexpr sf::Color BG_DARK{25, 25, 35, 255};
inline constexpr sf::Color BG_MED{45, 45, 60, 255};
inline constexpr sf::Color BG_LIGHT{65, 65, 85, 255};
inline constexpr sf::Color ACCENT{180, 140, 60, 255};
inline constexpr sf::Color ACCENT_DIM{120, 95, 40, 255};
inline constexpr sf::Color TEXT{220, 220, 220, 255};
inline constexpr sf::Color TEXT_DIM{140, 140, 150, 255};
inline constexpr sf::Color TEXT_WARN{220, 120, 60, 255};
inline constexpr sf::Color SEPARATOR{70, 70, 90, 255};

inline constexpr sf::Color BOARD_BG{200, 158, 70, 255};
inline constexpr sf::Color BOARD_LINE{80, 55, 20, 255};
inline constexpr sf::Color STAR_POINT{60, 40, 10, 255};

inline constexpr sf::Color BLACK_STONE{20, 20, 20, 255};
inline constexpr sf::Color WHITE_STONE{235, 235, 235, 255};
inline constexpr sf::Color STONE_SHADOW{0, 0, 0, 80};

inline constexpr sf::Color HOVER_BLK{20, 20, 20, 90};
inline constexpr sf::Color HOVER_WHT{235, 235, 235, 90};
inline constexpr sf::Color CANDIDATE{80, 200, 80, 160};

// Board geometry (PlayScreen / AnalysisScreen)

// Left UI panel width in pixels.
inline constexpr float PANEL_W = 460.f;

// Cell size and derived board metrics.
inline constexpr float CELL = 36.f;
inline constexpr float BOARD_W = 18.f * CELL;                       // 648 px
inline constexpr float BOARD_X = PANEL_W + (820.f - BOARD_W) / 2.f; // 546 px
inline constexpr float BOARD_Y = (720.f - BOARD_W) / 2.f;           //  36 px
inline constexpr float STONE_R = 15.f;

// Convert board col/row index → window pixel (intersection centre).
inline sf::Vector2f toPixel(int col, int row) noexcept {
	return {BOARD_X + col * CELL, BOARD_Y + row * CELL};
}

// Convert window pixel → board col/row. Returns {-1,-1} if too far from any
// intersection (more than half a cell away).
inline sf::Vector2i toBoard(float px, float py) noexcept {
	float fc = (px - BOARD_X) / CELL;
	float fr = (py - BOARD_Y) / CELL;
	int col = static_cast<int>(std::round(fc));
	int row = static_cast<int>(std::round(fr));
	if (col < 0 || col > 18 || row < 0 || row > 18)
		return {-1, -1};
	if (std::abs(fc - col) > 0.5f || std::abs(fr - row) > 0.5f)
		return {-1, -1};
	return {col, row};
}

// Primitive helpers

// Horizontal separator line.
inline sf::RectangleShape hLine(float x, float y, float width, sf::Color colour = SEPARATOR) {
	sf::RectangleShape r{{width, 1.f}};
	r.setPosition({x, y});
	r.setFillColor(colour);
	return r;
}

// Filled rectangle.
inline sf::RectangleShape fillRect(float x, float y, float w, float h, sf::Color colour) {
	sf::RectangleShape r{{w, h}};
	r.setPosition({x, y});
	r.setFillColor(colour);
	return r;
}

// Outlined rectangle (filled + border).
inline sf::RectangleShape outlineRect(float x,
                                      float y,
                                      float w,
                                      float h,
                                      sf::Color fill,
                                      sf::Color outline,
                                      float thickness = 1.f) {
	sf::RectangleShape r{{w - 2.f * thickness, h - 2.f * thickness}};
	r.setPosition({x + thickness, y + thickness});
	r.setFillColor(fill);
	r.setOutlineColor(outline);
	r.setOutlineThickness(thickness);
	return r;
}

// Build an sf::Text ready to draw.
inline sf::Text makeText(const sf::Font& font,
                         const sf::String& str,
                         unsigned int size,
                         sf::Color colour = TEXT) {
	sf::Text t(font, str, size);
	t.setFillColor(colour);
	return t;
}

} // namespace gomoku::theme
