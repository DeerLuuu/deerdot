/**************************************************************************/
/*  test_completion.h                                                     */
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

#pragma once

#ifdef TOOLS_ENABLED

#include "../editor/gdscript_editor_language.h"
#include "../gdscript.h"
#include "../gdscript_parser.h"
#include "gdscript_test_runner.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/script_language.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/packed_scene.h"
#include "scene/theme/theme_db.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For mono.

namespace GDScriptTests {

static bool match_option(const Dictionary p_expected, const EditorLanguage::CompletionOption p_got) {
	if (p_expected.get("display", p_got.display) != p_got.display) {
		return false;
	}
	if (p_expected.get("insert_text", p_got.insert_text) != p_got.insert_text) {
		return false;
	}
	if (p_expected.get("kind", p_got.kind) != Variant(p_got.kind)) {
		return false;
	}
	if (p_expected.get("location", p_got.location) != Variant(p_got.location)) {
		return false;
	}
	return true;
}

static void to_dict_list(Variant p_variant, List<Dictionary> &p_list) {
	ERR_FAIL_COND(!p_variant.is_array());

	Array arr = p_variant;
	for (int i = 0; i < arr.size(); i++) {
		if (arr[i].get_type() == Variant::DICTIONARY) {
			p_list.push_back(arr[i]);
		}
	}
}

static void test_directory(const String &p_dir) {
	Error err = OK;
	Ref<DirAccess> dir = DirAccess::open(p_dir, &err);

	if (err != OK) {
		FAIL("Invalid test directory.");
		return;
	}

	String path = dir->get_current_dir();

	dir->list_dir_begin();
	String next = dir->get_next();

	while (!next.is_empty()) {
		if (dir->current_is_dir()) {
			if (next == "." || next == "..") {
				next = dir->get_next();
				continue;
			}
			test_directory(path.path_join(next));
		} else if (next.ends_with(".gd") && !next.ends_with(".notest.gd")) {
			Ref<FileAccess> acc = FileAccess::open(path.path_join(next), FileAccess::READ, &err);

			if (err != OK) {
				next = dir->get_next();
				continue;
			}

			String code = acc->get_as_utf8_string();
			// For ease of reading ➡ (0x27A1) acts as sentinel char instead of 0xFFFF in the files.
			code = code.replace_first(String::chr(0x27A1), String::chr(0xFFFF));
			// Require pointer sentinel char in scripts.
			int location = code.find_char(0xFFFF);
			CHECK(location != -1);

			String res_path = ProjectSettings::get_singleton()->localize_path(path.path_join(next));

			ConfigFile conf;
			if (conf.load(path.path_join(next.get_basename() + ".cfg")) != OK) {
				FAIL("No config file found.");
			}

#ifndef MODULE_MONO_ENABLED
			if (conf.get_value("input", "cs", false)) {
				next = dir->get_next();
				continue;
			}
#endif

			EditorSettings::get_singleton()->set_setting("text_editor/completion/use_single_quotes", conf.get_value("input", "use_single_quotes", false));
			EditorSettings::get_singleton()->set_setting("text_editor/completion/add_node_path_literals", conf.get_value("input", "add_node_path_literals", false));
			EditorSettings::get_singleton()->set_setting("text_editor/completion/add_string_name_literals", conf.get_value("input", "add_string_name_literals", false));
			EditorSettings::get_singleton()->set_setting("text_editor/completion/add_type_hints", conf.get_value("input", "add_type_hints", true));
			EditorSettings::get_singleton()->set_setting("text_editor/behavior/indent/size", conf.get_value("input", "indent_size", 4));

			List<Dictionary> include;
			to_dict_list(conf.get_value("output", "include", Array()), include);

			List<Dictionary> exclude;
			to_dict_list(conf.get_value("output", "exclude", Array()), exclude);

			List<EditorLanguage::CompletionOption> options;
			String call_hint;
			bool forced;

			Node *scene = nullptr;
			if (conf.has_section_key("input", "scene")) {
				Ref<PackedScene> packed_scene = ResourceLoader::load(conf.get_value("input", "scene"), "PackedScene", ResourceFormatLoader::CACHE_MODE_IGNORE_DEEP);
				if (packed_scene.is_valid()) {
					scene = packed_scene->instantiate();
				}
			} else if (dir->file_exists(next.get_basename() + ".tscn")) {
				Ref<PackedScene> packed_scene = ResourceLoader::load(path.path_join(next.get_basename() + ".tscn"), "PackedScene");
				if (packed_scene.is_valid()) {
					scene = packed_scene->instantiate();
				}
			}
			Node *owner = nullptr;
			if (scene != nullptr) {
				owner = scene->get_node(conf.get_value("input", "node_path", "."));
			}

			// The only requirement is for the script to be parsable, warnings and errors from the analyzer might happen and completion should still work.
			ERR_PRINT_OFF;
			if (owner != nullptr) {
				// Remove the line which contains the sentinel char, to get a valid script.
				Ref<GDScript> scr;
				scr.instantiate();
				int start = location;
				int end = location;
				for (; start >= 0; --start) {
					if (code.get(start) == '\n') {
						break;
					}
				}
				for (; end < code.size(); ++end) {
					if (code.get(end) == '\n') {
						break;
					}
				}
				scr->set_source_code(code.erase(start, end - start));
				scr->reload();
				scr->set_path(res_path);
				owner->set_script(scr);
			}

			GDScriptEditorLanguage::get_singleton()->complete_code(code, res_path, owner, &options, forced, call_hint);
			ERR_PRINT_ON;

			String contains_excluded;
			for (EditorLanguage::CompletionOption &option : options) {
				for (const Dictionary &E : exclude) {
					if (match_option(E, option)) {
						contains_excluded = option.display;
						break;
					}
				}
				if (!contains_excluded.is_empty()) {
					break;
				}

				for (const Dictionary &E : include) {
					if (match_option(E, option)) {
						include.erase(E);
						break;
					}
				}
			}
			CHECK_MESSAGE(contains_excluded.is_empty(), "Autocompletion suggests illegal option '", contains_excluded, "' for '", path.path_join(next), "'.");
			CHECK_MESSAGE(include.is_empty(), "An autocompletion option is missing for '", path.path_join(next), "'.");

			String expected_call_hint = conf.get_value("output", "call_hint", call_hint);
			bool expected_forced = conf.get_value("output", "forced", forced);

			CHECK(expected_call_hint == call_hint);
			CHECK(expected_forced == forced);

			memdelete(scene);
		}
		next = dir->get_next();
	}
}

static void setup_global_classes(const String &p_dir) {
	Error err = OK;
	Ref<DirAccess> dir = DirAccess::open(p_dir, &err);

	if (err != OK) {
		FAIL("Invalid test directory.");
		return;
	}

	String path = dir->get_current_dir();

	dir->list_dir_begin();
	String next = dir->get_next();

	while (!next.is_empty()) {
		if (dir->current_is_dir() && next != "." && next != "..") {
			setup_global_classes(path.path_join(next));
		} else if (next.ends_with(".gd")) {
			String base_type;
			bool is_abstract;
			bool is_tool;
			String source_file = path.path_join(next);
			String class_name = GDScriptLanguage::get_singleton()->get_global_class_name(source_file, &base_type, nullptr, &is_abstract, &is_tool);
			if (class_name.is_empty()) {
				next = dir->get_next();
				continue;
			}
			ERR_FAIL_COND_MSG(ScriptServer::is_global_class(class_name),
					"Class name \"" + class_name + "\" from \"" + source_file + "\" is already used in \"" + ScriptServer::get_global_class_path(class_name) + "\".");

			ScriptServer::add_global_class(class_name, base_type, GDScriptLanguage::get_singleton()->get_name(), source_file, is_abstract, is_tool);
		}
		next = dir->get_next();
	}
}

TEST_SUITE("[Modules][GDScript][Completion]") {
	TEST_CASE("[Editor] Check suggestion list") {
		init_language("modules/gdscript/tests/scripts");

		setup_global_classes("modules/gdscript/tests/scripts/completion");
		test_directory("modules/gdscript/tests/scripts/completion");

		finish_language();
	}

	TEST_CASE("[Editor] Snippets that expand to nothing are not loaded or suggested") {
		init_language("modules/gdscript/tests/scripts");

		// Self-contained fixtures: point the project snippet directory at a
		// temporary folder holding a regular snippet plus two whose bodies are
		// only tab stops, so they are not empty as written but expand to empty
		// text (audit B6/S-F2). The loader must drop such a body instead of
		// registering a snippet that inserts nothing; the completion assembly
		// keeps its own guard as well.
		String old_search_path;
		if (ProjectSettings::get_singleton()->has_setting("editor/snippets/search_path")) {
			old_search_path = ProjectSettings::get_singleton()->get_setting("editor/snippets/search_path");
		}
		const String temp_dir = TestUtils::get_temp_path("snippets_empty_expansion");
		DirAccess::make_dir_recursive_absolute(temp_dir);
		{
			Ref<FileAccess> f = FileAccess::open(temp_dir.path_join("empty_expansion.json"), FileAccess::WRITE);
			ERR_FAIL_COND(f.is_null());
			f->store_string("{\n"
							"\t\"Regular\": {\n"
							"\t\t\"prefix\": \"regsnip\",\n"
							"\t\t\"body\": [\"regular_body()\"],\n"
							"\t\t\"description\": \"control snippet\"\n"
							"\t},\n"
							"\t\"Empty Stop\": {\n"
							"\t\t\"prefix\": \"emptyexp\",\n"
							"\t\t\"body\": [\"$0\"],\n"
							"\t\t\"description\": \"expands to empty text\"\n"
							"\t},\n"
							"\t\"Empty Placeholder\": {\n"
							"\t\t\"prefix\": \"emptyph\",\n"
							"\t\t\"body\": [\"${1:}\"],\n"
							"\t\t\"description\": \"expands to empty text\"\n"
							"\t}\n"
							"}\n");
			f->flush();
		}
		ProjectSettings::get_singleton()->set_setting("editor/snippets/search_path", temp_dir);

		GDScriptLanguage::get_singleton()->load_snippets();
		const HashMap<String, GDScriptLanguage::SnippetConfig> &snippets = GDScriptLanguage::get_singleton()->_get_snippets();
		CHECK(snippets.has("regsnip")); // The temporary snippet directory was scanned.
		// A body that expands to nothing is not a snippet: the loader drops it, so
		// it never becomes a completion source (load-side half of the B6 filter).
		CHECK(!snippets.has("emptyexp"));
		CHECK(!snippets.has("emptyph"));

		List<EditorLanguage::CompletionOption> options;
		String call_hint;
		bool forced = false;
		const String code = "func test():\n\temptyexp" + String::chr(0xFFFF) + "\n";

		ERR_PRINT_OFF;
		GDScriptEditorLanguage::get_singleton()->complete_code(code, "res://completion/snippets/snippet_is_offered.gd", nullptr, &options, forced, call_hint);
		ERR_PRINT_ON;

		bool has_regular_snippet = false;
		bool has_empty_expansion = false;
		bool has_empty_insert_text = false;
		for (const EditorLanguage::CompletionOption &E : options) {
			if (E.display.begins_with("regsnip\t")) {
				has_regular_snippet = true;
			}
			if (E.display.begins_with("emptyexp\t") || E.display.begins_with("emptyph\t")) {
				has_empty_expansion = true;
			}
			if (E.insert_text.is_empty()) {
				has_empty_insert_text = true;
			}
		}
		CHECK(has_regular_snippet); // Snippets are offered in this context at all.
		CHECK(!has_empty_expansion); // Empty-expansion snippets were not loaded, and stay filtered if they were.
		CHECK(!has_empty_insert_text); // No option may carry an empty insert text.

		// Restore the default snippet directory for the remaining tests.
		ProjectSettings::get_singleton()->set_setting("editor/snippets/search_path", old_search_path);
		GDScriptLanguage::get_singleton()->load_snippets();
		DirAccess::remove_absolute(temp_dir.path_join("empty_expansion.json"));

		finish_language();
	}

	TEST_CASE("[Editor] Built-in annotations are completed with their argument hints") {
		init_language("modules/gdscript/tests/scripts");

		// @observable is registered as a built-in annotation (P1-H6), so it is part of
		// the annotation list the completion and the editor lookups are built from.
		GDScriptParser annotation_parser;
		CHECK(annotation_parser.annotation_exists("@observable"));
		CHECK(!annotation_parser.annotation_exists("@not_an_annotation"));
		// The other built-in annotations keep their meaning.
		CHECK(annotation_parser.annotation_exists("@export"));
		CHECK(annotation_parser.annotation_exists("@export_group"));
		CHECK(annotation_parser.annotation_exists("@tool"));

		List<MethodInfo> annotations;
		annotation_parser.get_annotation_list(&annotations);
		const MethodInfo *observable_info = nullptr;
		for (const MethodInfo &E : annotations) {
			if (E.name == "@observable") {
				observable_info = &E;
			}
		}
		REQUIRE(observable_info != nullptr);
		// The registered signature is the documented one: a single "signal" argument of
		// type String, which is what the argument hint shows.
		REQUIRE(observable_info->arguments.size() == 1);
		CHECK(observable_info->arguments[0].name == "signal");
		CHECK(observable_info->arguments[0].type == Variant::STRING);

		const String path = "res://completion/annotation_completion.gd";
		// The editor marks the cursor with this sentinel; the parser turns it into the
		// completion position (without it no completion context is recorded).
		const String cursor = String::chr(0xFFFF);

		// Completing after "@" offers the built-in annotations, @observable included.
		{
			List<EditorLanguage::CompletionOption> options;
			bool forced = false;
			String call_hint;
			ERR_PRINT_OFF;
			GDScriptEditorLanguage::get_singleton()->complete_code("@" + cursor, path, nullptr, &options, forced, call_hint);
			ERR_PRINT_ON;

			bool has_observable = false;
			bool has_export = false;
			for (const EditorLanguage::CompletionOption &E : options) {
				if (String(E.display) == "observable") {
					has_observable = true;
				} else if (String(E.display) == "export") {
					has_export = true;
				}
			}
			CHECK(has_observable);
			CHECK(has_export);
		}

		// Inside the parentheses the argument hint describes the registered signature.
		{
			List<EditorLanguage::CompletionOption> options;
			bool forced = false;
			String call_hint;
			ERR_PRINT_OFF;
			GDScriptEditorLanguage::get_singleton()->complete_code("@observable(" + cursor, path, nullptr, &options, forced, call_hint);
			ERR_PRINT_ON;
			CHECK(call_hint.contains("signal: String"));
		}

		finish_language();
	}
}
} // namespace GDScriptTests

#endif
