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

/// @file discord_rpc.h
/// @brief Minimal, dependency-free Discord Rich Presence client
///
/// Talks to the local Discord client over its IPC pipe from a background
/// thread, so the UI never blocks. Presence updates are coalesced and rate
/// limited; if Discord isn't running the client quietly retries.

#pragma once

#include <string>

namespace discord_rpc {

/// Discord application used for Aegisub's presence (shows as "Aegisub",
/// with the "aegisub" image asset)
inline constexpr const char *kApplicationId = "592657785368477728";

/// Image asset shown in the presence (fixed, not configurable)
inline constexpr const char *kLargeImage = "aegisub";

struct Presence {
	bool enabled = false;
	std::string client_id;   ///< Discord application ID
	std::string details;     ///< First line (UTF-8)
	std::string state;       ///< Second line (UTF-8)
	std::string large_image; ///< Asset key or https URL; may be empty
	std::string large_text;  ///< Tooltip for the large image
};

/// Set the presence that should be shown. Cheap; may be called often.
void Update(Presence const& presence);

/// Clear the presence and stop the background thread
void Shutdown();

}
