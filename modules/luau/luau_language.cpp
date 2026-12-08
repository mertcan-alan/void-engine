#include "luau_language.h"

#include "luau_script.h"
#include "luau_source.h"

LuauLanguage *LuauLanguage::singleton = nullptr;

Vector<String> LuauLanguage::get_reserved_words() const {
	return { "and", "break", "continue", "do", "else", "elseif", "end", "export", "false", "for", "function", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "type", "until", "while" };
}

bool LuauLanguage::is_control_flow_keyword(const String &p_word) const {
	return p_word == "break" || p_word == "continue" || p_word == "else" || p_word == "elseif" ||
			p_word == "for" || p_word == "if" || p_word == "repeat" || p_word == "return" || p_word == "until" || p_word == "while";
}

Ref<Script> LuauLanguage::make_template(const String &p_template, const String &p_class_name, const String &p_base_class_name) const {
	Ref<LuauScript> script;
	script.instantiate();
	const String base = p_base_class_name.is_empty() ? String("Node") : p_base_class_name;
	const String body = p_template.is_empty() ? String("local behavior = {}\n\nfunction behavior._ready()\n\tprint(script.name .. \" is ready\")\nend\n\nreturn behavior\n") : p_template;
	script->set_source_code("-- extends " + base + "\n\n" + body);
	script->reload();
	return script;
}

void LuauLanguage::reload_scripts(const Array &p_scripts) {
	for (int i = 0; i < p_scripts.size(); i++) {
		const Ref<LuauScript> script = p_scripts[i];
		if (script.is_valid()) {
			script->reload();
		}
	}
}

void LuauLanguage::reload_tool_script(const Ref<Script> &p_script) {
	if (p_script.is_valid() && p_script->get_language() == this) {
		p_script->reload();
	}
}

#ifdef TOOLS_ENABLED
bool LuauLanguage::Editor::validate(const String &p_code, const String &p_path, List<ScriptError> *r_errors, List<Warning> *r_warnings, List<String> *r_functions, HashSet<int> *r_safe_lines) const {
	HashMap<StringName, int> methods;
	VoidLuau::SourceError error;
	if (!VoidLuau::parse(p_code, methods, error)) {
		if (r_errors) {
			ScriptError diagnostic;
			diagnostic.path = p_path;
			diagnostic.message = error.message;
			diagnostic.start_line = error.line;
			diagnostic.start_column = error.column;
			r_errors->push_back(diagnostic);
		}
		return false;
	}
	if (r_functions) {
		for (const KeyValue<StringName, int> &method : methods) {
			r_functions->push_back(String(method.key) + ":" + itos(method.value));
		}
	}
	return true;
}

int32_t LuauLanguage::Editor::find_function(const String &p_function, const String &p_code) const {
	HashMap<StringName, int> methods;
	VoidLuau::SourceError error;
	if (VoidLuau::parse(p_code, methods, error)) {
		if (const int *line = methods.getptr(p_function)) {
			return *line - 1;
		}
	}
	return -1;
}
#endif
