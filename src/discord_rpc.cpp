// Copyright (c) 2026, Drag0s37 (https://github.com/Drag0s37)
//
// Permission to use, copy, modify, and distribute this software for any
// purpose with or without fee is hereby granted, provided that the above
// copyright notice and this permission notice appear in all copies.
//
// THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
// WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
// ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
// WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
// ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
// OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
//
// Aegisub Project http://www.aegisub.org/

/// @file discord_rpc.cpp
/// @brief Minimal, dependency-free Discord Rich Presence client

#include "discord_rpc.h"

#ifdef _WIN32

#include <libaegisub/log.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
using Clock = std::chrono::steady_clock;

enum Opcode : uint32_t { OP_HANDSHAKE = 0, OP_FRAME = 1, OP_CLOSE = 2 };

constexpr auto kReconnectInterval = std::chrono::seconds(15);
// Discord allows 5 activity updates per 20 seconds
constexpr auto kMinUpdateInterval = std::chrono::seconds(5);

std::string JsonEscape(std::string const& s) {
	std::string out;
	out.reserve(s.size() + 2);
	for (unsigned char c : s) {
		switch (c) {
			case '"':  out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (c < 0x20) {
					char buf[8];
					snprintf(buf, sizeof buf, "\\u%04x", c);
					out += buf;
				}
				else
					out += static_cast<char>(c);
		}
	}
	return out;
}

/// Discord rejects fields outside 2..128 bytes; trim on a UTF-8 boundary
std::string ClampField(std::string s) {
	if (s.size() > 128) {
		// Leave room for a trailing ellipsis (3 bytes in UTF-8)
		size_t len = 125;
		while (len > 0 && (static_cast<unsigned char>(s[len]) & 0xC0) == 0x80)
			--len;
		s.resize(len);
		s += "\xE2\x80\xA6";
	}
	while (!s.empty() && s.size() < 2) s += ' ';
	return s;
}

class Client {
	std::mutex mutex;
	std::condition_variable cv;
	std::thread worker;
	bool started = false;
	bool stop = false;
	bool dirty = false;
	uint64_t generation = 0; ///< Bumped on every Update()
	discord_rpc::Presence desired;

	// Worker-thread state
	HANDLE pipe = INVALID_HANDLE_VALUE;
	std::string connected_id;
	Clock::time_point last_attempt{};
	Clock::time_point last_send{};
	int64_t start_time = static_cast<int64_t>(std::time(nullptr));
	unsigned nonce = 0;

	bool Write(uint32_t opcode, std::string const& json) {
		std::vector<char> buf(8 + json.size());
		uint32_t len = static_cast<uint32_t>(json.size());
		memcpy(buf.data(), &opcode, 4);
		memcpy(buf.data() + 4, &len, 4);
		memcpy(buf.data() + 8, json.data(), json.size());
		DWORD written = 0;
		return WriteFile(pipe, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr)
			&& written == buf.size();
	}

	bool ReadExact(char *dst, DWORD size, Clock::time_point deadline) {
		while (size > 0) {
			DWORD avail = 0;
			if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr)) return false;
			if (avail == 0) {
				if (Clock::now() > deadline) return false;
				Sleep(20);
				continue;
			}
			DWORD got = 0;
			if (!ReadFile(pipe, dst, std::min(avail, size), &got, nullptr) || got == 0)
				return false;
			dst += got;
			size -= got;
		}
		return true;
	}

	/// Read one reply frame; returns false on error, timeout or close
	bool Read() {
		auto deadline = Clock::now() + std::chrono::seconds(3);
		uint32_t header[2];
		if (!ReadExact(reinterpret_cast<char *>(header), sizeof header, deadline)) return false;
		if (header[1] > 64 * 1024) return false;
		std::string payload(header[1], '\0');
		if (!ReadExact(payload.data(), header[1], deadline)) return false;
		if (header[0] == OP_CLOSE) {
			LOG_D("discord_rpc") << "Discord closed the connection: " << payload;
			return false;
		}
		return true;
	}

	void Disconnect() {
		if (pipe != INVALID_HANDLE_VALUE) {
			CloseHandle(pipe); // Discord clears the activity when the pipe closes
			pipe = INVALID_HANDLE_VALUE;
		}
		connected_id.clear();
	}

	bool Connect(std::string const& client_id) {
		last_attempt = Clock::now();
		for (int i = 0; i < 10; ++i) {
			std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
			pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
			if (pipe != INVALID_HANDLE_VALUE) break;
		}
		if (pipe == INVALID_HANDLE_VALUE) return false;

		if (!Write(OP_HANDSHAKE, "{\"v\":1,\"client_id\":\"" + JsonEscape(client_id) + "\"}") || !Read()) {
			LOG_D("discord_rpc") << "Handshake failed";
			Disconnect();
			return false;
		}
		connected_id = client_id;
		LOG_I("discord_rpc") << "Connected to Discord";
		return true;
	}

	bool SendActivity(discord_rpc::Presence const& p) {
		std::string activity = "{\"details\":\"" + JsonEscape(ClampField(p.details)) + "\"";
		if (!p.state.empty())
			activity += ",\"state\":\"" + JsonEscape(ClampField(p.state)) + "\"";
		activity += ",\"timestamps\":{\"start\":" + std::to_string(start_time) + "}";
		if (!p.large_image.empty()) {
			activity += ",\"assets\":{\"large_image\":\"" + JsonEscape(p.large_image) + "\"";
			if (!p.large_text.empty())
				activity += ",\"large_text\":\"" + JsonEscape(ClampField(p.large_text)) + "\"";
			activity += "}";
		}
		activity += "}";

		std::string json = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":"
			+ std::to_string(GetCurrentProcessId())
			+ ",\"activity\":" + activity + "},\"nonce\":\""
			+ std::to_string(++nonce) + "\"}";

		last_send = Clock::now();
		return Write(OP_FRAME, json) && Read();
	}

	void Run() {
		std::unique_lock<std::mutex> lock(mutex);
		while (!stop) {
			cv.wait_for(lock, std::chrono::seconds(1));
			if (stop) break;

			discord_rpc::Presence p = desired;
			uint64_t seen_generation = generation;
			bool need_send = dirty;
			lock.unlock();

			if (!p.enabled || p.client_id.empty()) {
				Disconnect();
				need_send = false;
			}
			else {
				if (pipe != INVALID_HANDLE_VALUE && connected_id != p.client_id)
					Disconnect();
				if (pipe == INVALID_HANDLE_VALUE && Clock::now() - last_attempt >= kReconnectInterval) {
					if (Connect(p.client_id))
						need_send = true; // (re)publish after every connect
				}
				if (pipe == INVALID_HANDLE_VALUE)
					need_send = false;
				else if (need_send && Clock::now() - last_send >= kMinUpdateInterval) {
					if (!SendActivity(p)) {
						LOG_D("discord_rpc") << "Lost connection to Discord";
						Disconnect();
					}
				}
				else
					need_send = false; // too soon; keep dirty and retry next tick
			}

			lock.lock();
			// Only clear the flag if nothing newer arrived while we were sending
			if (need_send && generation == seen_generation) dirty = false;
			else if (pipe == INVALID_HANDLE_VALUE && p.enabled) dirty = true;
		}
		lock.unlock();
		Disconnect();
	}

public:
	~Client() { Shutdown(); }

	void Update(discord_rpc::Presence const& p) {
		std::lock_guard<std::mutex> lock(mutex);
		if (stop) return;
		desired = p;
		dirty = true;
		++generation;
		if (!started) {
			started = true;
			last_attempt = Clock::now() - kReconnectInterval;
			last_send = Clock::now() - kMinUpdateInterval;
			worker = std::thread([this] { Run(); });
		}
		cv.notify_one();
	}

	void Shutdown() {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stop = true;
		}
		cv.notify_one();
		if (worker.joinable()) worker.join();
	}
};

Client& GetClient() {
	static Client client;
	return client;
}
}

namespace discord_rpc {
void Update(Presence const& presence) { GetClient().Update(presence); }
void Shutdown() { GetClient().Shutdown(); }
}

#else // !_WIN32

namespace discord_rpc {
void Update(Presence const&) { }
void Shutdown() { }
}

#endif
