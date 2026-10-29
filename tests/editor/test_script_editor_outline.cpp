/**************************************************************************/
/*  test_script_editor_outline.cpp                                        */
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

#include "core/object/editor_language.h"
#include "tests/test_macros.h"

#include "modules/gdscript/editor/gdscript_editor_language.h"

TEST_FORCE_LINK(test_script_editor_outline)

namespace TestScriptEditorOutline {

static List<String> get_outline_entries(const String &p_code, const String &p_path) {
	List<EditorLanguage::ScriptError> errors;
	List<EditorLanguage::Warning> warnings;
	List<String> entries;
	const bool valid = GDScriptEditorLanguage::get_singleton()->validate(p_code, p_path, &errors, &warnings, &entries, nullptr);
	String error_text;
	for (const EditorLanguage::ScriptError &error : errors) {
		error_text += vformat("%s:%d: %s\n", error.path, error.start_line, error.message);
	}
	INFO(error_text);
	CHECK_MESSAGE(valid, "The outline test script should analyze without errors.");
	return entries;
}

TEST_CASE("[Editor] Outline entries keep the name:line:kind prefix and carry docs") {
	const String path = "res://test_outline_entries.gd";
	const String code =
			"## Documents the method.\n"
			"func documented() -> void:\n"
			"\tpass\n";

	const List<String> entries = get_outline_entries(code, path);
	REQUIRE(!entries.is_empty());

	bool found = false;
	for (const String &entry : entries) {
		const String base = entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 0);
		// Quick open and older consumers read "name:line:kind" from the base.
		CHECK(base.contains(":"));
		const String name = base.get_slicec(':', 0);
		if (!name.ends_with("documented")) {
			continue;
		}
		found = true;
		CHECK(base.get_slicec(':', 1).to_int() == 2); // One-based declaration line.
		CHECK(base.get_slicec(':', 2) == "method");
		CHECK(entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 1).contains("Documents the method."));
		CHECK(entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 2).is_empty());
		CHECK(entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 3).to_int() == 2);
	}
	CHECK(found);
}

TEST_CASE("[Editor] Outline entries of trait members name the declaring line") {
	const String path = "res://test_outline_trait.gd";
	const String code =
			"class Outer:\n"
			"\ttrait Inner:\n"
			"\t\t## Documents the trait method.\n"
			"\t\tfunc from_trait() -> void:\n"
			"\t\t\tpass\n"
			"\n"
			"class User:\n"
			"\tuses Outer.Inner\n";

	const List<String> entries = get_outline_entries(code, path);
	REQUIRE(!entries.is_empty());

	bool found = false;
	for (const String &entry : entries) {
		const String base = entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 0);
		if (!base.get_slicec(':', 0).contains("from_trait")) {
			continue;
		}
		const String declaration_path = entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 2);
		if (declaration_path.is_empty()) {
			// The trait's own member listing: declared right here.
			continue;
		}
		found = true;
		CHECK(declaration_path == path);
		CHECK(base.get_slicec(':', 2) == "method");
		CHECK(entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 1).contains("Documents the trait method."));
		CHECK(entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 3).to_int() == 4); // Declaration line.
		CHECK(base.get_slicec(':', 1).to_int() == 8); // The `uses` statement.
	}
	CHECK(found);
}

TEST_CASE("[Editor] Outline entries carry docs for every member kind") {
	const String path = "res://test_outline_docs.gd";
	const String code =
			"## Documents the variable.\n"
			"var documented_var := 1\n"
			"\n"
			"## Documents the signal.\n"
			"signal documented_signal\n"
			"\n"
			"## Documents the constant.\n"
			"const DOCUMENTED_CONSTANT := 2\n"
			"\n"
			"## Documents the enum.\n"
			"enum DocumentedEnum { FIRST }\n"
			"\n"
			"## Documents the method.\n"
			"func documented_method() -> void:\n"
			"\tpass\n";

	const List<String> entries = get_outline_entries(code, path);
	const Vector<String> names = { "documented_var", "documented_signal", "DOCUMENTED_CONSTANT", "DocumentedEnum", "documented_method" };
	const Vector<String> docs = {
		"Documents the variable.",
		"Documents the signal.",
		"Documents the constant.",
		"Documents the enum.",
		"Documents the method.",
	};
	for (int i = 0; i < names.size(); i++) {
		bool found = false;
		for (const String &entry : entries) {
			const String name = entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 0).get_slicec(':', 0);
			if (name != names[i]) {
				continue;
			}
			if (!entry.get_slicec(EditorLanguage::MEMBER_ENTRY_SEPARATOR, 1).contains(docs[i])) {
				continue;
			}
			found = true;
			break;
		}
		CHECK(found);
	}
}

} // namespace TestScriptEditorOutline
