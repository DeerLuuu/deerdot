/**************************************************************************/
/*  test_script_editor_documents.cpp                                      */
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

#include "core/io/resource.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/gui/tab_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_editor_documents)

namespace TestScriptEditorDocuments {

// A minimal document control that can be marked unsaved and given a resource
// with a path, like the script editors a DocumentEditorContainer tracks. It is
// not registered in ClassDB; GDSOFTCLASS still makes Object::cast_to() find the
// base class.
class TestDocumentControl : public ScriptEditorBase {
	GDSOFTCLASS(TestDocumentControl, ScriptEditorBase)

	bool unsaved = false;

public:
	void set_document_path(const String &p_path) {
		Ref<Resource> res = memnew(Resource);
		res->set_path(p_path);
		edited_res = res;
	}
	void set_unsaved(bool p_unsaved) { unsaved = p_unsaved; }

	virtual void ensure_focus() override {}
	virtual void set_edited_resource(const Ref<Resource> &p_res) override { edited_res = p_res; }
	virtual void apply_code() override {}
	virtual void validate_script() override {}
	virtual bool is_unsaved() override { return unsaved; }
};

static TestDocumentControl *make_document(const String &p_path, bool p_unsaved) {
	TestDocumentControl *document = memnew(TestDocumentControl);
	document->set_document_path(p_path);
	document->set_unsaved(p_unsaved);
	return document;
}

// A cleared ObjectID: the object existed when the id was taken, and is gone now,
// like a popout window that was destroyed while the layout or the save pass ran.
static ObjectID make_dead_id() {
	Control *temporary = memnew(Control);
	const ObjectID id = temporary->get_instance_id();
	memdelete(temporary);
	return id;
}

TEST_CASE("[Editor] Popped-out unsaved document is reported by get_unsaved_scripts") {
	// The quit prompt and Save All consume get_unsaved_scripts()/
	// get_unsaved_files(); a document that lives in a popout window is not in any
	// TabContainer, so it must come from the popout list (held by id) instead.
	TabContainer *pane = memnew(TabContainer);
	SceneTree::get_singleton()->get_root()->add_child(pane);
	MessageQueue::get_singleton()->flush();

	TestDocumentControl *pane_document = make_document("res://test_documents_pane.gd", true);
	pane->add_child(pane_document);

	// Only hosted by a popout window: not part of any pane.
	TestDocumentControl *popout_document = make_document("res://test_documents_popout.gd", true);

	LocalVector<TabContainer *> panes;
	panes.push_back(pane);
	LocalVector<ObjectID> popout_editors;
	popout_editors.push_back(popout_document->get_instance_id());

	LocalVector<Control *> editors;
	DocumentEditorContainer::_collect_document_editors(panes, popout_editors, editors);
	CHECK(editors.size() == 2u);
	bool has_pane_document = false;
	bool has_popout_document = false;
	for (Control *editor : editors) {
		has_pane_document = has_pane_document || editor == pane_document;
		has_popout_document = has_popout_document || editor == popout_document;
	}
	CHECK(has_pane_document);
	CHECK(has_popout_document);

	// The unsaved document of the popout window is reported, next to the pane one.
	const PackedStringArray unsaved_scripts = DocumentEditorContainer::_collect_unsaved_scripts(panes, popout_editors);
	CHECK(unsaved_scripts.size() == 2);
	CHECK(unsaved_scripts.has("test_documents_pane.gd"));
	CHECK(unsaved_scripts.has("test_documents_popout.gd"));

	const PackedStringArray unsaved_files = DocumentEditorContainer::_collect_unsaved_files(panes, popout_editors);
	CHECK(unsaved_files.size() == 2);
	CHECK(unsaved_files.has("res://test_documents_pane.gd"));
	CHECK(unsaved_files.has("res://test_documents_popout.gd"));

	// A saved popout document leaves the unsaved set again.
	popout_document->set_unsaved(false);
	const PackedStringArray saved_scripts = DocumentEditorContainer::_collect_unsaved_scripts(panes, popout_editors);
	CHECK(saved_scripts.size() == 1);
	CHECK(!saved_scripts.has("test_documents_popout.gd"));

	memdelete(pane);
	memdelete(popout_document);
}

TEST_CASE("[Editor] Destroyed or borrowed popout entries are skipped safely") {
	// The popout list is held by id, so a window or document that went away must
	// be skipped instead of dereferenced, and a control that is not a document
	// (a borrowed dock tab) is not an open document either.
	LocalVector<TabContainer *> panes;

	Control *borrowed = memnew(Control);
	LocalVector<ObjectID> popout_editors;
	popout_editors.push_back(make_dead_id());
	popout_editors.push_back(borrowed->get_instance_id());

	LocalVector<Control *> editors;
	DocumentEditorContainer::_collect_document_editors(panes, popout_editors, editors);
	CHECK(editors.is_empty());
	CHECK(DocumentEditorContainer::_collect_unsaved_scripts(panes, popout_editors).is_empty());
	CHECK(DocumentEditorContainer::_collect_unsaved_files(panes, popout_editors).is_empty());

	memdelete(borrowed);
}

TEST_CASE("[Editor] Window layout keeps popped-out documents") {
	// Saving the layout has to record the popped-out documents, or they vanish on
	// the next start even when their files were saved.
	LocalVector<ObjectID> popout_editors;

	TestDocumentControl *document = make_document("res://test_documents_layout.gd", false);
	popout_editors.push_back(document->get_instance_id());

	// A document with no path cannot be reopened by the layout, and is skipped.
	TestDocumentControl *unsaved_new = memnew(TestDocumentControl);
	popout_editors.push_back(unsaved_new->get_instance_id());

	// So is an entry whose window is already gone.
	popout_editors.push_back(make_dead_id());

	const Array serialized = DocumentEditorContainer::_serialize_popout_documents(popout_editors);
	CHECK(serialized.size() == 1);
	if (serialized.size() == 1) {
		const Dictionary info = serialized[0];
		CHECK(String(info.get("path", String())) == "res://test_documents_layout.gd");
		CHECK(!info.has("help"));
	}

	memdelete(document);
	memdelete(unsaved_new);
}

} // namespace TestScriptEditorDocuments
