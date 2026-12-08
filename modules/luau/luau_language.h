#pragma once

#include "core/object/script_language.h"

#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#endif

class LuauLanguage final : public ScriptLanguage {
	static LuauLanguage *singleton;

#ifdef TOOLS_ENABLED
	class Editor final : public EditorLanguage {
	public:
		bool validate(const String &p_code, const String &p_path, List<ScriptError> *r_errors, List<Warning> *r_warnings, List<String> *r_functions, HashSet<int> *r_safe_lines) const override;
		int32_t find_function(const String &p_function, const String &p_code) const override;
		Error complete_code(const String &p_code, const String &p_path, Object *p_owner, List<CompletionOption> *r_options, bool &r_force, String &r_call_hint) override;
	};
	Editor editor;
#endif

public:
	static LuauLanguage *get_singleton() { return singleton; }
	LuauLanguage() { singleton = this; }
	~LuauLanguage() override { singleton = nullptr; }

	String get_name() const override { return "Luau"; }
	String get_type() const override { return "LuauScript"; }
	String get_extension() const override { return "luau"; }
	void init() override {}
	void finish() override {}
#ifdef TOOLS_ENABLED
	EditorLanguage *get_editor_language() override { return &editor; }
#endif
	Vector<String> get_reserved_words() const override;
	bool is_control_flow_keyword(const String &p_word) const override;
	Vector<String> get_comment_delimiters() const override { return { "--[[ ]]", "--" }; }
	Vector<String> get_doc_comment_delimiters() const override { return {}; }
	Vector<String> get_string_delimiters() const override { return { "\" \"", "' '", "` `", "[[ ]]" }; }
	Ref<Script> make_template(const String &p_template, const String &p_class_name, const String &p_base_class_name) const override;
	bool supports_builtin_mode() const override { return false; }
	bool can_make_function() const override { return false; }
	String make_function(const String &p_class, const String &p_name, const PackedStringArray &p_args) const override { return {}; }
	void add_global_constant(const StringName &p_variable, const Variant &p_value) override {}

	String debug_get_error() const override { return {}; }
	int debug_get_stack_level_count() const override { return 0; }
	int debug_get_stack_level_line(int p_level) const override { return -1; }
	String debug_get_stack_level_function(int p_level) const override { return {}; }
	String debug_get_stack_level_source(int p_level) const override { return {}; }
	void debug_get_stack_level_locals(int p_level, List<String> *r_locals, List<Variant> *r_values, int p_max_subitems, int p_max_depth) override {}
	void debug_get_stack_level_members(int p_level, List<String> *r_members, List<Variant> *r_values, int p_max_subitems, int p_max_depth) override {}
	void debug_get_globals(List<String> *r_globals, List<Variant> *r_values, int p_max_subitems, int p_max_depth) override {}
	String debug_parse_stack_level_expression(int p_level, const String &p_expression, int p_max_subitems, int p_max_depth) override { return {}; }
	void reload_all_scripts() override {}
	void reload_scripts(const Array &p_scripts) override;
	void reload_tool_script(const Ref<Script> &p_script) override;

	void get_public_functions(List<MethodInfo> *r_functions) const override {}
	void get_public_constants(List<Pair<String, Variant>> *r_constants) const override {}
	void get_public_annotations(List<MethodInfo> *r_annotations) const override {}
	void profiling_start() override {}
	void profiling_stop() override {}
	void profiling_set_save_native_calls(bool p_enable) override {}
	int profiling_get_accumulated_data(ProfilingInfo *r_info_arr, int p_info_max) override { return 0; }
	int profiling_get_frame_data(ProfilingInfo *r_info_arr, int p_info_max) override { return 0; }
};
