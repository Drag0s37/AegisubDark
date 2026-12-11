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

/// @file dialog_auto_line_break.cpp
/// @brief Automatic \N placement for two-row subtitles
/// @ingroup tools_ui

#include "ass_dialogue.h"
#include "ass_file.h"
#include "compat.h"
#include "dialogs.h"
#include "format.h"
#include "include/aegisub/context.h"
#include "options.h"
#include "selection_controller.h"

#include <libaegisub/ass/line_break.h>
#include <libaegisub/fs.h>
#include <libaegisub/io.h>
#include <libaegisub/path.h>

#include <iterator>
#include <sstream>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/msgdlg.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/utils.h>

namespace {

constexpr const char *kRulesTemplate =
	"# Auto Line Break - reguli suplimentare\n"
	"#\n"
	"# Un cuvant pe linie: dupa acest cuvant nu se rupe niciodata randul.\n"
	"#   exemplu:  foarte\n"
	"#\n"
	"# Doua cuvinte pe linie: aceste doua cuvinte nu se despart niciodata.\n"
	"#   exemplu:  de fapt\n"
	"#\n"
	"# Liniile care incep cu # sunt ignorate. Diacriticele sunt acceptate.\n"
	"# Regulile de baza (prepozitii, articole, auxiliare, pronume, \"sa\" etc.)\n"
	"# sunt deja incluse in program; aici adaugi doar ce iti mai trebuie.\n"
	"\n";

agi::fs::path RulesPath() {
	return config::path->Decode("?user/line_break_ro.txt");
}

void LoadRules(agi::ass::LineBreakOptions& opt) {
	auto path = RulesPath();
	if (!agi::fs::FileExists(path)) return;
	try {
		auto stream = agi::io::Open(path);
		std::string contents{std::istreambuf_iterator<char>(*stream), std::istreambuf_iterator<char>()};
		agi::ass::ParseLineBreakRules(contents, opt);
	}
	catch (...) {
		// A broken rules file must never block the tool
	}
}

void OpenRulesFile(wxWindow *parent) {
	auto path = RulesPath();
	try {
		if (!agi::fs::FileExists(path)) {
			agi::fs::CreateDirectory(path.parent_path());
			agi::io::Save(path).Get() << kRulesTemplate;
		}
	}
	catch (...) {
		wxMessageBox(_("Could not create the rules file."), _("Auto Line Break"), wxOK | wxICON_ERROR, parent);
		return;
	}
	if (!wxLaunchDefaultApplication(wxString(path.wstring())))
		wxMessageBox(wxString(path.wstring()), _("Auto Line Break"), wxOK | wxICON_INFORMATION, parent);
}

struct Counts {
	int added = 0, moved = 0, removed = 0, good = 0, manual = 0, skipped = 0, unchanged = 0;
};

} // namespace

void ShowAutoLineBreakDialog(agi::Context *c) {
	wxDialog d(c->parent, -1, _("Auto Line Break"));

	wxString scopes[] = { _("&Selected lines"), _("&All lines") };
	auto scope = new wxRadioBox(&d, -1, _("Apply to"), wxDefaultPosition, wxDefaultSize, 2, scopes, 1);
	scope->SetSelection(OPT_GET("Tool/Auto Line Break/All Lines")->GetBool() ? 1 : 0);

	auto max_chars = new wxSpinCtrl(&d, -1, "", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 10, 200,
		static_cast<int>(OPT_GET("Tool/Auto Line Break/Max Chars")->GetInt()));

	auto bottom_longer = new wxCheckBox(&d, -1, _("&Bottom row longer than the top one"));
	bottom_longer->SetValue(OPT_GET("Tool/Auto Line Break/Bottom Longer")->GetBool());

	auto fix_existing = new wxCheckBox(&d, -1, _("&Check and fix existing line breaks"));
	fix_existing->SetValue(OPT_GET("Tool/Auto Line Break/Fix Existing")->GetBool());

	auto rules = new wxButton(&d, -1, _("&Edit rules..."));
	rules->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { OpenRulesFile(&d); });

	auto max_sizer = new wxBoxSizer(wxHORIZONTAL);
	max_sizer->Add(new wxStaticText(&d, -1, _("Maximum characters per row:")), wxSizerFlags().Center().Border(wxRIGHT));
	max_sizer->Add(max_chars, wxSizerFlags().Center());

	auto options = new wxStaticBoxSizer(wxVERTICAL, &d, _("Options"));
	options->Add(max_sizer, wxSizerFlags().Border());
	options->Add(bottom_longer, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM));
	options->Add(fix_existing, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM));
	options->Add(rules, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM));

	auto info = new wxStaticText(&d, -1, _("Never splits inside phrases (preposition + word, auxiliary + verb, \"să\" + verb...).\nSigns (\\pos, \\move, drawings) and comments are skipped."));

	auto sizer = new wxBoxSizer(wxVERTICAL);
	sizer->Add(scope, wxSizerFlags().Expand().Border());
	sizer->Add(options, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM));
	sizer->Add(info, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxBOTTOM));
	sizer->Add(d.CreateStdDialogButtonSizer(wxOK | wxCANCEL), wxSizerFlags().Expand().Border(wxALL & ~wxTOP));
	d.SetSizerAndFit(sizer);
	d.CenterOnParent();

	if (d.ShowModal() != wxID_OK) return;

	bool all = scope->GetSelection() == 1;
	OPT_SET("Tool/Auto Line Break/All Lines")->SetBool(all);
	OPT_SET("Tool/Auto Line Break/Max Chars")->SetInt(max_chars->GetValue());
	OPT_SET("Tool/Auto Line Break/Bottom Longer")->SetBool(bottom_longer->GetValue());
	OPT_SET("Tool/Auto Line Break/Fix Existing")->SetBool(fix_existing->GetValue());

	agi::ass::LineBreakOptions opt;
	opt.max_chars = max_chars->GetValue();
	opt.bottom_longer = bottom_longer->GetValue();
	opt.fix_existing = fix_existing->GetValue();
	LoadRules(opt);

	auto const& sel = c->selectionController->GetSelectedSet();
	Counts n;
	Selection manual;
	AssDialogue *first_manual = nullptr;
	for (auto& line : c->ass->Events) {
		if (line.Comment) continue;
		if (!all && !sel.count(&line)) continue;

		auto out = agi::ass::BreakLine(line.Text.get(), opt);
		switch (out.result) {
			case agi::ass::LineBreakResult::Added:       ++n.added; break;
			case agi::ass::LineBreakResult::Moved:       ++n.moved; break;
			case agi::ass::LineBreakResult::Removed:     ++n.removed; break;
			case agi::ass::LineBreakResult::AlreadyGood: ++n.good; break;
			case agi::ass::LineBreakResult::Manual:      ++n.manual; manual.insert(&line); if (!first_manual) first_manual = &line; break;
			case agi::ass::LineBreakResult::Skipped:     ++n.skipped; break;
			case agi::ass::LineBreakResult::Unchanged:   ++n.unchanged; break;
		}
		if (out.text != line.Text.get())
			line.Text = out.text;
	}

	if (n.added + n.moved + n.removed > 0)
		c->ass->Commit(_("auto line break"), AssFile::COMMIT_DIAG_TEXT);

	if (!manual.empty())
		c->selectionController->SetSelectionAndActive(manual, first_manual);

	wxString summary = fmt_tl(
		"Line breaks added: %d\nLine breaks moved: %d\nUnnecessary line breaks removed: %d\nAlready correct: %d\nSigns skipped: %d",
		n.added, n.moved, n.removed, n.good, n.skipped);
	if (n.manual)
		summary += "\n\n" + fmt_tl("%d lines have no good place for a line break and were left unchanged. They are now selected so you can fix them by hand.", n.manual);
	wxMessageBox(summary, _("Auto Line Break"), wxOK | wxICON_INFORMATION, c->parent);
}
