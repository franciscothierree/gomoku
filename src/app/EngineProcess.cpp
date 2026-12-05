#include "app/EngineProcess.hpp"

#include <csignal>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>

namespace gomoku {

EngineProcess::~EngineProcess() {
	kill();
}

bool EngineProcess::launch(const std::string& path) {
	if (_running)
		return false;

	if (pipe(_stdinPipe) != 0 || pipe(_stdoutPipe) != 0)
		return false;

	_pid = fork();
	if (_pid < 0) {
		close(_stdinPipe[0]);
		close(_stdinPipe[1]);
		close(_stdoutPipe[0]);
		close(_stdoutPipe[1]);
		return false;
	}

	if (_pid == 0) {
		// Child process: wire pipes to stdin/stdout then exec.
		dup2(_stdinPipe[0], STDIN_FILENO);
		dup2(_stdoutPipe[1], STDOUT_FILENO);
		close(_stdinPipe[1]);
		close(_stdoutPipe[0]);
		close(_stdinPipe[0]);
		close(_stdoutPipe[1]);
		execl(path.c_str(), path.c_str(), nullptr);
		_exit(1); // exec failed
	}

	// Parent: close the child-side ends.
	close(_stdinPipe[0]);
	close(_stdoutPipe[1]);
	_stdinPipe[0] = -1;
	_stdoutPipe[1] = -1;

	_running = true;
	_readerThread = std::thread(&EngineProcess::readerLoop, this);
	return true;
}

void EngineProcess::send(const std::string& command) {
	if (!_running)
		return;
	std::string line = command + "\n";
	ssize_t n = ::write(_stdinPipe[1], line.c_str(), line.size());
	(void)n;
}

bool EngineProcess::hasResponse() const {
	std::lock_guard lock(_mutex);
	return !_lineQueue.empty();
}

std::string EngineProcess::readResponse() {
	std::lock_guard lock(_mutex);
	if (_lineQueue.empty())
		return {};
	auto line = std::move(_lineQueue.front());
	_lineQueue.pop();
	return line;
}

void EngineProcess::kill() {
	if (!_running)
		return;

	_running = false;

	if (_pid > 0) {
		::kill(_pid, SIGTERM);
		waitpid(_pid, nullptr, 0);
		_pid = -1;
	}

	// Close write end so the reader thread sees EOF.
	if (_stdinPipe[1] >= 0) {
		close(_stdinPipe[1]);
		_stdinPipe[1] = -1;
	}
	if (_stdoutPipe[0] >= 0) {
		close(_stdoutPipe[0]);
		_stdoutPipe[0] = -1;
	}

	if (_readerThread.joinable())
		_readerThread.join();
}

void EngineProcess::readerLoop() {
	char buf[4096];
	std::string partial;

	while (_running) {
		ssize_t n = read(_stdoutPipe[0], buf, sizeof(buf));
		if (n <= 0)
			break;

		for (ssize_t i = 0; i < n; ++i) {
			if (buf[i] == '\n') {
				if (!partial.empty()) {
					std::lock_guard lock(_mutex);
					_lineQueue.push(std::move(partial));
					partial.clear();
				}
			} else {
				partial += buf[i];
			}
		}
	}

	_running = false;
}

} // namespace gomoku
