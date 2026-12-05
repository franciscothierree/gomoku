#pragma once

#include <string>
#include <variant>
#include <vector>

namespace gomoku::protocol {

struct StartCmd {
	int size;
};
struct BeginCmd {};
struct TurnCmd {
	int x;
	int y;
};

struct BoardEntry {
	int x;
	int y;
	int color;
}; // color: 1=own, 2=opponent
struct BoardCmd {
	std::vector<BoardEntry> entries;
};

struct EndCmd {};
struct InfoCmd {
	std::string key;
	std::string value;
};
struct CapturesCmd {
	int blackPairs;
	int whitePairs;
};

struct RemovedEntry {
	int x;
	int y;
};
struct RemovedCmd {
	std::vector<RemovedEntry> stones;
};

using GUICommand =
    std::variant<StartCmd, BeginCmd, TurnCmd, BoardCmd, EndCmd, InfoCmd, CapturesCmd, RemovedCmd>;

struct MoveResponse {
	int x;
	int y;
};
struct OKResponse {};
struct ErrorResponse {
	std::string message;
};
struct MsgResponse {
	std::string text;
};
struct UnknownResponse {};

struct Candidate {
	int x;
	int y;
	int score;
};
struct CandidatesResponse {
	std::vector<Candidate> candidates;
};

using EngineResponse = std::variant<MoveResponse,
                                    OKResponse,
                                    ErrorResponse,
                                    MsgResponse,
                                    UnknownResponse,
                                    CandidatesResponse>;

} // namespace gomoku::protocol
