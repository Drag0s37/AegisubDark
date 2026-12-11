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

#include <main.h>

using namespace agi::ass;

namespace {
LineBreakOutcome Brk(std::string_view text, int max = 42) {
	LineBreakOptions opt;
	opt.max_chars = max;
	return BreakLine(text, opt);
}
}

TEST(lagi_line_break, short_line_unchanged) {
	auto r = Brk("Nu știu ce să zic.");
	EXPECT_EQ(LineBreakResult::Unchanged, r.result);
	EXPECT_EQ("Nu știu ce să zic.", r.text);
}

TEST(lagi_line_break, adds_break_bottom_longer) {
	auto r = Brk("Nu știu dacă o să pot să vin mâine la petrecerea ta de ziua ta.");
	EXPECT_EQ(LineBreakResult::Added, r.result);
	auto pos = r.text.find("\\N");
	ASSERT_NE(std::string::npos, pos);
	// bottom row must not be shorter than the top one
	EXPECT_LE(pos, r.text.size() - pos - 2);
	// never right after a glue word
	std::string top = r.text.substr(0, pos);
	for (auto w : {" la", " o", " să", " de", " ta"})
		EXPECT_FALSE(top.ends_with(w)) << r.text;
}

TEST(lagi_line_break, prefers_punctuation) {
	auto r = Brk("Te-am sunat de trei ori, dar nu mi-ai răspuns deloc la telefon.");
	EXPECT_EQ("Te-am sunat de trei ori,\\Ndar nu mi-ai răspuns deloc la telefon.", r.text);
}

TEST(lagi_line_break, never_after_preposition_or_auxiliary) {
	auto r = Brk("Mi-a spus că a fost ieri la magazinul din colțul străzii noastre.");
	ASSERT_NE(LineBreakResult::Manual, r.result);
	auto pos = r.text.find("\\N");
	ASSERT_NE(std::string::npos, pos);
	std::string top = r.text.substr(0, pos);
	for (auto w : {" la", " din", " a", " că"})
		EXPECT_FALSE(top.ends_with(w)) << r.text;
	EXPECT_FALSE(r.text.substr(pos + 2).starts_with("noastre")) << r.text;
}

TEST(lagi_line_break, dialogue_split_before_second_dash) {
	auto r = Brk("- Ai venit? - Da, chiar acum am ajuns acasă.");
	EXPECT_EQ(LineBreakResult::Added, r.result);
	EXPECT_EQ("- Ai venit?\\N- Da, chiar acum am ajuns acasă.", r.text);
}

TEST(lagi_line_break, dialogue_already_good) {
	auto r = Brk("- Ai venit?\\N- Da.");
	EXPECT_EQ(LineBreakResult::AlreadyGood, r.result);
}

TEST(lagi_line_break, removes_unneeded_break) {
	auto r = Brk("Hai\\Nacasă.");
	EXPECT_EQ(LineBreakResult::Removed, r.result);
	EXPECT_EQ("Hai acasă.", r.text);
}

TEST(lagi_line_break, keeps_good_existing_break) {
	std::string text = "Te-am sunat de trei ori,\\Ndar nu mi-ai răspuns deloc la telefon.";
	auto r = Brk(text);
	EXPECT_EQ(LineBreakResult::AlreadyGood, r.result);
	EXPECT_EQ(text, r.text);
}

TEST(lagi_line_break, moves_bad_existing_break) {
	auto r = Brk("Te-am sunat de trei ori, dar nu mi-ai\\Nrăspuns deloc la telefon.");
	EXPECT_EQ(LineBreakResult::Moved, r.result);
	EXPECT_EQ("Te-am sunat de trei ori,\\Ndar nu mi-ai răspuns deloc la telefon.", r.text);
}

TEST(lagi_line_break, rebuilds_three_rows) {
	auto r = Brk("Te-am sunat\\Nde trei ori,\\Ndar nu mi-ai răspuns deloc la telefon.");
	EXPECT_EQ(LineBreakResult::Moved, r.result);
	EXPECT_EQ("Te-am sunat de trei ori,\\Ndar nu mi-ai răspuns deloc la telefon.", r.text);
}

TEST(lagi_line_break, lowercase_n_is_treated_as_break) {
	auto r = Brk("Hai\\nacasă.");
	EXPECT_EQ(LineBreakResult::Removed, r.result);
	EXPECT_EQ("Hai acasă.", r.text);
}

TEST(lagi_line_break, tags_preserved_and_not_counted) {
	auto r = Brk("{\\i1}Te-am sunat de trei ori,{\\i0} dar nu mi-ai răspuns deloc la telefon.");
	EXPECT_EQ("{\\i1}Te-am sunat de trei ori,{\\i0}\\Ndar nu mi-ai răspuns deloc la telefon.", r.text);
}

TEST(lagi_line_break, signs_skipped) {
	auto r = Brk("{\\pos(100,200)}Un text foarte lung care nu ar trebui să fie atins deloc aici.");
	EXPECT_EQ(LineBreakResult::Skipped, r.result);
	r = Brk("{\\p1}m 0 0 l 100 0 100 100 0 100 0 0 0 0 0 0 0 0 0 0 0 0 0 0");
	EXPECT_EQ(LineBreakResult::Skipped, r.result);
}

TEST(lagi_line_break, manual_when_no_valid_break) {
	auto r = Brk("Supercalifragilisticexpialidociousssssssss cuvântlungfoartelungtotal", 30);
	EXPECT_EQ(LineBreakResult::Manual, r.result);
	EXPECT_EQ("Supercalifragilisticexpialidociousssssssss cuvântlungfoartelungtotal", r.text);
}

TEST(lagi_line_break, fix_existing_off_leaves_breaks) {
	LineBreakOptions opt;
	opt.fix_existing = false;
	auto r = BreakLine("Hai\\Nacasă.", opt);
	EXPECT_EQ("Hai\\Nacasă.", r.text);
}

TEST(lagi_line_break, user_rules) {
	LineBreakOptions opt;
	ParseLineBreakRules("# comentariu\nfoarte\r\nde fapt\n\n  Bine   ales  \n", opt);
	ASSERT_EQ(1u, opt.extra_glue.size());
	EXPECT_EQ("foarte", opt.extra_glue[0]);
	ASSERT_EQ(2u, opt.extra_phrases.size());
	EXPECT_EQ("bine", opt.extra_phrases[1].first);
	EXPECT_EQ("ales", opt.extra_phrases[1].second);
}

TEST(lagi_line_break, utf8_length_counts_characters) {
	// 40 visible characters with diacritics: fits in 42, must stay on one row
	auto r = Brk("Știți că își țin ușile închise și ași?");
	EXPECT_EQ(LineBreakResult::Unchanged, r.result);
}

TEST(lagi_line_break, top_row_never_longer_when_avoidable) {
	// The comma would give a longer top row (34 / 27): a shorter top row wins
	auto r = Brk("Am încercat să te sun de trei ori, dar nu mi-ai răspuns deloc.");
	auto pos = r.text.find("\\N");
	ASSERT_NE(std::string::npos, pos) << r.text;
	EXPECT_LE(pos, r.text.size() - pos - 2) << r.text;
}
