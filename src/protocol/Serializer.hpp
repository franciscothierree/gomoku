#pragma once

#include "protocol/Command.hpp"

#include <string>

namespace gomoku::protocol {

// Serialize a GUI→Engine command to a wire string (no trailing newline).
// For multi-line commands (BoardCmd), embedded newlines are included —
// EngineProcess::send() appends one final newline after writing.
std::string serialize(const GUICommand& cmd);

// Serialize an Engine→GUI response to a wire string (no trailing newline).
std::string serialize(const EngineResponse& resp);

} // namespace gomoku::protocol
