NAME = Gomoku

$(NAME): all

# MODE=debug (default), MODE=build, or MODE=sanitize
# Examples:
#   make                  → Debug build  → build/Gomoku + build/GomokuEngine
#   make MODE=build       → Release build
#   make MODE=sanitize    → Debug + ASAN (run on same machine as build)
MODE ?= debug

ifeq ($(MODE),build)
    CMAKE_BUILD_TYPE := Release
else ifeq ($(MODE),debug)
    CMAKE_BUILD_TYPE := Debug
else ifeq ($(MODE),sanitize)
    CMAKE_BUILD_TYPE := Sanitize
else
    $(error Unknown MODE "$(MODE)". Use MODE=debug, MODE=build, or MODE=sanitize)
endif

# ---------------------------------------------------------------------------
# Compiler detection
# On macOS, Homebrew SFML is compiled with libc++; we must use Homebrew
# Clang to get the matching ABI.  Apple's built-in Clang ships an older
# libc++ that lacks std::expected / std::print / std::format.
# On Linux, the system compiler (GCC 13+ or Clang 16+) is used as-is.
# ---------------------------------------------------------------------------
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    BREW_LLVM := $(shell brew --prefix llvm 2>/dev/null)
    ifneq ($(BREW_LLVM),)
        CMAKE_COMPILER := \
            -DCMAKE_C_COMPILER=$(BREW_LLVM)/bin/clang \
            -DCMAKE_CXX_COMPILER=$(BREW_LLVM)/bin/clang++
    endif
else ifeq ($(UNAME_S),Linux)
    # Prefer GCC 15 → 14 → 13 → 12 → 11; fall back to /usr/bin/gcc.
    ifneq ($(shell which g++-15 2>/dev/null),)
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=gcc-15 -DCMAKE_CXX_COMPILER=g++-15
    else ifneq ($(shell which g++-14 2>/dev/null),)
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=gcc-14 -DCMAKE_CXX_COMPILER=g++-14
    else ifneq ($(shell which g++-13 2>/dev/null),)
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=gcc-13 -DCMAKE_CXX_COMPILER=g++-13
    else ifneq ($(shell which g++-12 2>/dev/null),)
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=gcc-12 -DCMAKE_CXX_COMPILER=g++-12
    else ifneq ($(shell which g++-11 2>/dev/null),)
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=gcc-11 -DCMAKE_CXX_COMPILER=g++-11
    else
        CMAKE_COMPILER := -DCMAKE_C_COMPILER=/usr/bin/gcc -DCMAKE_CXX_COMPILER=/usr/bin/g++
    endif
endif

CMAKE_FLAGS := \
    -B build \
    -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    $(CMAKE_COMPILER)

all:
	cmake $(CMAKE_FLAGS)
	cmake --build build --parallel

clean:
	@rm -rf build/CMakeFiles build/CMakeCache.txt

fclean:
	@rm -rf build

re: fclean all

tests:
	cmake $(CMAKE_FLAGS)
	cmake --build build --target GomokuTests --parallel
	cd build && ctest --output-on-failure

bench:
	cmake $(CMAKE_FLAGS)
	cmake --build build --target GomokuBench --parallel

FMT_SOURCES := $(shell find src -name '*.cpp' -o -name '*.hpp')

fmt-write:
	clang-format -i $(FMT_SOURCES)

fmt-check:
	clang-format --dry-run --Werror $(FMT_SOURCES)

.PHONY: $(NAME) all clean fclean re tests bench fmt-write fmt-check
