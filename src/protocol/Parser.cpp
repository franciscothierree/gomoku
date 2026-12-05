#include "protocol/Parser.hpp"

#include <algorithm>
#include <charconv>
#include <string>

namespace gomoku::protocol {

namespace {

std::string_view trim(std::string_view s) {
	auto first = s.find_first_not_of(" \t\r\n");
	if (first == std::string_view::npos)
		return {};
	auto last = s.find_last_not_of(" \t\r\n");
	return s.substr(first, last - first + 1);
}

std::string toUpper(std::string_view sv) {
	std::string s(sv);
	std::transform(s.begin(), s.end(), s.begin(), ::toupper);
	return s;
}

// Parse "x,y" from sv. Returns false if the format is wrong.
bool parseCoord(std::string_view sv, int& x, int& y) {
	auto comma = sv.find(',');
	if (comma == std::string_view::npos)
		return false;
	auto rx = std::from_chars(sv.data(), sv.data() + comma, x);
	if (rx.ec != std::errc{})
		return false;
	auto ry = std::from_chars(sv.data() + comma + 1, sv.data() + sv.size(), y);
	return ry.ec == std::errc{};
}

} // namespace

std::expected<GUICommand, std::string> parseLine(std::string_view line) {
	line = trim(line);
	if (line.empty())
		return std::unexpected("empty line");

	auto space = line.find(' ');
	std::string verb = toUpper(line.substr(0, space));
	std::string_view rest =
	    (space == std::string_view::npos) ? std::string_view{} : trim(line.substr(space + 1));

	if (verb == "START") {
		int size = 0;
		auto r = std::from_chars(rest.data(), rest.data() + rest.size(), size);
		if (r.ec != std::errc{} || size <= 0)
			return std::unexpected("START: invalid size '" + std::string(rest) + "'");
		return StartCmd{size};
	}

	if (verb == "BEGIN")
		return BeginCmd{};
	if (verb == "END")
		return EndCmd{};

	if (verb == "TURN") {
		int x = 0, y = 0;
		if (!parseCoord(rest, x, y))
			return std::unexpected("TURN: invalid coordinates '" + std::string(rest) + "'");
		return TurnCmd{x, y};
	}

	if (verb == "INFO") {
		auto sp2 = rest.find(' ');
		if (sp2 == std::string_view::npos)
			return std::unexpected("INFO: missing value");
		return InfoCmd{std::string(rest.substr(0, sp2)), std::string(trim(rest.substr(sp2 + 1)))};
	}

	if (verb == "CAPTURES") {
		int b = 0, w = 0;
		auto sp2 = rest.find(' ');
		if (sp2 == std::string_view::npos)
			return std::unexpected("CAPTURES: missing white count");
		auto rb = std::from_chars(rest.data(), rest.data() + sp2, b);
		auto rw = std::from_chars(rest.data() + sp2 + 1, rest.data() + rest.size(), w);
		if (rb.ec != std::errc{} || rw.ec != std::errc{})
			return std::unexpected("CAPTURES: invalid counts");
		return CapturesCmd{b, w};
	}

	if (verb == "REMOVED") {
		RemovedCmd cmd;
		std::string_view remaining = rest;
		while (!remaining.empty()) {
			auto sp2 = remaining.find(' ');
			std::string_view token =
			    (sp2 == std::string_view::npos) ? remaining : remaining.substr(0, sp2);
			token = trim(token);
			if (!token.empty()) {
				int x = 0, y = 0;
				if (!parseCoord(token, x, y))
					return std::unexpected("REMOVED: invalid coordinate '" + std::string(token) +
					                       "'");
				cmd.stones.push_back({x, y});
			}
			if (sp2 == std::string_view::npos)
				break;
			remaining = trim(remaining.substr(sp2 + 1));
		}
		return cmd;
	}

	return std::unexpected("unknown command: " + verb);
}

std::expected<BoardCmd, std::string> parseBoardLines(const std::vector<std::string>& lines) {
	BoardCmd cmd;
	for (const auto& rawLine : lines) {
		std::string_view line = trim(std::string_view(rawLine));
		if (line.empty())
			continue;

		auto c1 = line.find(',');
		if (c1 == std::string_view::npos)
			return std::unexpected("BOARD entry missing first comma: '" + std::string(line) + "'");
		auto c2 = line.find(',', c1 + 1);
		if (c2 == std::string_view::npos)
			return std::unexpected("BOARD entry missing second comma: '" + std::string(line) + "'");

		int x = 0, y = 0, color = 0;
		auto rx = std::from_chars(line.data(), line.data() + c1, x);
		auto ry = std::from_chars(line.data() + c1 + 1, line.data() + c2, y);
		auto rc = std::from_chars(line.data() + c2 + 1, line.data() + line.size(), color);

		if (rx.ec != std::errc{} || ry.ec != std::errc{} || rc.ec != std::errc{})
			return std::unexpected("BOARD entry: parse failed for '" + std::string(line) + "'");
		if (color < 1 || color > 3)
			return std::unexpected("BOARD entry: invalid color " + std::to_string(color));

		cmd.entries.push_back({x, y, color});
	}
	return cmd;
}

std::expected<EngineResponse, std::string> parseResponse(std::string_view line) {
	line = trim(line);
	if (line.empty())
		return std::unexpected("empty response");

	auto space = line.find(' ');
	std::string verb = toUpper(line.substr(0, space));
	std::string_view rest =
	    (space == std::string_view::npos) ? std::string_view{} : trim(line.substr(space + 1));

	if (verb == "OK")
		return OKResponse{};
	if (verb == "UNKNOWN")
		return UnknownResponse{};

	if (verb == "ERROR")
		return ErrorResponse{std::string(rest)};

	if (verb == "MESSAGE")
		return MsgResponse{std::string(rest)};

	if (verb == "CANDIDATES") {
		CandidatesResponse resp;
		std::string_view remaining = rest;
		while (!remaining.empty()) {
			auto sp = remaining.find(' ');
			std::string_view token =
			    (sp == std::string_view::npos) ? remaining : remaining.substr(0, sp);
			token = trim(token);
			if (!token.empty()) {
				// format: x,y,score
				auto c1 = token.find(',');
				auto c2 = (c1 != std::string_view::npos) ? token.find(',', c1 + 1)
				                                         : std::string_view::npos;
				if (c1 == std::string_view::npos || c2 == std::string_view::npos)
					return std::unexpected("CANDIDATES: invalid token '" + std::string(token) +
					                       "'");
				int x = 0, y = 0, score = 0;
				std::from_chars(token.data(), token.data() + c1, x);
				std::from_chars(token.data() + c1 + 1, token.data() + c2, y);
				std::from_chars(token.data() + c2 + 1, token.data() + token.size(), score);
				resp.candidates.push_back({x, y, score});
			}
			if (sp == std::string_view::npos)
				break;
			remaining = trim(remaining.substr(sp + 1));
		}
		return resp;
	}

	// Fall through: try to parse as a move coordinate "x,y"
	int x = 0, y = 0;
	if (parseCoord(line, x, y) && x >= 0 && y >= 0)
		return MoveResponse{x, y};

	return std::unexpected("unknown response: " + std::string(line));
}

} // namespace gomoku::protocol
