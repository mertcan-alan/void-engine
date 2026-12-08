#include "luau_language.h"

#ifdef TOOLS_ENABLED

#include "luau_api.h"
#include "luau_source.h"

#include "core/object/class_db.h"
#include "core/string/char_utils.h"

#include "Luau/Parser.h"

namespace {

using Kind = EditorLanguage::CompletionKind;
using Option = EditorLanguage::CompletionOption;

StringName get_service_class(const String &p_name) {
	for (const VoidLuau::Service &service : VoidLuau::services) {
		if (p_name == service.name) {
			return service.singleton ? service.singleton : service.name;
		}
	}
	return {};
}

class VisibleLocals final : public Luau::AstVisitor {
	const Luau::Position cursor;
	const StringName script_class;

	StringName get_expression_class(const Luau::AstExpr *p_expression) const {
		if (const auto *local = p_expression->as<Luau::AstExprLocal>()) {
			return get_class(String::utf8(local->local->name.value));
		}
		if (const auto *global = p_expression->as<Luau::AstExprGlobal>()) {
			return get_class(String::utf8(global->name.value));
		}
		const auto *call = p_expression->as<Luau::AstExprCall>();
		const auto *member = call && call->self ? call->func->as<Luau::AstExprIndexName>() : nullptr;
		if (!member) {
			return {};
		}
		const auto *receiver = member->expr->as<Luau::AstExprGlobal>();
		if (receiver && receiver->name == "game" && member->index == "GetService" && call->args.size == 1) {
			if (const auto *service = call->args.data[0]->as<Luau::AstExprConstantString>()) {
				return get_service_class(String::utf8(service->value.data, service->value.size));
			}
		}
		if (member->index == "Create" && get_expression_class(member->expr) == "TweenService") {
			return "Tween";
		}
		return {};
	}

public:
	HashMap<String, StringName> variables;

	VisibleLocals(Luau::Position p_cursor, const StringName &p_script_class) :
			cursor(p_cursor), script_class(p_script_class) {}

	StringName get_class(const String &p_name) const {
		if (const StringName *type = variables.getptr(p_name)) {
			return *type;
		}
		return p_name == "script" ? script_class : get_service_class(p_name);
	}

	bool visit(Luau::AstStatBlock *p_block) override {
		return p_block->location.containsClosed(cursor);
	}

	bool visit(Luau::AstStatLocal *p_stat) override {
		if (p_stat->location.end <= cursor) {
			Vector<StringName> types;
			for (size_t i = 0; i < p_stat->vars.size; ++i) {
				types.push_back(i < p_stat->values.size ? get_expression_class(p_stat->values.data[i]) : StringName());
			}
			for (size_t i = 0; i < p_stat->vars.size; ++i) {
				variables.insert(String::utf8(p_stat->vars.data[i]->name.value), types[i]);
			}
		}
		return true;
	}

	bool visit(Luau::AstExprFunction *p_function) override {
		if (!p_function->body->location.containsClosed(cursor)) {
			return false;
		}
		for (const Luau::AstLocal *argument : p_function->args) {
			variables.insert(String::utf8(argument->name.value), StringName());
		}
		return true;
	}
};

void add_method(List<Option> &r_options, const String &p_name, int p_arguments) {
	Option option(p_name, Kind::FUNCTION);
	option.insert_text += p_arguments == 0 ? "()" : "(";
	r_options.push_back(option);
}

void complete_members(const StringName &p_class, bool p_methods, List<Option> &r_options) {
	if (p_class == "TweenService") {
		if (p_methods) {
			add_method(r_options, "Create", 3);
		}
		return;
	}
	if (p_class.is_empty() || !ClassDB::class_exists(p_class)) {
		return;
	}
	if (p_methods) {
		List<MethodInfo> methods;
		ClassDB::get_method_list(p_class, &methods);
		for (const MethodInfo &method : methods) {
			if (!String(method.name).begins_with("_") && VoidLuau::can_bridge_method(method.name) &&
					ClassDB::get_method(p_class, method.name)) {
				add_method(r_options, method.name, method.arguments.size());
			}
		}
		for (const VoidLuau::MethodAlias &alias : VoidLuau::method_aliases) {
			if (p_class == alias.class_name) {
				// Native method names remain available alongside the shorter aliases.
				const MethodBind *method = ClassDB::get_method(p_class, alias.method);
				if (method) {
					add_method(r_options, alias.name, method->get_argument_count());
				}
			}
		}
	} else {
		List<PropertyInfo> properties;
		ClassDB::get_property_list(p_class, &properties);
		for (const PropertyInfo &property : properties) {
			if (!(property.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) &&
					String(property.name).is_valid_ascii_identifier()) {
				r_options.push_back(Option(property.name, Kind::MEMBER_VARIABLE));
			}
		}
	}
}

void complete_callbacks(const StringName &p_class, List<Option> &r_options) {
	List<MethodInfo> methods;
	ClassDB::get_virtual_methods(p_class, &methods);
	for (const MethodInfo &method : methods) {
		Option option(method.name, Kind::FUNCTION);
		option.insert_text += "(";
		bool first = true;
		for (const PropertyInfo &argument : method.arguments) {
			if (!first) {
				option.insert_text += ", ";
			}
			option.insert_text += argument.name;
			first = false;
		}
		option.insert_text += ")";
		r_options.push_back(option);
	}
}

int identifier_start(const String &p_line, int p_end) {
	while (p_end > 0 && is_ascii_identifier_char(p_line[p_end - 1])) {
		--p_end;
	}
	return p_end;
}

} // namespace

Error LuauLanguage::Editor::complete_code(const String &p_code, const String &p_path, Object *p_owner, List<CompletionOption> *r_options, bool &r_force, String &r_call_hint) {
	r_force = false;
	r_call_hint = String();
	const int cursor = p_code.find_char(0xFFFF);
	if (cursor < 0 || !r_options) {
		return ERR_INVALID_PARAMETER;
	}
	const String before = p_code.substr(0, cursor);
	const String line = before.substr(before.rfind_char('\n') + 1);
	if (line.lstrip(" \t").begins_with("--")) {
		return OK;
	}

	const String service_call = "game:GetService(";
	const int service_start = line.rfind(service_call);
	if (service_start >= 0) {
		const String argument = line.substr(service_start + service_call.length()).strip_edges();
		if (argument.is_empty() || ((argument[0] == '"' || argument[0] == '\'') && !argument.substr(1).contains_char(argument[0]))) {
			for (const VoidLuau::Service &service : VoidLuau::services) {
				r_options->push_back(Option(String(service.name).quote(), Kind::CONSTANT));
			}
			r_force = true;
			return OK;
		}
	}
	if (line.ends_with("TweenService:Create(")) {
		r_call_hint = "TweenService:Create(target, duration, goals) -> Tween";
		return OK;
	}

	const int member_start = identifier_start(line, line.length());
	const bool member_access = member_start > 0 && (line[member_start - 1] == '.' || line[member_start - 1] == ':');
	const int receiver_start = member_access ? identifier_start(line, member_start - 1) : 0;
	const String receiver = member_access ? line.substr(receiver_start, member_start - receiver_start - 1) : String();
	const StringName script_class = p_owner ? p_owner->get_class_name() : VoidLuau::get_base_type(p_code);
	if (member_access && line.substr(0, receiver_start).strip_edges() == "function" && line[member_start - 1] == '.') {
		complete_callbacks(script_class, *r_options);
		return OK;
	}

	const CharString source = (before + p_code.substr(cursor + 1)).utf8();
	Luau::Allocator allocator;
	Luau::AstNameTable names(allocator);
	const Luau::ParseResult parsed = Luau::Parser::parse(source.get_data(), source.length(), names, allocator);
	VisibleLocals locals(Luau::Position(before.count("\n"), line.utf8().length()), script_class);
	if (parsed.root) {
		parsed.root->visit(&locals);
	}

	if (member_access) {
		const bool methods = line[member_start - 1] == ':';
		if (!locals.variables.has(receiver) && receiver == "game" && methods) {
			add_method(*r_options, "GetService", 1);
		} else if (!locals.variables.has(receiver) && (receiver == "Vector2" || receiver == "Vector3") && !methods) {
			add_method(*r_options, "new", receiver == "Vector2" ? 2 : 3);
		} else {
			complete_members(locals.get_class(receiver), methods, *r_options);
		}
		return OK;
	}

	for (const KeyValue<String, StringName> &variable : locals.variables) {
		r_options->push_back(Option(variable.key, Kind::VARIABLE, CompletionLocation::LOCAL));
	}
	for (const VoidLuau::Service &service : VoidLuau::services) {
		if (!locals.variables.has(service.name)) {
			r_options->push_back(Option(service.name, Kind::CONSTANT));
		}
	}
	for (const char *global : { "script", "game", "Vector2", "Vector3", "math", "string", "table", "coroutine" }) {
		if (!locals.variables.has(global)) {
			r_options->push_back(Option(global, Kind::CONSTANT));
		}
	}
	for (const char *function : { "print", "assert", "error", "pairs", "ipairs", "type", "tonumber", "tostring" }) {
		if (!locals.variables.has(function)) {
			add_method(*r_options, function, 1);
		}
	}
	for (const String &keyword : LuauLanguage::get_singleton()->get_reserved_words()) {
		if (keyword != "type") {
			r_options->push_back(Option(keyword, Kind::KEYWORD));
		}
	}
	return OK;
}

#endif // TOOLS_ENABLED
