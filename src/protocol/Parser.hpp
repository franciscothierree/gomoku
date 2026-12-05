#pragma once

#include "protocol/Command.hpp"

#include "compat/expected.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace gomoku::protocol {

// Parse a single text line (no trailing newline) from the GUI into a typed command.
//
// BOARD is multi-line and requires special handling: the engine main loop should
// detect the "BOARD" verb, accumulate body lines until "DONE", then call
// parseBoardLines() to produce the BoardCmd.
//
// Every other GUI→Engine command fits in a single line and is handled here.
std::expected<GUICommand, std::string> parseLine(std::string_view line);

// Assemble a BoardCmd from the body lines collected between BOARD and DONE.
// Each line must be in the format "x,y,color" (color: 1=own, 2=opponent).
std::expected<BoardCmd, std::string> parseBoardLines(const std::vector<std::string>& lines);

// Parse a single text line from the engine into a typed response.
std::expected<EngineResponse, std::string> parseResponse(std::string_view line);

} // namespace gomoku::protocol
