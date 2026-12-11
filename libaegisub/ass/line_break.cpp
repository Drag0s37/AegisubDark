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

#include <libaegisub/ass/line_break.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <optional>
#include <set>

namespace agi::ass {
namespace {

// Words after which a row must never end: prepositions, articles and
// numerals, auxiliaries, negation, clitic pronouns, "să", subordinators,
// conjunctions (break before them, not after) and titles.
constexpr std::string_view kGlueAfter[] = {
	// prepositions
	"a", "la", "în", "in", "pe", "cu", "de", "din", "spre", "prin", "pentru",
	"fără", "fara", "despre", "sub", "peste", "între", "intre", "către", "catre",
	"după", "dupa", "până", "pana", "lângă", "langa", "contra", "asupra",
	"împotriva", "impotriva", "datorită", "datorita", "printre", "dintre",
	"dinspre", "înspre", "inspre", "de-a", "pân-la", "de-la",
	// articles, numerals, quantifiers
	"un", "o", "niște", "nişte", "niste", "unei", "unui", "unor", "al", "ai",
	"ale", "cel", "cea", "cei", "cele", "lui", "doi", "două", "doua", "trei",
	"patru", "cinci", "șase", "şase", "sase", "șapte", "şapte", "sapte", "opt",
	"nouă", "noua", "zece", "câțiva", "câteva", "cativa", "cateva", "mulți",
	"multi", "multe", "puțini", "puține", "putini", "putine", "fiecare",
	"orice", "vreun", "vreo", "acest", "această", "aceasta", "acești",
	"aceste", "acel", "acea", "acei", "acele", "toți", "toti", "toate", "tot",
	// auxiliaries (perfect, future, conditional)
	"am", "ați", "ati", "au", "aș", "as", "ar", "vom", "veți", "veti", "vor",
	"voi", "vei", "va", "fi",
	// negation and adverbs that bind to the next word
	"nu", "n-", "nici", "mai", "foarte", "prea", "cam", "chiar", "deja",
	// clitic pronouns
	"mă", "ma", "te", "se", "ne", "vă", "îmi", "imi", "îți", "iti", "își",
	"isi", "ni", "vi", "li", "le", "îl", "il", "îi", "ii", "mi", "ți", "ti",
	// "să" and subordinators / conjunctions
	"să", "sa", "ca", "că", "ce", "cine", "care", "dacă", "daca", "când",
	"cand", "unde", "cum", "și", "şi", "si", "iar", "dar", "sau", "ori",
	"însă", "insa", "deci", "fiindcă", "fiindca", "deși", "desi",
	// titles
	"domnul", "doamna", "domnișoara", "domnisoara", "dl.", "dna.", "dr.",
	"d-l", "d-na", "prof.",
};

// Words that must stay attached to the previous word: possessives and
// demonstratives that follow a noun.
constexpr std::string_view kGlueBefore[] = {
	"meu", "mea", "mei", "mele", "tău", "tau", "ta", "tăi", "tai", "tale",
	"său", "săi", "sai", "sale", "nostru", "noastră", "noastra", "noștri",
	"nostri", "noastre", "vostru", "voastră", "voastra", "voștri", "vostri",
	"voastre", "ăsta", "asta", "ăla", "ala", "aia", "ăia", "alea", "ăștia",
	"astia", "astea", "acesta", "acela", "aceea", "aceia", "acelea",
};

// Word pairs that must never be separated (in addition to kGlueAfter).
constexpr std::pair<std::string_view, std::string_view> kPhrases[] = {
	{"timp", "ce"}, {"înainte", "să"}, {"înainte", "de"}, {"inainte", "sa"},
	{"inainte", "de"}, {"așa", "că"}, {"asa", "ca"}, {"chiar", "dacă"},
	{"chiar", "daca"}, {"de", "fapt"}, {"din", "nou"}, {"cel", "puțin"},
	{"cel", "putin"}, {"o", "dată"}, {"o", "data"}, {"măcar", "să"},
	{"macar", "sa"}, {"decât", "să"}, {"decat", "sa"},
};

// Words a row may start with (a break right before them reads well).
constexpr std::string_view kBreakBefore[] = {
	"și", "şi", "si", "iar", "dar", "însă", "insa", "sau", "ori", "că", "ca",
	"care", "deci", "dacă", "daca", "când", "cand", "unde", "fiindcă",
	"fiindca", "pentru", "deși", "desi", "până", "pana", "după", "dupa",
	"încât", "incat", "decât", "decat",
};

template<size_t N>
bool Contains(std::string_view const (&list)[N], std::string_view word) {
	return std::find(std::begin(list), std::end(list), word) != std::end(list);
}

size_t Utf8Length(std::string_view s) {
	size_t n = 0;
	for (unsigned char c : s)
		if ((c & 0xC0) != 0x80) ++n;
	return n;
}

/// Visible text of a token: override blocks removed, \h as a space
std::string Visible(std::string_view raw) {
	std::string out;
	bool in_tag = false;
	for (size_t i = 0; i < raw.size(); ++i) {
		char c = raw[i];
		if (in_tag) {
			if (c == '}') in_tag = false;
			continue;
		}
		if (c == '{') { in_tag = true; continue; }
		if (c == '\\' && i + 1 < raw.size() && raw[i + 1] == 'h') {
			out += ' ';
			++i;
			continue;
		}
		out += c;
	}
	return out;
}

std::string LowerRo(std::string s) {
	static constexpr std::pair<std::string_view, std::string_view> map[] = {
		{"Ă", "ă"}, {"Â", "â"}, {"Î", "î"}, {"Ș", "ș"}, {"Ş", "ș"}, {"ş", "ș"},
		{"Ț", "ț"}, {"Ţ", "ț"}, {"ţ", "ț"},
	};
	for (auto& c : s)
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
	for (auto const& [from, to] : map) {
		for (size_t pos = s.find(from); pos != std::string::npos; pos = s.find(from, pos + to.size()))
			s.replace(pos, from.size(), to);
	}
	return s;
}

constexpr std::string_view kOpeners[] = {"\"", "'", "„", "“", "«", "(", "[", "¿", "¡", "-", "–", "—", "…"};
constexpr std::string_view kClosers[] = {"\"", "'", "”", "“", "»", ")", "]"};
constexpr std::string_view kStrongPunct[] = {".", "!", "?", "…"};
constexpr std::string_view kWeakPunct[] = {",", ";", ":"};

template<size_t N>
bool StripPrefix(std::string& s, std::string_view const (&list)[N]) {
	for (auto p : list) {
		if (s.size() > p.size() && s.starts_with(p)) { s.erase(0, p.size()); return true; }
	}
	return false;
}

template<size_t N>
bool StripSuffix(std::string& s, std::string_view const (&list)[N]) {
	for (auto p : list) {
		if (s.size() >= p.size() && s.ends_with(p)) { s.erase(s.size() - p.size()); return true; }
	}
	return false;
}

enum class Punct { None, Weak, Strong };

struct Token {
	std::string raw;   ///< Original text including override tags
	std::string word;  ///< Lowercase word without surrounding punctuation
	size_t length = 0; ///< Visible length in characters
	Punct punct = Punct::None;
	bool dash = false; ///< Starts with a dialogue dash
	bool number = false;
};

Token MakeToken(std::string raw) {
	Token t;
	t.raw = std::move(raw);
	std::string vis = Visible(t.raw);
	t.length = Utf8Length(vis);

	t.dash = vis.starts_with("-") || vis.starts_with("–") || vis.starts_with("—");

	std::string tail = vis;
	while (StripSuffix(tail, kClosers)) {}
	if (StripSuffix(tail, kStrongPunct) || tail.ends_with("...")) t.punct = Punct::Strong;
	else if (StripSuffix(tail, kWeakPunct)) t.punct = Punct::Weak;

	std::string word = LowerRo(vis);
	while (StripPrefix(word, kOpeners)) {}
	bool changed = true;
	while (changed) {
		changed = StripSuffix(word, kClosers) || StripSuffix(word, kStrongPunct) || StripSuffix(word, kWeakPunct);
	}
	t.word = word;
	t.number = !word.empty() && std::all_of(word.begin(), word.end(), [](char c) {
		return (c >= '0' && c <= '9') || c == '.' || c == ',' || c == '%';
	}) && std::any_of(word.begin(), word.end(), [](char c) { return c >= '0' && c <= '9'; });
	return t;
}

struct Parsed {
	std::vector<Token> tokens;
	std::vector<bool> gap_had_break; ///< gap i is between tokens i and i+1
	int break_count = 0;
};

Parsed Parse(std::string_view text) {
	Parsed p;
	std::vector<std::string> raws;
	std::vector<bool> gaps;
	std::string cur;
	bool pending_break = false;
	bool in_tag = false;

	auto flush = [&] {
		if (cur.empty()) return;
		if (!raws.empty()) gaps.push_back(pending_break);
		raws.push_back(std::move(cur));
		cur.clear();
		pending_break = false;
	};

	for (size_t i = 0; i < text.size(); ++i) {
		char c = text[i];
		if (in_tag) {
			cur += c;
			if (c == '}') in_tag = false;
			continue;
		}
		if (c == '{') { in_tag = true; cur += c; continue; }
		if (c == '\\' && i + 1 < text.size() && (text[i + 1] == 'N' || text[i + 1] == 'n')) {
			++p.break_count;
			flush();
			pending_break = true;
			++i;
			continue;
		}
		if (c == ' ') { flush(); continue; }
		cur += c;
	}
	flush();

	// Tag-only tokens ("word {\i1} word") have no visible width; glue them to
	// a neighbour so a row never starts or ends with a bare tag.
	for (size_t i = 0; i < raws.size();) {
		if (raws.size() > 1 && Visible(raws[i]).empty()) {
			if (i + 1 < raws.size()) {
				raws[i + 1] = raws[i] + " " + raws[i + 1];
				gaps[i] = gaps[i] || (i > 0 && gaps[i - 1]);
				if (i > 0) gaps[i - 1] = gaps[i];
				gaps.erase(gaps.begin() + static_cast<std::ptrdiff_t>(i));
			}
			else {
				raws[i - 1] += " " + raws[i];
				gaps.pop_back();
			}
			raws.erase(raws.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		++i;
	}

	for (auto& r : raws) p.tokens.push_back(MakeToken(std::move(r)));
	p.gap_had_break = std::move(gaps);
	return p;
}

bool IsSign(std::string_view text) {
	return text.find("\\pos(") != std::string_view::npos
		|| text.find("\\move(") != std::string_view::npos
		|| text.find("\\org(") != std::string_view::npos
		|| [&] {
			for (size_t pos = text.find("\\p"); pos != std::string_view::npos; pos = text.find("\\p", pos + 2)) {
				if (pos + 2 < text.size() && text[pos + 2] >= '1' && text[pos + 2] <= '9') return true;
			}
			return false;
		}();
}

class Breaker {
	Parsed const& p;
	LineBreakOptions const& opt;
	std::vector<size_t> prefix; ///< prefix[i] = visible length of tokens [0, i) joined by spaces

public:
	Breaker(Parsed const& p, LineBreakOptions const& opt) : p(p), opt(opt) {
		prefix.push_back(0);
		for (size_t i = 0; i < p.tokens.size(); ++i)
			prefix.push_back(prefix.back() + p.tokens[i].length + (i ? 1 : 0));
	}

	size_t Total() const { return prefix.back(); }
	size_t Top(size_t gap) const { return prefix[gap + 1]; }
	size_t Bottom(size_t gap) const { return Total() - Top(gap) - 1; }

	bool Forbidden(size_t gap) const {
		Token const& a = p.tokens[gap];
		Token const& b = p.tokens[gap + 1];
		if (a.punct != Punct::None) return false;
		if (Contains(kGlueAfter, a.word) || a.number) return true;
		if (std::find(opt.extra_glue.begin(), opt.extra_glue.end(), a.word) != opt.extra_glue.end()) return true;
		if (Contains(kGlueBefore, b.word)) return true;
		for (auto const& [x, y] : kPhrases)
			if (a.word == x && b.word == y) return true;
		for (auto const& [x, y] : opt.extra_phrases)
			if (a.word == x && b.word == y) return true;
		return false;
	}

	bool Valid(size_t gap) const {
		return !Forbidden(gap)
			&& Top(gap) <= static_cast<size_t>(opt.max_chars)
			&& Bottom(gap) <= static_cast<size_t>(opt.max_chars);
	}

	int Score(size_t gap) const {
		int top = static_cast<int>(Top(gap));
		int bottom = static_cast<int>(Bottom(gap));
		int score = std::abs(top - bottom);
		// A longer top row is only a last resort: punctuation must never win over it
		constexpr int top_longer_penalty = 100;
		if (opt.bottom_longer && top > bottom) score += top_longer_penalty + (top - bottom) * 2;
		switch (p.tokens[gap].punct) {
			case Punct::Strong: score -= 14; break;
			case Punct::Weak: score -= 9; break;
			case Punct::None: break;
		}
		if (Contains(kBreakBefore, p.tokens[gap + 1].word)) score -= 5;
		constexpr int short_row = 10;
		if (p.tokens[gap].punct == Punct::None) {
			if (top < short_row) score += (short_row - top) * 2;
			if (bottom < short_row) score += (short_row - bottom) * 2;
		}
		return score;
	}

	std::optional<size_t> Best() const {
		std::optional<size_t> best;
		int best_score = std::numeric_limits<int>::max();
		for (size_t gap = 0; gap + 1 < p.tokens.size(); ++gap) {
			if (!Valid(gap)) continue;
			int s = Score(gap);
			if (s < best_score) { best_score = s; best = gap; }
		}
		return best;
	}

	/// Index of the gap before the second speaker in "- A - B" dialogue
	std::optional<size_t> DialogueGap() const {
		if (p.tokens.size() < 2 || !p.tokens.front().dash) return std::nullopt;
		std::optional<size_t> found;
		for (size_t i = 1; i < p.tokens.size(); ++i) {
			if (!p.tokens[i].dash) continue;
			if (found) return std::nullopt; // three or more speakers: leave it
			found = i - 1;
		}
		return found;
	}

	std::string Build(std::optional<size_t> gap) const {
		std::string out;
		for (size_t i = 0; i < p.tokens.size(); ++i) {
			if (i) out += (gap && *gap == i - 1) ? "\\N" : " ";
			out += p.tokens[i].raw;
		}
		return out;
	}
};

} // namespace

LineBreakOutcome BreakLine(std::string_view text, LineBreakOptions const& opt) {
	LineBreakOutcome out{LineBreakResult::Unchanged, std::string(text)};
	if (IsSign(text)) {
		out.result = LineBreakResult::Skipped;
		return out;
	}

	Parsed p = Parse(text);
	if (p.tokens.size() < 2) return out;
	if (p.break_count > 0 && !opt.fix_existing) {
		out.result = LineBreakResult::AlreadyGood;
		return out;
	}

	Breaker b(p, opt);
	std::vector<size_t> original;
	for (size_t i = 0; i < p.gap_had_break.size(); ++i)
		if (p.gap_had_break[i]) original.push_back(i);
	bool had_break = p.break_count > 0;

	auto apply = [&](std::optional<size_t> gap) {
		out.text = b.Build(gap);
		out.result = !gap ? LineBreakResult::Removed
			: had_break ? LineBreakResult::Moved
			: LineBreakResult::Added;
		return out;
	};

	if (auto dialogue = b.DialogueGap()) {
		if (original.size() == 1 && original[0] == *dialogue && p.break_count == 1) {
			out.result = LineBreakResult::AlreadyGood;
			return out;
		}
		return apply(dialogue);
	}

	if (b.Total() <= static_cast<size_t>(opt.max_chars)) {
		if (!had_break) return out;
		return apply(std::nullopt);
	}

	auto best = b.Best();
	if (!best) {
		out.result = LineBreakResult::Manual;
		return out;
	}

	// Keep a break the translator already placed if it is acceptable
	constexpr int tolerance = 8;
	if (original.size() == 1 && p.break_count == 1 && b.Valid(original[0])
		&& b.Score(original[0]) <= b.Score(*best) + tolerance) {
		out.result = LineBreakResult::AlreadyGood;
		return out;
	}

	return apply(best);
}

void ParseLineBreakRules(std::string_view contents, LineBreakOptions& opt) {
	size_t start = 0;
	while (start <= contents.size()) {
		size_t end = contents.find('\n', start);
		if (end == std::string_view::npos) end = contents.size();
		std::string line(contents.substr(start, end - start));
		start = end + 1;

		if (auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
		std::vector<std::string> words;
		std::string cur;
		for (char c : line) {
			if (c == ' ' || c == '\t' || c == '\r') {
				if (!cur.empty()) words.push_back(LowerRo(std::move(cur)));
				cur.clear();
			}
			else cur += c;
		}
		if (!cur.empty()) words.push_back(LowerRo(std::move(cur)));

		if (words.size() == 1) opt.extra_glue.push_back(words[0]);
		else if (words.size() == 2) opt.extra_phrases.emplace_back(words[0], words[1]);
		if (end == contents.size()) break;
	}
}

} // namespace agi::ass
