#pragma once

#include "core/GameState.hpp"
#include "core/Move.hpp"

#include <string>

namespace gomoku::ai {

// Pure interface for Gomoku AI engines.
// An engine receives a const GameState and returns the best move it found.
class IEngine {
  public:
	virtual Move findBestMove(const GameState& state) = 0;
	virtual std::string name() const = 0;
	virtual void setDepth(int depth) = 0;
	virtual void setTimeLimitMs(int ms) = 0;
	virtual ~IEngine() = default;
};

} // namespace gomoku::ai
