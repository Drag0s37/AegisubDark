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

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace agi::ass {

/// Settings for automatic two-row line breaking
struct LineBreakOptions {
	/// Maximum number of visible characters per row
	int max_chars = 42;
	/// Prefer the bottom row to be longer than the top one
	bool bottom_longer = true;
	/// Re-check lines that already contain \N (otherwise they are left alone)
	bool fix_existing = true;
	/// Extra words after which a line must never be broken (lowercase)
	std::vector<std::string> extra_glue;
	/// Extra word pairs that must never be separated (lowercase)
	std::vector<std::pair<std::string, std::string>> extra_phrases;
};

enum class LineBreakResult {
	Unchanged,   ///< Short enough, nothing to do
	AlreadyGood, ///< Had a \N in an acceptable place, left as-is
	Added,       ///< A \N was added
	Moved,       ///< An existing \N was moved (or rows were rebuilt)
	Removed,     ///< An unnecessary \N was removed
	Manual,      ///< No acceptable break point; left as-is for manual work
	Skipped      ///< Sign or drawing (\pos, \move, \p); not touched
};

struct LineBreakOutcome {
	LineBreakResult result = LineBreakResult::Unchanged;
	/// New text; identical to the input unless result is Added/Moved/Removed
	std::string text;
};

/// Split a subtitle line into at most two rows, choosing the break point
/// following Romanian subtitling conventions: never inside tight groups
/// (auxiliary + verb, preposition + noun, "o să", "pentru că", ...), prefer
/// punctuation and conjunctions, keep rows within max_chars and, by default,
/// make the bottom row the longer one. Override tags are never split.
LineBreakOutcome BreakLine(std::string_view text, LineBreakOptions const& opt);

/// Parse a user rules file: one word per line (never break after it) or two
/// words (never separate them). Lines starting with '#' are comments.
void ParseLineBreakRules(std::string_view contents, LineBreakOptions& opt);

} // namespace agi::ass
