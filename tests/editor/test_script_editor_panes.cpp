/**************************************************************************/
/*  test_script_editor_panes.cpp                                          */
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

#include "editor/script/script_editor_plugin.h"
#include "scene/gui/tab_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_editor_panes)

namespace TestScriptEditorPanes {

// A minimal document control: a pane tab is a document when it is a
// ScriptEditorBase (TextEditorBase subclasses cover the script, text and
// Shader editors) or an EditorHelp page. The test subclass is not registered
// in ClassDB; GDSOFTCLASS still makes Object::cast_to() find the base class.
class TestDocumentControl : public ScriptEditorBase {
	GDSOFTCLASS(TestDocumentControl, ScriptEditorBase)

public:
	virtual void ensure_focus() override {}
	virtual void set_edited_resource(const Ref<Resource> &p_res) override { edited_res = p_res; }
	virtual void apply_code() override {}
	virtual void validate_script() override {}
	virtual bool is_unsaved() override { return false; }
};

// Builds the tab drag payload TabBar produces (type, tab_type, tab_index and
// the source TabBar's path), with the path relative to the root the drag is
// resolved from.
static Dictionary make_tab_drag(Node *p_root, TabBar *p_from_bar, int p_tab_index) {
	Dictionary data;
	data["type"] = "tab";
	data["tab_type"] = "tab_container_tab";
	data["tab_index"] = p_tab_index;
	data["from_path"] = String(p_root->get_path_to(p_from_bar));
	return data;
}

TEST_CASE("[Editor] Split drop only accepts tabs from the container's own panes") {
	Node *root = memnew(Node);

	// The receiving container's pane. No tab children are added here: the
	// payload only needs the pane's TabBar and the container itself, and a
	// TabContainer outside the scene tree has no theme to lay children out.
	TabContainer *pane = memnew(TabContainer);
	root->add_child(pane);

	// A stand-in for a dock or the FindInFiles panel: a different tab
	// container producing the same tab_container_tab payload.
	TabContainer *foreign = memnew(TabContainer);
	root->add_child(foreign);

	LocalVector<TabContainer *> panes;
	panes.push_back(pane);

	// A tab of this container's own pane: resolved and accepted.
	const Dictionary own_drag = make_tab_drag(root, pane->get_tab_bar(), 0);
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, own_drag) == pane);
	CHECK(DocumentEditorContainer::_is_tab_drag_from_panes(panes, root, own_drag));

	// A dock/FindInFiles tab: it resolves, but it is not one of the receiving
	// panes, so the split drop must refuse it (and never move the control into a
	// script pane, where closing the tab would delete a control owned elsewhere).
	const Dictionary foreign_drag = make_tab_drag(root, foreign->get_tab_bar(), 0);
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, foreign_drag) == foreign);
	CHECK(!DocumentEditorContainer::_is_tab_drag_from_panes(panes, root, foreign_drag));

	// The other DocumentEditorContainer (the Shader editor) has its own panes:
	// a script tab never validates against them, so a hidden container cannot
	// claim the drag for a popout either.
	LocalVector<TabContainer *> other_panes;
	other_panes.push_back(foreign);
	CHECK(DocumentEditorContainer::_is_tab_drag_from_panes(other_panes, root, foreign_drag));
	CHECK(!DocumentEditorContainer::_is_tab_drag_from_panes(other_panes, root, own_drag));

	// The source is resolved from the receiving node, so a payload from another
	// subtree simply does not resolve.
	CHECK(DocumentEditorContainer::_get_tab_drag_source(foreign, own_drag) == nullptr);

	// Payloads that are not tab-container tabs are ignored outright.
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, Variant()) == nullptr);
	Dictionary wrong_type = own_drag;
	wrong_type["type"] = "files";
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, wrong_type) == nullptr);
	Dictionary wrong_tab_type = own_drag;
	wrong_tab_type["tab_type"] = "dock_tab";
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, wrong_tab_type) == nullptr);

	// Gone or malformed sources never validate.
	Dictionary missing_source = own_drag;
	missing_source.erase("from_path");
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, missing_source) == nullptr);
	Dictionary unknown_source = own_drag;
	unknown_source["from_path"] = "Does/Not/Exist";
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, unknown_source) == nullptr);

	// A path that resolves to something that is not a TabBar, and a bare TabBar
	// that is not inside a TabContainer, yield no source container.
	Dictionary not_a_tab_bar = own_drag;
	not_a_tab_bar["from_path"] = String(root->get_path_to(pane));
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, not_a_tab_bar) == nullptr);
	TabBar *loose_bar = memnew(TabBar);
	root->add_child(loose_bar);
	Dictionary loose_drag = own_drag;
	loose_drag["from_path"] = String(root->get_path_to(loose_bar));
	CHECK(DocumentEditorContainer::_get_tab_drag_source(root, loose_drag) == nullptr);

	memdelete(root);
}

TEST_CASE("[Editor] Only document controls are named or closed with a pane") {
	// The fallback used by _update_filenames() and _close_tab(): documents are
	// the controls this container owns, so a borrowed tab is skipped instead of
	// being renamed, and detached instead of being deleted.
	CHECK(!DocumentEditorContainer::_is_document_control(nullptr));

	Control *plain = memnew(Control);
	CHECK(!DocumentEditorContainer::_is_document_control(plain));
	memdelete(plain);

	TabBar *bar = memnew(TabBar);
	CHECK(!DocumentEditorContainer::_is_document_control(bar));
	memdelete(bar);

	TabContainer *container = memnew(TabContainer);
	CHECK(!DocumentEditorContainer::_is_document_control(container));
	memdelete(container);

	// A ScriptEditorBase (hence every script, text and Shader editor) is a
	// document of the pane it sits in.
	Control *document = memnew(TestDocumentControl);
	CHECK(DocumentEditorContainer::_is_document_control(document));
	memdelete(document);
}

TEST_CASE("[Editor] Pane title collection skips borrowed tabs and stays aligned") {
	// D1-F1: a control that reached a pane from elsewhere (dock tab,
	// FindInFiles hit) must not shift the titles of the documents after it. The
	// collected pane/index pairs are what _update_filenames() writes the names
	// with, so they have to stay in lockstep with the documents.
	// The panes must be in the scene tree (and their theme applied) before tab
	// children are added: adding a tab lays out the current one.
	TabContainer *first_pane = memnew(TabContainer);
	SceneTree::get_singleton()->get_root()->add_child(first_pane);
	TabContainer *second_pane = memnew(TabContainer);
	SceneTree::get_singleton()->get_root()->add_child(second_pane);
	MessageQueue::get_singleton()->flush();

	Control *borrowed = memnew(Control);
	borrowed->set_name("BorrowedDockTab");
	first_pane->add_child(borrowed); // Tab 0: not a document.
	Control *first_document = memnew(TestDocumentControl);
	first_document->set_name("ScriptDocument");
	first_pane->add_child(first_document); // Tab 1: a document.

	Control *second_document = memnew(TestDocumentControl);
	second_document->set_name("OtherDocument");
	second_pane->add_child(second_document);

	LocalVector<TabContainer *> panes;
	panes.push_back(first_pane);
	panes.push_back(second_pane);

	LocalVector<Control *> editors;
	LocalVector<TabContainer *> owners;
	LocalVector<int> owner_indices;
	DocumentEditorContainer::_collect_document_controls(panes, editors, owners, owner_indices);

	CHECK(editors.size() == 2u);
	CHECK(owners.size() == editors.size());
	CHECK(owner_indices.size() == editors.size());
	if (editors.size() == 2u) {
		// The borrowed control is skipped entirely...
		CHECK(editors[0] == first_document);
		CHECK(editors[1] == second_document);
		// ...and the first document keeps its real tab index (1), so its name is
		// not written to the borrowed control sitting at index 0.
		CHECK(owners[0] == first_pane);
		CHECK(owner_indices[0] == 1);
		CHECK(owners[1] == second_pane);
		CHECK(owner_indices[1] == 0);
	}

	memdelete(first_pane);
	memdelete(second_pane);
}

TEST_CASE("[Editor] Each document editor container gets its own rearrange group") {
	// D1-F8: panes of different DocumentEditorContainers (script editor and
	// Shader editor) share a rearrange group when it is a single constant, which
	// lets documents be dragged between two editors. Every container must take a
	// group of its own.
	const int first = DocumentEditorContainer::_allocate_panes_rearrange_group();
	const int second = DocumentEditorContainer::_allocate_panes_rearrange_group();
	CHECK(first >= DocumentEditorContainer::PANES_REARRANGE_GROUP_BASE);
	CHECK(second > first);
	CHECK(first != second);
}

} // namespace TestScriptEditorPanes
