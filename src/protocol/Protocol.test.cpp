#include "protocol/Parser.hpp"
#include "protocol/Serializer.hpp"

#include <gtest/gtest.h>

using namespace gomoku::protocol;

// parseLine — GUI→Engine single-line commands

TEST(ParseLine, Start) {
	auto r = parseLine("START 19");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<StartCmd>(*r));
	EXPECT_EQ(std::get<StartCmd>(*r).size, 19);
}

TEST(ParseLine, StartLowercase) {
	auto r = parseLine("start 15");
	ASSERT_TRUE(r.has_value());
	EXPECT_EQ(std::get<StartCmd>(*r).size, 15);
}

TEST(ParseLine, StartMissingSize) {
	EXPECT_FALSE(parseLine("START").has_value());
	EXPECT_FALSE(parseLine("START 0").has_value());
}

TEST(ParseLine, Begin) {
	auto r = parseLine("BEGIN");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<BeginCmd>(*r));
}

TEST(ParseLine, End) {
	auto r = parseLine("END");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<EndCmd>(*r));
}

TEST(ParseLine, Turn) {
	auto r = parseLine("TURN 3,4");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<TurnCmd>(*r));
	auto& t = std::get<TurnCmd>(*r);
	EXPECT_EQ(t.x, 3);
	EXPECT_EQ(t.y, 4);
}

TEST(ParseLine, TurnOrigin) {
	auto r = parseLine("TURN 0,0");
	ASSERT_TRUE(r.has_value());
	auto& t = std::get<TurnCmd>(*r);
	EXPECT_EQ(t.x, 0);
	EXPECT_EQ(t.y, 0);
}

TEST(ParseLine, TurnInvalid) {
	EXPECT_FALSE(parseLine("TURN 3").has_value());
	EXPECT_FALSE(parseLine("TURN a,b").has_value());
}

TEST(ParseLine, Info) {
	auto r = parseLine("INFO timeout_turn 500");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<InfoCmd>(*r));
	auto& i = std::get<InfoCmd>(*r);
	EXPECT_EQ(i.key, "timeout_turn");
	EXPECT_EQ(i.value, "500");
}

TEST(ParseLine, InfoMissingValue) {
	EXPECT_FALSE(parseLine("INFO timeout_turn").has_value());
}

TEST(ParseLine, Captures) {
	auto r = parseLine("CAPTURES 2 1");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<CapturesCmd>(*r));
	auto& c = std::get<CapturesCmd>(*r);
	EXPECT_EQ(c.blackPairs, 2);
	EXPECT_EQ(c.whitePairs, 1);
}

TEST(ParseLine, CapturesZero) {
	auto r = parseLine("CAPTURES 0 0");
	ASSERT_TRUE(r.has_value());
	auto& c = std::get<CapturesCmd>(*r);
	EXPECT_EQ(c.blackPairs, 0);
	EXPECT_EQ(c.whitePairs, 0);
}

TEST(ParseLine, Removed) {
	auto r = parseLine("REMOVED 3,4 3,5");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<RemovedCmd>(*r));
	auto& rm = std::get<RemovedCmd>(*r);
	ASSERT_EQ(rm.stones.size(), 2u);
	EXPECT_EQ(rm.stones[0].x, 3);
	EXPECT_EQ(rm.stones[0].y, 4);
	EXPECT_EQ(rm.stones[1].x, 3);
	EXPECT_EQ(rm.stones[1].y, 5);
}

TEST(ParseLine, RemovedSingle) {
	auto r = parseLine("REMOVED 0,18");
	ASSERT_TRUE(r.has_value());
	auto& rm = std::get<RemovedCmd>(*r);
	ASSERT_EQ(rm.stones.size(), 1u);
	EXPECT_EQ(rm.stones[0].x, 0);
	EXPECT_EQ(rm.stones[0].y, 18);
}

TEST(ParseLine, RemovedFour) {
	// Two captures in different directions (4 stones removed)
	auto r = parseLine("REMOVED 1,2 1,3 4,5 4,6");
	ASSERT_TRUE(r.has_value());
	EXPECT_EQ(std::get<RemovedCmd>(*r).stones.size(), 4u);
}

TEST(ParseLine, Unknown) {
	EXPECT_FALSE(parseLine("HELLO").has_value());
	EXPECT_FALSE(parseLine("GOODBYE 1 2").has_value());
}

TEST(ParseLine, EmptyLine) {
	EXPECT_FALSE(parseLine("").has_value());
	EXPECT_FALSE(parseLine("   ").has_value());
}

// parseBoardLines

TEST(ParseBoardLines, TwoEntries) {
	std::vector<std::string> lines = {"9,9,1", "10,10,2"};
	auto r = parseBoardLines(lines);
	ASSERT_TRUE(r.has_value());
	ASSERT_EQ(r->entries.size(), 2u);
	EXPECT_EQ(r->entries[0].x, 9);
	EXPECT_EQ(r->entries[0].y, 9);
	EXPECT_EQ(r->entries[0].color, 1);
	EXPECT_EQ(r->entries[1].x, 10);
	EXPECT_EQ(r->entries[1].y, 10);
	EXPECT_EQ(r->entries[1].color, 2);
}

TEST(ParseBoardLines, Empty) {
	auto r = parseBoardLines({});
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(r->entries.empty());
}

TEST(ParseBoardLines, InvalidEntry) {
	EXPECT_FALSE(parseBoardLines({"9,9"}).has_value());   // missing color
	EXPECT_FALSE(parseBoardLines({"9,9,5"}).has_value()); // color out of range
	EXPECT_FALSE(parseBoardLines({"a,b,1"}).has_value()); // non-numeric
}

TEST(ParseBoardLines, SkipsBlankLines) {
	std::vector<std::string> lines = {"", "9,9,1", "  ", "10,10,2"};
	auto r = parseBoardLines(lines);
	ASSERT_TRUE(r.has_value());
	EXPECT_EQ(r->entries.size(), 2u);
}

// parseResponse — Engine→GUI

TEST(ParseResponse, Move) {
	auto r = parseResponse("9,9");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<MoveResponse>(*r));
	auto& m = std::get<MoveResponse>(*r);
	EXPECT_EQ(m.x, 9);
	EXPECT_EQ(m.y, 9);
}

TEST(ParseResponse, MoveOrigin) {
	auto r = parseResponse("0,0");
	ASSERT_TRUE(r.has_value());
	auto& m = std::get<MoveResponse>(*r);
	EXPECT_EQ(m.x, 0);
	EXPECT_EQ(m.y, 0);
}

TEST(ParseResponse, OK) {
	auto r = parseResponse("OK");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<OKResponse>(*r));
}

TEST(ParseResponse, OKLowercase) {
	auto r = parseResponse("ok");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<OKResponse>(*r));
}

TEST(ParseResponse, Error) {
	auto r = parseResponse("ERROR bad state");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<ErrorResponse>(*r));
	EXPECT_EQ(std::get<ErrorResponse>(*r).message, "bad state");
}

TEST(ParseResponse, ErrorNoMessage) {
	auto r = parseResponse("ERROR");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<ErrorResponse>(*r));
	EXPECT_TRUE(std::get<ErrorResponse>(*r).message.empty());
}

TEST(ParseResponse, Message) {
	auto r = parseResponse("MESSAGE thinking at depth 5");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<MsgResponse>(*r));
	EXPECT_EQ(std::get<MsgResponse>(*r).text, "thinking at depth 5");
}

TEST(ParseResponse, Unknown) {
	auto r = parseResponse("UNKNOWN");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::holds_alternative<UnknownResponse>(*r));
}

TEST(ParseResponse, Candidates) {
	auto r = parseResponse("CANDIDATES 9,9,1200 8,8,950 10,10,880");
	ASSERT_TRUE(r.has_value());
	ASSERT_TRUE(std::holds_alternative<CandidatesResponse>(*r));
	auto& c = std::get<CandidatesResponse>(*r);
	ASSERT_EQ(c.candidates.size(), 3u);
	EXPECT_EQ(c.candidates[0].x, 9);
	EXPECT_EQ(c.candidates[0].y, 9);
	EXPECT_EQ(c.candidates[0].score, 1200);
	EXPECT_EQ(c.candidates[1].score, 950);
	EXPECT_EQ(c.candidates[2].score, 880);
}

TEST(ParseResponse, CandidatesEmpty) {
	auto r = parseResponse("CANDIDATES");
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(std::get<CandidatesResponse>(*r).candidates.empty());
}

// serialize — GUICommand

TEST(SerializeGUI, Start) {
	EXPECT_EQ(serialize(GUICommand{StartCmd{19}}), "START 19");
	EXPECT_EQ(serialize(GUICommand{StartCmd{9}}), "START 9");
}

TEST(SerializeGUI, Begin) {
	EXPECT_EQ(serialize(GUICommand{BeginCmd{}}), "BEGIN");
}

TEST(SerializeGUI, End) {
	EXPECT_EQ(serialize(GUICommand{EndCmd{}}), "END");
}

TEST(SerializeGUI, Turn) {
	EXPECT_EQ(serialize(GUICommand{TurnCmd{3, 4}}), "TURN 3,4");
	EXPECT_EQ(serialize(GUICommand{TurnCmd{0, 0}}), "TURN 0,0");
}

TEST(SerializeGUI, Info) {
	EXPECT_EQ(serialize(GUICommand{InfoCmd{"timeout_turn", "500"}}), "INFO timeout_turn 500");
}

TEST(SerializeGUI, Captures) {
	EXPECT_EQ(serialize(GUICommand{CapturesCmd{2, 1}}), "CAPTURES 2 1");
	EXPECT_EQ(serialize(GUICommand{CapturesCmd{0, 0}}), "CAPTURES 0 0");
}

TEST(SerializeGUI, Removed) {
	RemovedCmd rm;
	rm.stones = {{3, 4}, {3, 5}};
	EXPECT_EQ(serialize(GUICommand{rm}), "REMOVED 3,4 3,5");
}

TEST(SerializeGUI, RemovedSingle) {
	RemovedCmd rm;
	rm.stones = {{7, 8}};
	EXPECT_EQ(serialize(GUICommand{rm}), "REMOVED 7,8");
}

TEST(SerializeGUI, Board) {
	BoardCmd b;
	b.entries = {{9, 9, 1}, {10, 10, 2}};
	// Multi-line — check structure only
	const std::string s = serialize(GUICommand{b});
	EXPECT_TRUE(s.starts_with("BOARD\n"));
	EXPECT_TRUE(s.ends_with("\nDONE"));
	EXPECT_NE(s.find("9,9,1"), std::string::npos);
	EXPECT_NE(s.find("10,10,2"), std::string::npos);
}

// serialize — EngineResponse

TEST(SerializeEngine, Move) {
	EXPECT_EQ(serialize(EngineResponse{MoveResponse{9, 9}}), "9,9");
	EXPECT_EQ(serialize(EngineResponse{MoveResponse{0, 18}}), "0,18");
}

TEST(SerializeEngine, OK) {
	EXPECT_EQ(serialize(EngineResponse{OKResponse{}}), "OK");
}

TEST(SerializeEngine, Error) {
	EXPECT_EQ(serialize(EngineResponse{ErrorResponse{"bad"}}), "ERROR bad");
	EXPECT_EQ(serialize(EngineResponse{ErrorResponse{""}}), "ERROR");
}

TEST(SerializeEngine, Message) {
	EXPECT_EQ(serialize(EngineResponse{MsgResponse{"hello world"}}), "MESSAGE hello world");
}

TEST(SerializeEngine, Unknown) {
	EXPECT_EQ(serialize(EngineResponse{UnknownResponse{}}), "UNKNOWN");
}

TEST(SerializeEngine, Candidates) {
	CandidatesResponse c;
	c.candidates = {{9, 9, 100}, {8, 8, 80}};
	EXPECT_EQ(serialize(EngineResponse{c}), "CANDIDATES 9,9,100 8,8,80");
}

// Round-trip: serialize then parse

TEST(RoundTrip, TurnCmd) {
	GUICommand original{TurnCmd{5, 7}};
	auto parsed = parseLine(serialize(original));
	ASSERT_TRUE(parsed.has_value());
	ASSERT_TRUE(std::holds_alternative<TurnCmd>(*parsed));
	auto& t = std::get<TurnCmd>(*parsed);
	EXPECT_EQ(t.x, 5);
	EXPECT_EQ(t.y, 7);
}

TEST(RoundTrip, CapturesCmd) {
	GUICommand original{CapturesCmd{3, 2}};
	auto parsed = parseLine(serialize(original));
	ASSERT_TRUE(parsed.has_value());
	auto& c = std::get<CapturesCmd>(*parsed);
	EXPECT_EQ(c.blackPairs, 3);
	EXPECT_EQ(c.whitePairs, 2);
}

TEST(RoundTrip, RemovedCmd) {
	RemovedCmd rm;
	rm.stones = {{1, 2}, {3, 4}, {5, 6}};
	GUICommand original{rm};
	auto parsed = parseLine(serialize(original));
	ASSERT_TRUE(parsed.has_value());
	auto& r = std::get<RemovedCmd>(*parsed);
	ASSERT_EQ(r.stones.size(), 3u);
	EXPECT_EQ(r.stones[2].x, 5);
	EXPECT_EQ(r.stones[2].y, 6);
}

TEST(RoundTrip, MoveResponse) {
	EngineResponse original{MoveResponse{12, 7}};
	auto parsed = parseResponse(serialize(original));
	ASSERT_TRUE(parsed.has_value());
	auto& m = std::get<MoveResponse>(*parsed);
	EXPECT_EQ(m.x, 12);
	EXPECT_EQ(m.y, 7);
}

TEST(RoundTrip, CandidatesResponse) {
	CandidatesResponse c;
	c.candidates = {{9, 9, 500}, {8, 10, 300}};
	EngineResponse original{c};
	auto parsed = parseResponse(serialize(original));
	ASSERT_TRUE(parsed.has_value());
	ASSERT_TRUE(std::holds_alternative<CandidatesResponse>(*parsed));
	auto& cr = std::get<CandidatesResponse>(*parsed);
	ASSERT_EQ(cr.candidates.size(), 2u);
	EXPECT_EQ(cr.candidates[0].score, 500);
	EXPECT_EQ(cr.candidates[1].score, 300);
}
