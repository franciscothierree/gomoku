#pragma once

#include "core/Move.hpp"

#include <atomic>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

namespace gomoku {

// Manages a GomokuEngine subprocess.
// Communicates via stdin/stdout POSIX pipes.
// The reader thread runs in the background — main thread never blocks.
class EngineProcess {
  public:
	EngineProcess() = default;
	~EngineProcess();

	// Non-copyable, non-movable (owns thread and file descriptors).
	EngineProcess(const EngineProcess&) = delete;
	EngineProcess& operator=(const EngineProcess&) = delete;
	EngineProcess(EngineProcess&&) = delete;
	EngineProcess& operator=(EngineProcess&&) = delete;

	// Launch the engine at the given path. Returns true on success.
	bool launch(const std::string& path);

	// Send a line to the engine's stdin (newline appended automatically).
	void send(const std::string& command);

	// True if at least one response line is queued.
	bool hasResponse() const;

	// Dequeue and return the oldest response line. Empty string if none.
	std::string readResponse();

	bool isRunning() const noexcept { return _running.load(); }

	// Terminate the subprocess and join the reader thread.
	void kill();

  private:
	void readerLoop();

	pid_t _pid{-1};
	int _stdinPipe[2]{-1, -1};
	int _stdoutPipe[2]{-1, -1};
	std::thread _readerThread;
	std::queue<std::string> _lineQueue;
	mutable std::mutex _mutex;
	std::atomic<bool> _running{false};
};

} // namespace gomoku
