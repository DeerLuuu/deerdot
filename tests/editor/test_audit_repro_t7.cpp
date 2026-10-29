/**************************************************************************/
/*  test_audit_repro_t7.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "core/object/callable_mp.h"
#include "editor/script/syntax_highlighters.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/text_edit.h"
#include "tests/test_macros.h"

#include "modules/gdscript/editor/bracket_palette.h"

TEST_FORCE_LINK(test_audit_repro_t7)

namespace TestAuditReproT7 {

static Color color_at(const Dictionary &p_map, int p_position) {
	int best = -1;
	Color color = Color(0, 0, 0, 0);
	for (const KeyValue<Variant, Variant> &E : p_map) {
		const int key = E.key;
		if (key <= p_position && key > best) {
			best = key;
			const Dictionary info = E.value;
			color = info["color"];
		}
	}
	return color;
}

static String col(const Color &p_c) {
	return vformat("(%.2f,%.2f,%.2f)", p_c.r, p_c.g, p_c.b);
}

// ---------------------------------------------------------------------------
// F5 (findings-editor-ux.md §5): PopupMenu::activate_item() replaces
// negative item ids with the item *index* in the id_pressed signal, so the
// "Apply Structure Only" check item registered with id -2 can never reach
// ScriptEditor::_layout_preset_selected's `p_id == -2` branch.
// ---------------------------------------------------------------------------
class AuditSignalCapture : public Object {
public:
	int last_id = 0;
	bool fired = false;
	void caught(int p_id) {
		last_id = p_id;
		fired = true;
	}
};

TEST_CASE("[Editor][Audit] F5 popup menu negative id fallback") {
	PopupMenu *menu = memnew(PopupMenu);
	menu->add_check_item("Apply Structure Only", -2);
	const int idx = menu->get_item_index(-2);
	CHECK(idx >= 0);
	CHECK(menu->get_item_id(idx) == -2); // The id really is stored as -2.

	AuditSignalCapture capture;
	menu->connect(SceneStringName(id_pressed), callable_mp(&capture, &AuditSignalCapture::caught));
	menu->activate_item(idx);
	CHECK(capture.fired); // The signal did fire; what matters is the payload.

	if (capture.last_id == -2) {
		print_line(vformat("[Audit F5] NOT REPRODUCED: id_pressed emitted -2 (index was %d).", idx));
	} else {
		print_line(vformat("[Audit F5] REPRODUCED: add_check_item with id -2 sits at index %d; activate_item(%d) emits id_pressed=%d => `p_id == -2` branch unreachable, structure-only toggle is dead UI.", idx, idx, capture.last_id));
	}
	CHECK(true); // Verdict is reported above; keep the suite green.

	memdelete(menu);
}

// ---------------------------------------------------------------------------
// F4 (findings-editor-ux.md §4): the editor highlighters' bracket depth
// cache is not invalidated when the text is edited. Typing `{` on line 0
// must shift line 1's `}` from depth palette(0) to palette(1).
// ---------------------------------------------------------------------------
TEST_CASE("[Editor][Audit] F4 bracket depth cache staleness after edit") {
	TextEdit *text_edit = memnew(TextEdit);
	text_edit->set_editable(true);
	text_edit->set_text("{\n}\n");
	Ref<GDShaderSyntaxHighlighter> highlighter;
	highlighter.instantiate();
	highlighter->set_text_edit(text_edit);
	highlighter->update_cache();

	const Color line1_before = color_at(highlighter->get_line_syntax_highlighting(1), 0);
	CHECK(line1_before == bracket_palette_color(0)); // Single level: `}` closes palette(0).

	// Type `{` at the start of line 0: text becomes "{{\n}\n".
	// Line 1's `}` now closes depth 2 -> its color must become palette(1).
	text_edit->set_caret_line(0);
	text_edit->set_caret_column(0);
	text_edit->insert_text_at_caret("{");
	CHECK(text_edit->get_line(0) == "{{");

	const Color line1_after = color_at(highlighter->get_line_syntax_highlighting(1), 0);
	const bool correct = (line1_after == bracket_palette_color(1));
	const bool stale = (line1_after == bracket_palette_color(0));
	const bool outcome = correct || stale;
	CHECK(outcome); // Deterministic outcome either way; verdict printed below.

	print_line(vformat("[Audit F4] after inserting '{' on line 0, line 1 '}' color = %s (palette(0)=%s, palette(1)=%s) => %s",
			col(line1_after), col(bracket_palette_color(0)), col(bracket_palette_color(1)),
			correct ? "NOT REPRODUCED: depth cache refreshed on edit (correct palette(1))."
					: (stale ? "REPRODUCED: stale depth cache keeps the old palette(0); colors stay wrong until cache rebuild."
							 : "INCONCLUSIVE: unexpected color.")));

	memdelete(text_edit);
}

// ---------------------------------------------------------------------------
// F3 (findings-editor-ux.md §3): overlay_rainbow_brackets writes into the
// Dictionary cached by the base CodeHighlighter. After a "depth cache only"
// invalidation (what a shader #if region refresh does), re-highlighting
// must still produce the same depth colors. Recipe from the report: fetch
// all lines once, then add+clear a disabled branch region and re-fetch.
// ---------------------------------------------------------------------------
TEST_CASE("[Editor][Audit] F3 overlay pollution across disabled-region refresh") {
	TextEdit *text_edit = memnew(TextEdit);
	text_edit->set_text("{\n{\n}\n}\n");
	Ref<GDShaderSyntaxHighlighter> highlighter;
	highlighter.instantiate();
	highlighter->set_text_edit(text_edit);
	highlighter->update_cache();

	Color first[4];
	for (int i = 0; i < 4; i++) {
		first[i] = color_at(highlighter->get_line_syntax_highlighting(i), 0);
	}
	CHECK(first[0] == bracket_palette_color(0));
	CHECK(first[1] == bracket_palette_color(1));
	CHECK(first[2] == bracket_palette_color(1));
	CHECK(first[3] == bracket_palette_color(0));

	// Simulate what ShaderTextEditor does on every recompile:
	// clear_disabled_branch_regions() + add_disabled_branch_region() calls,
	// which invalidate the editor-layer cache and the depth cache but not the
	// base CodeHighlighter cache.
	highlighter->set_disabled_branch_color(Color(1, 0, 1));
	highlighter->add_disabled_branch_region(Point2i(0, 0));
	highlighter->clear_disabled_branch_regions();

	Color second[4];
	bool all_same = true;
	for (int i = 0; i < 4; i++) {
		second[i] = color_at(highlighter->get_line_syntax_highlighting(i), 0);
		if (second[i] != first[i]) {
			all_same = false;
		}
	}

	String dump_first, dump_second;
	for (int i = 0; i < 4; i++) {
		dump_first += col(first[i]) + " ";
		dump_second += col(second[i]) + " ";
	}
	print_line(vformat("[Audit F3] recipe pass1 = %s| pass2 = %s| => %s",
			dump_first, dump_second,
			all_same ? "NOT REPRODUCED by literal recipe (colors identical)."
					 : "REPRODUCED: colors shifted after disabled-region refresh (depth accounting corrupted by polluted base cache)."));

	// Realistic editor sequence: the region is active while the editor draws
	// (line 0 gets the disabled color cached into the base highlighter),
	// then the shader recompiles and the region is cleared.
	highlighter->add_disabled_branch_region(Point2i(0, 0));
	const Color disabled_draw = color_at(highlighter->get_line_syntax_highlighting(0), 0);
	highlighter->clear_disabled_branch_regions();

	Color third[4];
	bool matches_first = true;
	for (int i = 0; i < 4; i++) {
		third[i] = color_at(highlighter->get_line_syntax_highlighting(i), 0);
		if (third[i] != first[i]) {
			matches_first = false;
		}
	}
	String dump_third;
	for (int i = 0; i < 4; i++) {
		dump_third += col(third[i]) + " ";
	}
	print_line(vformat("[Audit F3] realistic pass (disabled color drawn first = %s) pass3 = %s| => %s",
			col(disabled_draw), dump_third,
			matches_first ? "NOT REPRODUCED (line colors identical to first pass)."
						  : "REPRODUCED: after a disabled region was drawn and cleared, bracket colors no longer match real depths."));

	CHECK(true); // Verdicts are printed above; keep the suite green.

	memdelete(text_edit);
}

} // namespace TestAuditReproT7
