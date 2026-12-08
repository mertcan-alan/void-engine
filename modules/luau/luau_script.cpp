#include "luau_script.h"

#include "luau_api.h"
#include "luau_language.h"
#include "luau_source.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/object/method_bind.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "scene/animation/tween.h"
#include "scene/main/node.h"
#include "scene/resources/animation.h"

#include "lua.h"
#include "lualib.h"

namespace {

constexpr const char *VARIANT_METATABLE = "Void.Variant";
constexpr const char *METHODS_KEY = "Void.Methods";
constexpr const char *SERVICES_KEY = "Void.Services";
constexpr uint64_t EXECUTION_BUDGET_USEC = 100000;

String read_string(lua_State *p_state, int p_index) {
	size_t length = 0;
	const char *value = lua_tolstring(p_state, p_index, &length);
	return value ? String::utf8(value, length) : String();
}

void push_string(lua_State *p_state, const String &p_value) {
	const CharString value = p_value.utf8();
	lua_pushlstring(p_state, value.get_data(), value.length());
}

Variant *get_boxed_variant(lua_State *p_state, int p_index) {
	if (lua_type(p_state, p_index) != LUA_TUSERDATA || !lua_getmetatable(p_state, p_index)) {
		return nullptr;
	}
	luaL_getmetatable(p_state, VARIANT_METATABLE);
	const bool matches = lua_rawequal(p_state, -1, -2);
	lua_pop(p_state, 2);
	return matches ? static_cast<Variant *>(lua_touserdata(p_state, p_index)) : nullptr;
}

void push_variant(lua_State *p_state, const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::NIL:
			lua_pushnil(p_state);
			return;
		case Variant::BOOL:
			lua_pushboolean(p_state, bool(p_value));
			return;
		case Variant::INT:
		case Variant::FLOAT:
			lua_pushnumber(p_state, double(p_value));
			return;
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::NODE_PATH:
			push_string(p_state, String(p_value));
			return;
		case Variant::OBJECT:
			if (!p_value.get_validated_object()) {
				lua_pushnil(p_state);
				return;
			}
			break;
		default:
			break;
	}
	void *storage = lua_newuserdatadtor(p_state, sizeof(Variant), [](void *p_storage) {
		static_cast<Variant *>(p_storage)->~Variant();
	});
	new (storage) Variant(p_value);
	luaL_getmetatable(p_state, VARIANT_METATABLE);
	lua_setmetatable(p_state, -2);
}

bool read_variant(lua_State *p_state, int p_index, Variant &r_value) {
	switch (lua_type(p_state, p_index)) {
		case LUA_TNIL:
			r_value = Variant();
			return true;
		case LUA_TBOOLEAN:
			r_value = bool(lua_toboolean(p_state, p_index));
			return true;
		case LUA_TNUMBER:
			r_value = lua_tonumber(p_state, p_index);
			return true;
		case LUA_TSTRING:
			r_value = read_string(p_state, p_index);
			return true;
		default:
			if (const Variant *boxed = get_boxed_variant(p_state, p_index)) {
				r_value = *boxed;
				return true;
			}
			return false;
	}
}

int call_bound_method(lua_State *p_state) {
	const auto *self = static_cast<const Variant *>(luaL_checkudata(p_state, 1, VARIANT_METATABLE));
	Object *object = self->get_validated_object();
	if (!object) {
		luaL_error(p_state, "The Godot object no longer exists");
	}
	const StringName name = read_string(p_state, lua_upvalueindex(1));
	const MethodBind *method = ClassDB::get_method(object->get_class_name(), name);
	if (!method || !VoidLuau::can_bridge_method(name)) {
		luaL_error(p_state, "Godot method is unavailable for this object");
	}
	const int count = lua_gettop(p_state) - 1;
	Vector<Variant> arguments;
	Vector<const Variant *> pointers;
	if (arguments.resize(count) != OK || pointers.resize(count) != OK) {
		luaL_error(p_state, "Could not allocate method arguments");
	}
	Variant *values = arguments.ptrw();
	const Variant **argv = pointers.ptrw();
	for (int i = 0; i < count; i++) {
		if (!read_variant(p_state, i + 2, values[i])) {
			luaL_error(p_state, "Unsupported argument %d for a Godot method", i + 1);
		}
		if (i < method->get_argument_count() && values[i].get_type() == Variant::FLOAT && method->get_argument_type(i) == Variant::INT) {
			const double number = values[i];
			if (number < -9223372036854775808.0 || number >= 9223372036854775808.0 || Math::floor(number) != number) {
				luaL_error(p_state, "Argument %d requires an integer", i + 1);
			}
			values[i] = int64_t(number);
		}
		argv[i] = &values[i];
	}
	Callable::CallError error;
	const Variant result = method->call(object, argv, count, error);
	if (error.error != Callable::CallError::CALL_OK) {
		luaL_error(p_state, "%s", Variant::get_callable_error_text(Callable(object, name), argv, count, error).utf8().get_data());
	}
	push_variant(p_state, result);
	return 1;
}

int index_variant(lua_State *p_state) {
	auto *self = static_cast<Variant *>(luaL_checkudata(p_state, 1, VARIANT_METATABLE));
	luaL_checktype(p_state, 2, LUA_TSTRING);
	const StringName name = read_string(p_state, 2);
	if (self->get_type() == Variant::OBJECT) {
		Object *object = self->get_validated_object();
		if (!object) {
			luaL_error(p_state, "The Godot object no longer exists");
		}
		const StringName &class_name = object->get_class_name();
		StringName method_name = name;
		for (const VoidLuau::MethodAlias &alias : VoidLuau::method_aliases) {
			if (name == alias.name && class_name == alias.class_name) {
				method_name = alias.method;
				break;
			}
		}
		if (VoidLuau::can_bridge_method(method_name) && ClassDB::get_method(class_name, method_name)) {
			push_string(p_state, String(method_name));
			lua_pushcclosure(p_state, call_bound_method, "Godot method", 1);
			return 1;
		}
	}
	bool valid = false;
	const Variant value = self->get_named(name, valid);
	push_variant(p_state, valid ? value : Variant());
	return 1;
}

int set_variant_member(lua_State *p_state) {
	auto *self = static_cast<Variant *>(luaL_checkudata(p_state, 1, VARIANT_METATABLE));
	luaL_checktype(p_state, 2, LUA_TSTRING);
	const StringName name = read_string(p_state, 2);
	if (self->get_type() == Variant::OBJECT && (!self->get_validated_object() || name == "script")) {
		luaL_error(p_state, "The Godot object or writable property is unavailable");
	}
	Variant value;
	if (!read_variant(p_state, 3, value)) {
		luaL_error(p_state, "Unsupported value for a Godot property");
	}
	bool valid = false;
	self->set_named(name, value, valid);
	if (!valid) {
		luaL_error(p_state, "Unknown Godot property or incompatible value");
	}
	return 0;
}

int equal_variants(lua_State *p_state) {
	const Variant *left = get_boxed_variant(p_state, 1);
	const Variant *right = get_boxed_variant(p_state, 2);
	lua_pushboolean(p_state, left && right && *left == *right);
	return 1;
}

int variant_to_string(lua_State *p_state) {
	const auto *value = static_cast<const Variant *>(luaL_checkudata(p_state, 1, VARIANT_METATABLE));
	push_string(p_state, value->stringify());
	return 1;
}

int make_vector2(lua_State *p_state) {
	push_variant(p_state, Vector2(luaL_optnumber(p_state, 1, 0), luaL_optnumber(p_state, 2, 0)));
	return 1;
}

int make_vector3(lua_State *p_state) {
	push_variant(p_state, Vector3(luaL_optnumber(p_state, 1, 0), luaL_optnumber(p_state, 2, 0), luaL_optnumber(p_state, 3, 0)));
	return 1;
}

int print_to_output(lua_State *p_state) {
	const int count = lua_gettop(p_state);
	String line;
	for (int i = 1; i <= count; i++) {
		if (i > 1) {
			line += "\t";
		}
		luaL_tolstring(p_state, i, nullptr);
		line += read_string(p_state, -1);
		lua_pop(p_state, 1);
	}
	print_line(line);
	return 0;
}

void register_vector(lua_State *p_state, const char *p_name, lua_CFunction p_constructor) {
	lua_newtable(p_state);
	lua_pushcfunction(p_state, p_constructor, "new");
	lua_setfield(p_state, -2, "new");
	lua_setglobal(p_state, p_name);
}

int create_tween(lua_State *p_state) {
	const Variant *owner_value = get_boxed_variant(p_state, lua_upvalueindex(1));
	Node *owner = owner_value ? Object::cast_to<Node>(owner_value->get_validated_object()) : nullptr;
	const Variant *target_value = get_boxed_variant(p_state, 2);
	Object *target = target_value ? target_value->get_validated_object() : nullptr;
	const double duration = luaL_checknumber(p_state, 3);
	luaL_checktype(p_state, 4, LUA_TTABLE);
	if (!owner || !owner->is_inside_tree() || !target) {
		luaL_error(p_state, "Create a tween from a node in the scene tree and pass a valid target object");
	}
	if (!Math::is_finite(duration) || duration < 0) {
		luaL_error(p_state, "Tween duration must be finite and non-negative");
	}

	struct Goal {
		NodePath property;
		Variant value;
	};
	Vector<Goal> goals;
	lua_pushnil(p_state);
	while (lua_next(p_state, 4)) {
		luaL_checktype(p_state, -2, LUA_TSTRING);
		const String property = read_string(p_state, -2);
		const NodePath path = NodePath(property).get_as_property_path();
		const Vector<StringName> subnames = path.get_subnames();
		Variant value;
		bool valid = false;
		if (subnames.is_empty() || subnames.has(SNAME("script")) || !read_variant(p_state, -1, value)) {
			luaL_error(p_state, "Invalid tween goal for '%s'", property.utf8().get_data());
		}
		const Variant current = target->get_indexed(subnames, &valid);
		if (!valid || !Animation::validate_type_match(current, value)) {
			luaL_error(p_state, "Invalid tween goal for '%s'", property.utf8().get_data());
		}
		goals.push_back({ path, value });
		lua_pop(p_state, 1);
	}
	if (goals.is_empty()) {
		luaL_error(p_state, "TweenService:Create requires at least one goal");
	}

	Ref<Tween> tween = owner->create_tween();
	if (tween.is_null()) {
		luaL_error(p_state, "The scene could not create a tween");
	}
	tween->set_parallel(true);
	for (const Goal &goal : goals) {
		const Ref<PropertyTweener> tweener = tween->tween_property(target, goal.property, goal.value, duration);
		if (tweener.is_null()) {
			tween->kill();
			luaL_error(p_state, "The scene could not add a tween goal");
		}
	}
	tween->pause();
	push_variant(p_state, Variant(tween.ptr()));
	return 1;
}

int get_service(lua_State *p_state) {
	const char *name = luaL_checkstring(p_state, 2);
	lua_getfield(p_state, LUA_REGISTRYINDEX, SERVICES_KEY);
	lua_getfield(p_state, -1, name);
	if (lua_isnil(p_state, -1)) {
		luaL_error(p_state, "Unknown Void service '%s'", name);
	}
	return 1;
}

void register_services(lua_State *p_state, Object *p_owner) {
	lua_newtable(p_state);
	Engine *engine = Engine::get_singleton();
	for (const VoidLuau::Service &service : VoidLuau::services) {
		if (service.singleton) {
			push_variant(p_state, engine->has_singleton(service.singleton) ? engine->get_singleton_object(service.singleton) : nullptr);
		} else {
			lua_newtable(p_state);
			push_variant(p_state, p_owner);
			lua_pushcclosure(p_state, create_tween, "Create", 1);
			lua_setfield(p_state, -2, "Create");
		}
		lua_pushvalue(p_state, -1);
		lua_setglobal(p_state, service.name);
		lua_setfield(p_state, -2, service.name);
	}
	lua_setfield(p_state, LUA_REGISTRYINDEX, SERVICES_KEY);

	lua_newtable(p_state);
	lua_pushcfunction(p_state, get_service, "GetService");
	lua_setfield(p_state, -2, "GetService");
	lua_setglobal(p_state, "game");
}

class LuauInstance final : public ScriptInstance {
	Ref<LuauScript> script;
	Object *owner = nullptr;
	lua_State *state = nullptr;
	mutable Mutex mutex;
	uint64_t deadline = 0;
	bool faulted = false;

	static void interrupt(lua_State *p_state, int p_gc) {
		if (p_gc >= 0) {
			return;
		}
		const auto *instance = static_cast<LuauInstance *>(lua_callbacks(p_state)->userdata);
		if (instance->deadline && OS::get_singleton()->get_ticks_usec() >= instance->deadline) {
			luaL_error(p_state, "Luau callback exceeded its execution time budget");
		}
	}

	Error run_protected(int p_arg_count) {
		const uint64_t previous_deadline = deadline;
		if (!deadline) {
			deadline = OS::get_singleton()->get_ticks_usec() + EXECUTION_BUDGET_USEC;
		}
		const int status = lua_pcall(state, p_arg_count, 1, 0);
		deadline = previous_deadline;
		return status == LUA_OK ? OK : FAILED;
	}

	void report_error() {
		const String message = read_string(state, -1);
		ERR_PRINT(vformat("Luau %s: %s", script->get_path(), message.is_empty() ? String("unknown runtime error") : message));
		faulted = true;
	}

	void push_callback(const StringName &p_name) const {
		lua_getfield(state, LUA_REGISTRYINDEX, METHODS_KEY);
		push_string(state, String(p_name));
		lua_rawget(state, -2);
		lua_remove(state, -2);
	}

public:
	LuauInstance(const Ref<LuauScript> &p_script, Object *p_owner) :
			script(p_script), owner(p_owner) {}

	bool initialize() {
		state = luaL_newstate();
		ERR_FAIL_NULL_V(state, false);
		lua_callbacks(state)->userdata = this;
		lua_callbacks(state)->interrupt = interrupt;
		luaL_openlibs(state);

		luaL_newmetatable(state, VARIANT_METATABLE);
		lua_pushcfunction(state, index_variant, "__index");
		lua_setfield(state, -2, "__index");
		lua_pushcfunction(state, set_variant_member, "__newindex");
		lua_setfield(state, -2, "__newindex");
		lua_pushcfunction(state, equal_variants, "__eq");
		lua_setfield(state, -2, "__eq");
		lua_pushcfunction(state, variant_to_string, "__tostring");
		lua_setfield(state, -2, "__tostring");
		lua_pushboolean(state, false);
		lua_setfield(state, -2, "__metatable");
		lua_setreadonly(state, -1, true);
		lua_pop(state, 1);

		register_vector(state, "Vector2", make_vector2);
		register_vector(state, "Vector3", make_vector3);
		register_services(state, owner);
		lua_pushcfunction(state, print_to_output, "print");
		lua_setglobal(state, "print");
		push_variant(state, owner);
		lua_setglobal(state, "script");
		luaL_sandbox(state);
		luaL_sandboxthread(state);

		const PackedByteArray &code = script->get_bytecode();
		const CharString chunk = ("@" + script->get_path()).utf8();
		if (luau_load(state, chunk.get_data(), reinterpret_cast<const char *>(code.ptr()), code.size(), 0) != 0 || run_protected(0) != OK) {
			report_error();
			return false;
		}
		if (!lua_istable(state, -1)) {
			ERR_PRINT(vformat("Luau %s must return a table of callbacks.", script->get_path()));
			return false;
		}
		lua_setreadonly(state, -1, true);
		lua_setfield(state, LUA_REGISTRYINDEX, METHODS_KEY);
		return true;
	}

	~LuauInstance() override {
		if (state) {
			lua_close(state);
		}
	}

	bool set(const StringName &p_name, const Variant &p_value) override { return false; }
	bool get(const StringName &p_name, Variant &r_value) const override { return false; }
	void get_property_list(List<PropertyInfo> *r_properties) const override {}
	Variant::Type get_property_type(const StringName &p_name, bool *r_is_valid) const override {
		if (r_is_valid) {
			*r_is_valid = false;
		}
		return Variant::NIL;
	}
	void validate_property(PropertyInfo &p_property) const override {}
	bool property_can_revert(const StringName &p_name) const override { return false; }
	bool property_get_revert(const StringName &p_name, Variant &r_ret) const override { return false; }
	Object *get_owner() override { return owner; }
	Script *get_script() const override { return script.ptr(); }
	ScriptLanguage *get_language() override { return script->get_language(); }
	void get_method_list(List<MethodInfo> *r_list) const override { script->get_script_method_list(r_list); }
	bool has_method(const StringName &p_name) const override {
		MutexLock lock(mutex);
		if (faulted) {
			return false;
		}
		push_callback(p_name);
		const bool found = lua_isfunction(state, -1);
		lua_pop(state, 1);
		return found;
	}

	Variant callp(const StringName &p_name, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		MutexLock lock(mutex);
		r_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		if (faulted || !lua_checkstack(state, p_argcount + 4)) {
			return {};
		}
		const int before = lua_gettop(state);
		push_callback(p_name);
		if (!lua_isfunction(state, -1)) {
			lua_settop(state, before);
			return {};
		}
		for (int i = 0; i < p_argcount; i++) {
			push_variant(state, *p_args[i]);
		}
		r_error.error = Callable::CallError::CALL_OK;
		Variant result;
		if (run_protected(p_argcount) == OK) {
			read_variant(state, -1, result);
		} else {
			report_error();
		}
		lua_settop(state, before);
		return result;
	}

	void notification(int p_notification, bool p_reversed) override { call("_notification", p_notification); }
};

} // namespace

bool LuauScript::can_instantiate() const {
	return is_script_valid() && ScriptServer::is_scripting_enabled() && !Engine::get_singleton()->is_editor_hint();
}

ScriptInstance *LuauScript::instance_create(Object *p_owner) {
	ERR_FAIL_COND_V(!can_instantiate() || !p_owner->is_class(base_type), nullptr);
	LuauInstance *instance = memnew(LuauInstance(Ref<LuauScript>(this), p_owner));
	if (!instance->initialize()) {
		memdelete(instance);
		return nullptr;
	}
	return instance;
}

Error LuauScript::reload(bool p_keep_state) {
	method_lines.clear();
	bytecode.clear();
	base_type = VoidLuau::get_base_type(source_code);
	VoidLuau::SourceError error;
	if (!VoidLuau::parse(source_code, method_lines, error)) {
		ERR_PRINT(vformat("Luau %s:%d:%d: %s", get_path(), error.line, error.column, error.message));
		return ERR_PARSE_ERROR;
	}
	bytecode = VoidLuau::compile(source_code);
	ERR_FAIL_COND_V_MSG(bytecode.is_empty(), ERR_COMPILATION_FAILED, "Luau bytecode could not be compiled.");
	return OK;
}

MethodInfo LuauScript::get_method_info(const StringName &p_method) const {
	return has_method(p_method) ? MethodInfo(p_method) : MethodInfo();
}

int LuauScript::get_member_line(const StringName &p_member) const {
	const int *line = method_lines.getptr(p_member);
	return line ? *line : -1;
}

void LuauScript::get_script_method_list(List<MethodInfo> *r_list) const {
	for (const KeyValue<StringName, int> &entry : method_lines) {
		r_list->push_back(MethodInfo(entry.key));
	}
}

ScriptLanguage *LuauScript::get_language() const {
	return LuauLanguage::get_singleton();
}

#ifdef TOOLS_ENABLED
PlaceHolderScriptInstance *LuauScript::placeholder_instance_create(Object *p_owner) {
	return memnew(PlaceHolderScriptInstance(get_language(), Ref<Script>(this), p_owner));
}
#endif

Ref<Resource> ResourceFormatLoaderLuau::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error error = OK;
	const String code = FileAccess::get_file_as_string(p_path, &error);
	if (r_error) {
		*r_error = error;
	}
	if (error != OK) {
		return {};
	}
	Ref<LuauScript> script;
	script.instantiate();
	script->set_path_cache(p_original_path.is_empty() ? p_path : p_original_path);
	script->set_source_code(code);
	script->reload();
	return script;
}

void ResourceFormatLoaderLuau::get_recognized_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("luau");
	r_extensions->push_back("lua");
}

bool ResourceFormatLoaderLuau::handles_type(const String &p_type) const {
	return p_type == "Script" || p_type == "LuauScript";
}

String ResourceFormatLoaderLuau::get_resource_type(const String &p_path) const {
	const String extension = p_path.get_extension().to_lower();
	return extension == "lua" || extension == "luau" ? String("LuauScript") : String();
}

Error ResourceFormatSaverLuau::save(const Ref<Resource> &p_resource, const String &p_path, uint32_t p_flags) {
	const Ref<LuauScript> script = p_resource;
	ERR_FAIL_COND_V(script.is_null(), ERR_INVALID_PARAMETER);
	Error error;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &error);
	if (error != OK || !file->store_string(script->get_source_code())) {
		return error != OK ? error : ERR_FILE_CANT_WRITE;
	}
	if (ScriptServer::is_reload_scripts_on_save_enabled()) {
		script->reload();
	}
	return OK;
}

void ResourceFormatSaverLuau::get_recognized_extensions(const Ref<Resource> &p_resource, List<String> *r_extensions) const {
	if (recognize(p_resource)) {
		r_extensions->push_back("luau");
		r_extensions->push_back("lua");
	}
}

bool ResourceFormatSaverLuau::recognize(const Ref<Resource> &p_resource) const {
	return Object::cast_to<LuauScript>(p_resource.ptr()) != nullptr;
}
