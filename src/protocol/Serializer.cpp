#include "protocol/Serializer.hpp"

#include "compat/format.hpp"
#include <type_traits>

namespace gomoku::protocol {

std::string serialize(const GUICommand& cmd) {
	return std::visit(
	    [](const auto& c) -> std::string {
		    using T = std::decay_t<decltype(c)>;

		    if constexpr (std::is_same_v<T, StartCmd>)
			    return std::format("START {}", c.size);

		    if constexpr (std::is_same_v<T, BeginCmd>)
			    return "BEGIN";

		    if constexpr (std::is_same_v<T, TurnCmd>)
			    return std::format("TURN {},{}", c.x, c.y);

		    if constexpr (std::is_same_v<T, BoardCmd>) {
			    // Multi-line: embedded newlines are preserved by EngineProcess::send
			    std::string s = "BOARD";
			    for (const auto& e : c.entries)
				    s += std::format("\n{},{},{}", e.x, e.y, e.color);
			    s += "\nDONE";
			    return s;
		    }

		    if constexpr (std::is_same_v<T, EndCmd>)
			    return "END";

		    if constexpr (std::is_same_v<T, InfoCmd>)
			    return std::format("INFO {} {}", c.key, c.value);

		    if constexpr (std::is_same_v<T, CapturesCmd>)
			    return std::format("CAPTURES {} {}", c.blackPairs, c.whitePairs);

		    if constexpr (std::is_same_v<T, RemovedCmd>) {
			    std::string s = "REMOVED";
			    for (const auto& st : c.stones)
				    s += std::format(" {},{}", st.x, st.y);
			    return s;
		    }

		    return {}; // unreachable
	    },
	    cmd);
}

std::string serialize(const EngineResponse& resp) {
	return std::visit(
	    [](const auto& r) -> std::string {
		    using T = std::decay_t<decltype(r)>;

		    if constexpr (std::is_same_v<T, MoveResponse>)
			    return std::format("{},{}", r.x, r.y);

		    if constexpr (std::is_same_v<T, OKResponse>)
			    return "OK";

		    if constexpr (std::is_same_v<T, ErrorResponse>)
			    return r.message.empty() ? "ERROR" : std::format("ERROR {}", r.message);

		    if constexpr (std::is_same_v<T, MsgResponse>)
			    return std::format("MESSAGE {}", r.text);

		    if constexpr (std::is_same_v<T, UnknownResponse>)
			    return "UNKNOWN";

		    if constexpr (std::is_same_v<T, CandidatesResponse>) {
			    std::string s = "CANDIDATES";
			    for (const auto& cand : r.candidates)
				    s += std::format(" {},{},{}", cand.x, cand.y, cand.score);
			    return s;
		    }

		    return {}; // unreachable
	    },
	    resp);
}

} // namespace gomoku::protocol
