/**************************************************************************/
/*  test_snippet_session.cpp                                              */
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

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "editor/gui/snippet_parser.h"
#include "editor/gui/snippet_session.h"
#include "scene/gui/code_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

#include "modules/gdscript/editor/gdscript_snippet_editor.h"

TEST_FORCE_LINK(test_snippet_session)

namespace TestSnippetSession {

static Vector<SnippetTabStop> zero_width_stop() {
	SnippetTabStop stop;
	stop.number = 1;
	stop.start_line = 0;
	stop.start_col = 0;
	stop.end_line = 0;
	stop.end_col = 0;
	Vector<SnippetTabStop> stops;
	stops.push_back(stop);
	return stops;
}

static SnippetTabStop make_stop(int p_number, int p_start_line, int p_start_col, int p_end_line, int p_end_col) {
	SnippetTabStop stop;
	stop.number = p_number;
	stop.start_line = p_start_line;
	stop.start_col = p_start_col;
	stop.end_line = p_end_line;
	stop.end_col = p_end_col;
	return stop;
}

static CodeEdit *make_editor(Window *p_root, const String &p_text) {
	CodeEdit *code_edit = memnew(CodeEdit);
	code_edit->set_editable(true);
	p_root->add_child(code_edit);
	code_edit->set_text(p_text);
	MessageQueue::get_singleton()->flush();
	return code_edit;
}

// The session handles Tab from its gui_input connection, before the editor's
// own handling. Emitting the signal exercises that handler directly instead of
// depending on focus and viewport event routing.
static void press_tab(CodeEdit *p_code_edit, bool p_shift) {
	Ref<InputEventKey> event;
	event.instantiate();
	event->set_keycode(Key::TAB);
	event->set_pressed(true);
	event->set_shift_pressed(p_shift);
	p_code_edit->emit_signal(SNAME("gui_input"), event);
	MessageQueue::get_singleton()->flush();
}

TEST_CASE("[Editor][SnippetSession] Arming a snippet that expands to empty text is rejected") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = memnew(CodeEdit);
	code_edit->set_editable(true);
	root->add_child(code_edit);

	// Bodies made only of tab stops expand to empty text. The loader drops such
	// snippets and the completion assembly filters what is left, but arm() stays
	// the last guard for any other caller (audit B6/S-F2).
	List<SnippetTabStop> parsed;
	CHECK(SnippetParser::parse("$0", HashMap<String, String>(), parsed).is_empty());
	CHECK(SnippetParser::parse("${1:}", HashMap<String, String>(), parsed).is_empty());

	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);
	session->arm(String(), zero_width_stop());

	// The next unrelated text change must not start a session: without the
	// rejection, the zero-length candidate matches the empty prefix in front
	// of the caret unconditionally and swallows the next Tab.
	code_edit->insert_text_at_caret("x");
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(session->is_active());

	// Control: a non-empty candidate still arms and starts the session.
	code_edit->set_text(String());
	MessageQueue::get_singleton()->flush();
	session->arm("hello", zero_width_stop());
	code_edit->insert_text_at_caret("hello");
	MessageQueue::get_singleton()->flush();
	CHECK(session->is_active());

	memdelete(code_edit);
}

TEST_CASE("[Editor][CodeEdit] Confirming a completion option with empty insert text is a safe no-op") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = memnew(CodeEdit);
	code_edit->set_editable(true);
	code_edit->set_code_completion_enabled(true);
	root->add_child(code_edit);

	code_edit->insert_text_at_caret("(te)");
	code_edit->set_caret_column(3);

	code_edit->add_code_completion_option(CodeEdit::CodeCompletionKind::KIND_VARIABLE, "test", String());
	code_edit->update_code_completion_options();

	// Without the guard, confirm_code_completion() reads
	// insert_text[insert_text.length() - 1] on the empty string, which is an
	// unconditional CowData::get(-1) trap (audit B6/S-F2).
	code_edit->confirm_code_completion();
	MessageQueue::get_singleton()->flush();

	CHECK(code_edit->get_line(0) == "(te)");
	CHECK(code_edit->get_caret_column() == 3);

	memdelete(code_edit);
}

namespace {

// Replays the reparent sequence of audit B5/S-F1 with a plain Window: it is
// wired to clear its static singleton on tree_exiting, so reparent() emits
// tree_exiting synchronously and clears the pointer while the window is still
// alive. open_snippets_editor() installs the same wiring on the snippet window
// after construction (the constructor cannot, see the end of the test) and must
// reparent through a local pointer to stay safe.
class SingletonWindowProbe : public Window {
public:
	static SingletonWindowProbe *singleton;
	int resets = 0;
	int deferred_opens = 0;

	void _reset_singleton() {
		if (singleton == this) {
			singleton = nullptr;
			resets++;
		}
	}

	void _open_deferred() {
		deferred_opens++;
	}
};

SingletonWindowProbe *SingletonWindowProbe::singleton = nullptr;

} // namespace

TEST_CASE("[Editor][SnippetEditor] Window singleton survives a reparent between hosts (B5/S-F1)") {
	Window *host_docked = SceneTree::get_singleton()->get_root();
	Window *host_floating = memnew(Window);
	host_docked->add_child(host_floating);

	// A window that clears its static singleton on tree_exiting: create it and
	// make it the singleton.
	SingletonWindowProbe *window = memnew(SingletonWindowProbe);
	SingletonWindowProbe::singleton = window;
	window->connect(SNAME("tree_exiting"), callable_mp(window, &SingletonWindowProbe::_reset_singleton));
	host_docked->add_child(window);
	CHECK(window->is_inside_tree());
	CHECK(SingletonWindowProbe::singleton == window);

	// Float/dock switch: open() reparents the existing window to the new host.
	window->reparent(host_floating);

	// tree_exiting fired synchronously during the reparent and reset the
	// static singleton although the window is only moving between hosts: this
	// is the state that crashed open_snippets_editor() when it read the static
	// again after the reparent (callable_mp dereferenced nullptr).
	CHECK(window->resets == 1);
	CHECK(SingletonWindowProbe::singleton == nullptr);
	CHECK(window->is_inside_tree());
	CHECK(window->get_parent() == host_floating);

	// The fixed open_snippets_editor() reads the window into a local pointer
	// before reparenting, so the deferred open can still be scheduled on the
	// live window: building and delivering the callable from the local must
	// be safe (this is the push_callable call that used to crash).
	MessageQueue::get_singleton()->push_callable(callable_mp(window, &SingletonWindowProbe::_open_deferred));
	MessageQueue::get_singleton()->flush();
	CHECK(window->deferred_opens == 1);

	// The real window class keeps the singleton anchored to the live window. A
	// window created directly (as here) has no tree_exiting reset yet:
	// open_snippets_editor() installs that subscription after construction,
	// because the class is not registered in ClassDB and its GDType is only
	// initialized by the memnew() post-initialization step (connecting from the
	// constructor logs "nonexistent signal 'tree_exiting'"). open_snippets_editor()
	// also re-anchors the singleton after a reparent, so an open window always
	// keeps the pointer and reopening reuses it instead of leaking a second one.
	CHECK(GDScriptSnippetEditor::get_singleton() == nullptr);
	GDScriptSnippetEditor *editor = memnew(GDScriptSnippetEditor);
	CHECK(GDScriptSnippetEditor::get_singleton() == editor);
	host_docked->add_child(editor);
	CHECK(editor->is_inside_tree());
	editor->reparent(host_floating);
	// The window survived the reparent, so the singleton still refers to it.
	CHECK(GDScriptSnippetEditor::get_singleton() == editor);
	CHECK(editor->is_inside_tree());
	CHECK(editor->get_parent() == host_floating);

	memdelete(editor);
	// Destroying the window clears the singleton, so a later open() creates a
	// fresh window instead of reusing a dangling pointer (audit B5/S-F1).
	CHECK(GDScriptSnippetEditor::get_singleton() == nullptr);

	memdelete(window);
	memdelete(host_floating);
}

TEST_CASE("[Editor][SnippetSession] Editing a placeholder keeps the later same-line stops in sync (H7/S-F3)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, "foo(a, b)");

	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);
	Vector<SnippetTabStop> stops;
	stops.push_back(make_stop(1, 0, 4, 0, 5)); // "a"
	stops.push_back(make_stop(2, 0, 7, 0, 8)); // "b"
	session->begin(stops);
	CHECK(session->is_active());
	CHECK(code_edit->get_selected_text() == "a");

	// Replace the first placeholder by a longer text: the edited stop keeps its
	// start, the later stop on the same line moves by the length delta.
	code_edit->insert_text_at_caret("XY");
	MessageQueue::get_singleton()->flush();
	CHECK(code_edit->get_text() == "foo(XY, b)");

	press_tab(code_edit, false);
	CHECK(code_edit->get_selected_text() == "b");
	CHECK(code_edit->get_selection_from_column() == 8);
	CHECK(code_edit->get_selection_to_column() == 9);

	// Back to the edited stop: it must still cover exactly the typed text. The
	// old tracking shifted its start by the whole line's length delta and only
	// selected "Y".
	press_tab(code_edit, true);
	CHECK(code_edit->get_selected_text() == "XY");
	CHECK(code_edit->get_selection_from_line() == 0);
	CHECK(code_edit->get_selection_from_column() == 4);
	CHECK(code_edit->get_selection_to_column() == 6);

	memdelete(code_edit);
}

TEST_CASE("[Editor][SnippetSession] Splitting the placeholder line moves later stops to the new line (H7/S-F3)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, "aaaa x y");

	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);
	Vector<SnippetTabStop> stops;
	stops.push_back(make_stop(1, 0, 5, 0, 6)); // "x"
	stops.push_back(make_stop(2, 0, 7, 0, 8)); // "y"
	session->begin(stops);
	CHECK(code_edit->get_selected_text() == "x");

	// Replace the first placeholder by a line break: the following stop ends up
	// on the second line. With line-based tracking this left the stop on line 0
	// and the session ended on the out-of-range validation.
	code_edit->insert_text_at_caret("\n");
	MessageQueue::get_singleton()->flush();
	CHECK(code_edit->get_text() == "aaaa \n y");
	CHECK(session->is_active());

	press_tab(code_edit, false);
	CHECK(code_edit->get_selected_text() == "y");
	CHECK(code_edit->get_selection_from_line() == 1);
	CHECK(code_edit->get_selection_from_column() == 1);
	CHECK(code_edit->get_selection_to_column() == 2);

	// The edited stop now spans the inserted line break, so back-navigation
	// still starts on the line the placeholder began on.
	press_tab(code_edit, true);
	CHECK(code_edit->get_selection_from_line() == 0);
	CHECK(code_edit->get_selection_from_column() == 5);

	memdelete(code_edit);
}

TEST_CASE("[Editor][SnippetSession] Editing a later placeholder leaves earlier stops untouched (H7/S-F3)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, "foo(a, b)");

	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);
	Vector<SnippetTabStop> stops;
	stops.push_back(make_stop(1, 0, 4, 0, 5)); // "a"
	stops.push_back(make_stop(2, 0, 7, 0, 8)); // "b"
	session->begin(stops);
	press_tab(code_edit, false);
	CHECK(code_edit->get_selected_text() == "b");

	// Replacing the second placeholder grows the line; the stop before the edit
	// must not move. The old tracking shifted it and Shift+Tab selected the
	// wrong text.
	code_edit->insert_text_at_caret("LONGER");
	MessageQueue::get_singleton()->flush();
	CHECK(code_edit->get_text() == "foo(a, LONGER)");

	press_tab(code_edit, true);
	CHECK(code_edit->get_selected_text() == "a");
	CHECK(code_edit->get_selection_from_column() == 4);
	CHECK(code_edit->get_selection_to_column() == 5);

	memdelete(code_edit);
}

TEST_CASE("[Editor][SnippetSession] Editing a multi-line placeholder keeps the following stop (H7/S-F3)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, "x\nAA\nBB\ny");

	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);
	Vector<SnippetTabStop> stops;
	stops.push_back(make_stop(1, 1, 0, 2, 2)); // "AA\nBB"
	stops.push_back(make_stop(2, 3, 0, 3, 1)); // "y"
	session->begin(stops);
	CHECK(session->is_active());
	CHECK(code_edit->get_selected_text() == "AA\nBB");

	// Replacing the multi-line placeholder by a single-line text removes a line;
	// the following stop must move up with its text.
	code_edit->insert_text_at_caret("CC");
	MessageQueue::get_singleton()->flush();
	CHECK(code_edit->get_text() == "x\nCC\ny");

	press_tab(code_edit, false);
	CHECK(code_edit->get_selected_text() == "y");
	CHECK(code_edit->get_selection_from_line() == 2);
	CHECK(code_edit->get_selection_from_column() == 0);

	press_tab(code_edit, true);
	CHECK(code_edit->get_selected_text() == "CC");
	CHECK(code_edit->get_selection_from_line() == 1);
	CHECK(code_edit->get_selection_from_column() == 0);
	CHECK(code_edit->get_selection_to_column() == 2);

	memdelete(code_edit);
}

TEST_CASE("[Editor][SnippetSession] More than eight armed candidates can start their session (H8/S-F4)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, String());
	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);

	Vector<SnippetTabStop> stops = zero_width_stop();

	// clear_pending() forgets armed candidates without starting anything.
	session->arm("hello", stops);
	session->clear_pending();
	code_edit->insert_text_at_caret("hello");
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(session->is_active());

	// A completion request can carry more candidates than the old fixed limit of
	// eight. Every candidate of the table must be able to start its session,
	// including the first and ones the old cap used to drop.
	const int candidates[] = { 0, 3, 11 };
	for (const int candidate : candidates) {
		code_edit->set_text(String());
		MessageQueue::get_singleton()->flush();
		session->clear_pending();
		for (int i = 0; i < 12; i++) {
			session->arm(vformat("snip%02d", i), stops);
		}
		code_edit->insert_text_at_caret(vformat("snip%02d", candidate));
		MessageQueue::get_singleton()->flush();
		CHECK_MESSAGE(session->is_active(), "candidate ", candidate, " must start the snippet session");
		session->end();
	}

	memdelete(code_edit);
}

TEST_CASE("[Editor][SnippetSession] A snippet with more than eight tab stops navigates through all (H8/S-F4)") {
	Window *root = SceneTree::get_singleton()->get_root();
	CodeEdit *code_edit = make_editor(root, String());
	Ref<SnippetSession> session = SnippetSession::get_for(code_edit);

	// Twelve single-character placeholders separated by spaces.
	const String body = "a b c d e f g h i j k l";
	Vector<SnippetTabStop> stops;
	for (int i = 0; i < 12; i++) {
		stops.push_back(make_stop(i + 1, 0, i * 2, 0, i * 2 + 1));
	}

	session->arm(body, stops);
	code_edit->insert_text_at_caret(body);
	MessageQueue::get_singleton()->flush();
	CHECK(session->is_active());
	CHECK(code_edit->get_selected_text() == "a");

	for (int i = 1; i < 12; i++) {
		press_tab(code_edit, false);
		CHECK_MESSAGE(code_edit->get_selected_text() == String::chr('a' + i), "stop ", i + 1, " must be selected");
	}

	// Past the last stop the session finishes where the caret is.
	press_tab(code_edit, false);
	CHECK_FALSE(session->is_active());

	memdelete(code_edit);
}

} // namespace TestSnippetSession
