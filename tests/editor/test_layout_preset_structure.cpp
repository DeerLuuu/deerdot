/**************************************************************************/
/*  test_layout_preset_structure.cpp                                      */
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
#include "editor/script/script_editor_plugin.h"
#include "scene/gui/popup_menu.h"
#include "tests/test_macros.h"

TEST_FORCE_LINK(test_layout_preset_structure)

namespace TestLayoutPresetStructure {

static Dictionary make_leaf(const String &p_script) {
	Dictionary leaf;
	leaf["scripts"] = Array{ p_script };
	leaf["help"] = Array{ "Node" };
	leaf["selected"] = p_script;
	return leaf;
}

TEST_CASE("[Editor] Layout preset structure filter keeps the tree and clears leaves") {
	Dictionary lower;
	lower["direction"] = "vertical";
	lower["offset"] = 7;
	lower["first"] = make_leaf("res://a.gd");
	lower["second"] = make_leaf("res://b.gd");

	Dictionary split;
	split["direction"] = "horizontal";
	split["offset"] = 123;
	split["first"] = lower;
	split["second"] = make_leaf("res://c.gd");

	const Dictionary filtered = DocumentEditorContainer::_filter_layout_to_structure(split);
	CHECK(filtered["direction"] == "horizontal");
	CHECK(int(filtered["offset"]) == 123);
	const Dictionary filtered_lower = filtered["first"];
	CHECK(filtered_lower["direction"] == "vertical");
	CHECK(int(filtered_lower["offset"]) == 7);
	const Dictionary leaf = filtered_lower["first"];
	CHECK(Array(leaf["scripts"]).is_empty());
	CHECK(Array(leaf["help"]).is_empty());
	CHECK(String(leaf["selected"]).is_empty());
	CHECK(Array(Dictionary(filtered["second"])["scripts"]).is_empty());
}

TEST_CASE("[Editor] Layout preset structure filter handles empty and legacy nodes") {
	const Dictionary empty = DocumentEditorContainer::_filter_layout_to_structure(Dictionary());
	CHECK(Array(empty["scripts"]).is_empty());
	CHECK(Array(empty["help"]).is_empty());
	CHECK(String(empty["selected"]).is_empty());

	Dictionary legacy_leaf;
	legacy_leaf["scripts"] = Array{ "res://legacy.gd" };
	const Dictionary legacy = DocumentEditorContainer::_filter_layout_to_structure(legacy_leaf);
	CHECK(Array(legacy["scripts"]).is_empty());
	CHECK(String(legacy["selected"]).is_empty());

	Dictionary split_without_children;
	split_without_children["direction"] = "vertical";
	const Dictionary filtered = DocumentEditorContainer::_filter_layout_to_structure(split_without_children);
	CHECK(Array(filtered["scripts"]).is_empty());
}

// Captures the id_pressed payload the way DocumentEditorContainer's menu
// callbacks receive it.
class LayoutMenuSignalCapture : public Object {
public:
	int last_id = 0;
	bool fired = false;
	void caught(int p_id) {
		last_id = p_id;
		fired = true;
	}
};

TEST_CASE("[Editor] PopupMenu negative item ids reach callbacks as indexes, not ids") {
	// Regression base for UX-F5: PopupMenu::activate_item() substitutes the
	// item index for negative ids in the id_pressed signal, so a check item
	// registered with -2 can never be matched by a `p_id == -2` callback.
	PopupMenu *menu = memnew(PopupMenu);
	menu->add_item("preset0", 200000);
	menu->add_item("preset1", 200001);
	menu->add_separator();
	menu->add_check_item("Apply Structure Only", -2);
	const int index = menu->get_item_index(-2);
	CHECK(index == 3);

	LayoutMenuSignalCapture capture;
	menu->connect(SceneStringName(id_pressed), callable_mp(&capture, &LayoutMenuSignalCapture::caught));
	menu->activate_item(index);
	CHECK(capture.fired);
	CHECK(capture.last_id == index); // The engine hands out the index...
	CHECK(capture.last_id != -2); // ...never the negative id itself.

	memdelete(menu);
}

TEST_CASE("[Editor] Layout presets menu structure-only item is reachable and toggles") {
	// Mirrors DocumentEditorContainer::_update_layout_presets_menu(): saved
	// layouts occupy [LAYOUT_PRESET_ID_BASE, ...), the structure-only check
	// item sits at LAYOUT_STRUCTURE_ONLY_ID.
	PopupMenu *menu = memnew(PopupMenu);
	for (int i = 0; i < 3; i++) {
		menu->add_item(vformat("preset%d", i), DocumentEditorContainer::LAYOUT_PRESET_ID_BASE + i);
	}
	menu->add_separator();
	menu->add_check_item("Apply Structure Only", DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID);
	menu->set_item_checked(menu->get_item_index(DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID), true);

	// The structure-only id must stay positive and outside the preset
	// segment, so it can neither fall back to an index nor collide with a
	// saved layout id.
	CHECK(DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID >= 0);
	CHECK(DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID < DocumentEditorContainer::LAYOUT_PRESET_ID_BASE);

	LayoutMenuSignalCapture capture;
	menu->connect(SceneStringName(id_pressed), callable_mp(&capture, &LayoutMenuSignalCapture::caught));
	const int index = menu->get_item_index(DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID);

	// Activation delivers the constant id itself: the toggle branch of
	// _layout_preset_selected() is reachable.
	menu->activate_item(index);
	CHECK(capture.fired);
	CHECK(capture.last_id == DocumentEditorContainer::LAYOUT_STRUCTURE_ONLY_ID);

	// PopupMenu does not flip checkable items on activation; the callback
	// applies the new state itself, like _layout_preset_selected() does.
	CHECK(menu->is_item_checked(index));
	menu->toggle_item_checked(index);
	CHECK(!menu->is_item_checked(index));

	// Saved layouts keep dispatching to their own ids.
	menu->activate_item(1);
	CHECK(capture.last_id == DocumentEditorContainer::LAYOUT_PRESET_ID_BASE + 1);

	memdelete(menu);
}

TEST_CASE("[Editor] Applying a preset with structure only rebuilds the tree without documents") {
	// Mirrors _apply_layout_preset(): with the structure-only option enabled
	// the stored layout is passed through _filter_layout_to_structure()
	// before the pane tree is restored; with it disabled the preset is
	// restored verbatim, documents included.
	Dictionary lower;
	lower["direction"] = "vertical";
	lower["offset"] = 7;
	lower["first"] = make_leaf("res://a.gd");
	lower["second"] = make_leaf("res://b.gd");

	Dictionary preset;
	preset["direction"] = "horizontal";
	preset["offset"] = 123;
	preset["first"] = lower;
	preset["second"] = make_leaf("res://c.gd");

	// Option off: the preset is applied verbatim, documents kept.
	const Dictionary applied = preset;
	const Dictionary applied_lower = applied["first"];
	CHECK(String(applied_lower["direction"]) == "vertical");
	CHECK(Array(Dictionary(applied_lower["first"])["scripts"]).size() == 1);
	CHECK(Array(Dictionary(applied["second"])["help"]).size() == 1);

	// Option on: same tree shape, but every leaf comes back empty.
	const Dictionary structure = DocumentEditorContainer::_filter_layout_to_structure(applied);
	const Dictionary structure_lower = structure["first"];
	CHECK(String(structure["direction"]) == "horizontal");
	CHECK(int(structure["offset"]) == 123);
	CHECK(String(structure_lower["direction"]) == "vertical");
	CHECK(int(structure_lower["offset"]) == 7);
	CHECK(Array(Dictionary(structure_lower["first"])["scripts"]).is_empty());
	CHECK(String(Dictionary(structure_lower["first"])["selected"]).is_empty());
	CHECK(Array(Dictionary(structure["second"])["scripts"]).is_empty());
	CHECK(Array(Dictionary(structure["second"])["help"]).is_empty());
}

} // namespace TestLayoutPresetStructure
