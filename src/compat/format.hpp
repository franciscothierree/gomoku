#pragma once

// Polyfill for <format> (std::format) and <print> (std::print / std::println).
// Activated when the compiler does not provide these headers.
// GCC < 13 lacks <format>; GCC < 23 lacks <print>.
// When available, the standard headers are used as-is.

// ---- std::format --------------------------------------------------------

#if __has_include(<format>)
#  include <format>
#else

#  include <cstdio>
#  include <sstream>
#  include <string>
#  include <string_view>
#  include <type_traits>

namespace std {

namespace _fmt_detail {

// Convert a single argument to string, honoring a simplified format spec.
// Supported specs (the part after ':' inside {}):
//   (empty)  — default stream formatting
//   N        — integer/string with minimum width N (right-aligned)
//   .Nf      — floating-point with N decimal digits
//   N.Mf     — floating-point with width N and M decimal digits
template <class T>
inline std::string _to_str(std::string_view spec, T&& val) {
	using DT = std::decay_t<T>;
	if (spec.empty()) {
		std::ostringstream oss;
		oss << std::forward<T>(val);
		return oss.str();
	}

	char buf[256];
	if constexpr (std::is_floating_point_v<DT>) {
		// Append 'f' if not already present (e.g. spec ".0" → "%.0f")
		std::string pfmt = "%" + std::string(spec);
		char back = spec.empty() ? 0 : spec.back();
		if (back != 'f' && back != 'e' && back != 'g' && back != 'F' && back != 'E' &&
		    back != 'G')
			pfmt += 'f';
		std::snprintf(buf, sizeof(buf), pfmt.c_str(), static_cast<double>(val));
		return buf;
	} else if constexpr (std::is_integral_v<DT>) {
		// spec is just a width number (e.g. "2", "3")
		std::string pfmt = "%" + std::string(spec) + "d";
		std::snprintf(buf, sizeof(buf), pfmt.c_str(), static_cast<long long>(val));
		return buf;
	} else {
		// string / other: default formatting
		std::ostringstream oss;
		oss << std::forward<T>(val);
		return oss.str();
	}
}

// Base case: no more arguments — append the rest of the format string literally.
inline void _build(std::ostringstream& oss, std::string_view fmt) {
	oss.write(fmt.data(), static_cast<std::streamsize>(fmt.size()));
}

// Recursive case: consume one '{}' placeholder, forward the rest.
template <class T, class... Rest>
void _build(std::ostringstream& oss, std::string_view fmt, T&& val, Rest&&... rest) {
	auto open = fmt.find('{');
	if (open == std::string_view::npos) {
		oss.write(fmt.data(), static_cast<std::streamsize>(fmt.size()));
		return;
	}
	// Literal text before the placeholder.
	oss.write(fmt.data(), static_cast<std::streamsize>(open));

	auto close = fmt.find('}', open);
	if (close == std::string_view::npos) {
		// Malformed: no closing brace — emit rest literally.
		oss.write(fmt.data() + open, static_cast<std::streamsize>(fmt.size() - open));
		return;
	}

	// Extract spec (strip leading ':').
	std::string_view spec = fmt.substr(open + 1, close - open - 1);
	if (!spec.empty() && spec[0] == ':')
		spec = spec.substr(1);

	oss << _to_str(spec, std::forward<T>(val));
	_build(oss, fmt.substr(close + 1), std::forward<Rest>(rest)...);
}

} // namespace _fmt_detail

template <class... Args>
std::string format(std::string_view fmt, Args&&... args) {
	std::ostringstream oss;
	_fmt_detail::_build(oss, fmt, std::forward<Args>(args)...);
	return oss.str();
}

} // namespace std

#endif // __has_include(<format>)

// ---- std::print / std::println ------------------------------------------

#if __has_include(<print>)
#  include <print>
#else

// Ensure std::format is available (either native or polyfilled above).
#  if !__has_include(<format>)
// Already defined above; nothing to do.
#  endif

#  include <cstdio>
#  include <iostream>
#  include <string_view>

namespace std {

// print to stdout
template <class... Args>
void print(std::string_view fmt, Args&&... args) {
	std::cout << std::format(fmt, std::forward<Args>(args)...);
}

// print to FILE*
template <class... Args>
void print(std::FILE* f, std::string_view fmt, Args&&... args) {
	std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), f);
}

// println to stdout (no args overload first to avoid ambiguity)
inline void println(std::string_view msg) { std::cout << msg << '\n'; }

template <class... Args>
void println(std::string_view fmt, Args&&... args) {
	std::cout << std::format(fmt, std::forward<Args>(args)...) << '\n';
}

// println to FILE*
inline void println(std::FILE* f, std::string_view msg) {
	std::fputs((std::string(msg) + '\n').c_str(), f);
}

template <class... Args>
void println(std::FILE* f, std::string_view fmt, Args&&... args) {
	std::fputs((std::format(fmt, std::forward<Args>(args)...) + '\n').c_str(), f);
}

} // namespace std

#endif // __has_include(<print>)
