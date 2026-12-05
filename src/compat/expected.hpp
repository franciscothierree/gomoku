#pragma once

// Polyfill for std::expected<T,E> and std::unexpected<E>.
// Works on GCC < 12 which still has the deprecated void std::unexpected()
// in <exception>, preventing us from adding a class template with the same
// name to namespace std.
//
// Strategy:
//   • Define the _compat::unexpected<E> class in namespace _compat.
//   • Add a std::unexpected<E>(E) function template to namespace std that
//     constructs _compat::unexpected<E>.  This is a valid overload of the
//     deprecated void std::unexpected() from <exception>.
//   • Define std::expected<T,E> (and <void,E>) in namespace std taking
//     _compat::unexpected<Err> in their error constructors.

#if __has_include(<expected>)
#  include <expected>
#else

#  include <cassert>
#  include <optional>
#  include <type_traits>
#  include <utility>
#  include <variant>

namespace _compat {

// unexpected<E> — wraps an error value of type E.
template <class E>
class unexpected {
  public:
	template <class Err = E>
	constexpr explicit unexpected(Err&& e) : _err(std::forward<Err>(e)) {}

	constexpr const E& error() const& noexcept { return _err; }
	constexpr E&       error() & noexcept { return _err; }

  private:
	E _err;
};

// Deduction guide so that unexpected{"literal"} infers E = const char*.
template <class E>
unexpected(E) -> unexpected<E>;

// Type trait to detect any _compat::unexpected<E> specialisation.
template <class T> struct is_unexpected           : std::false_type {};
template <class E> struct is_unexpected<unexpected<E>> : std::true_type {};

} // namespace _compat

namespace std {

// Factory function that constructs _compat::unexpected<E>.
// Declared as a function template to overload (not conflict with) the
// deprecated void std::unexpected() defined in <exception> on GCC < 12.
template <class E>
_compat::unexpected<E> unexpected(E e) {
	return _compat::unexpected<E>(std::forward<E>(e));
}

// ---- expected<T,E> (general) --------------------------------------------

template <class T, class E>
class expected {
  public:
	// Success path: construction from any U convertible to T (mirrors C++23 expected).
	// Excluded when U is a specialisation of _compat::unexpected (error path below).
	template <class U = T,
	          class   = std::enable_if_t<!_compat::is_unexpected<std::decay_t<U>>::value &&
	                                     !std::is_same_v<std::decay_t<U>, expected>>>
	constexpr expected(U&& val) : _data(T(std::forward<U>(val))) {}

	// Error path: construction from _compat::unexpected<Err> (any Err convertible to E).
	template <class Err>
	constexpr expected(_compat::unexpected<Err> u)
	    : _data(_compat::unexpected<E>(E(std::move(u.error())))) {}

	constexpr bool     has_value() const noexcept { return _data.index() == 0; }
	constexpr explicit operator bool() const noexcept { return has_value(); }

	constexpr T&       value() & {
		assert(has_value());
		return std::get<0>(_data);
	}
	constexpr const T& value() const& {
		assert(has_value());
		return std::get<0>(_data);
	}
	constexpr T&       operator*() & { return value(); }
	constexpr const T& operator*() const& { return value(); }
	constexpr T*       operator->() { return &value(); }
	constexpr const T* operator->() const { return &value(); }

	constexpr E&       error() & {
		assert(!has_value());
		return std::get<1>(_data).error();
	}
	constexpr const E& error() const& {
		assert(!has_value());
		return std::get<1>(_data).error();
	}

  private:
	std::variant<T, _compat::unexpected<E>> _data;
};

// ---- expected<void,E> specialisation ------------------------------------

template <class E>
class expected<void, E> {
  public:
	constexpr expected() noexcept = default; // success

	template <class Err>
	constexpr expected(_compat::unexpected<Err> u)
	    : _err(E(std::move(u.error()))) {}

	constexpr bool     has_value() const noexcept { return !_err.has_value(); }
	constexpr explicit operator bool() const noexcept { return has_value(); }

	constexpr E&       error() & {
		assert(!has_value());
		return *_err;
	}
	constexpr const E& error() const& {
		assert(!has_value());
		return *_err;
	}

  private:
	std::optional<E> _err{}; // empty = success, populated = error
};

} // namespace std

#endif // __has_include(<expected>)
