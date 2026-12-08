#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/script_language.h"

class LuauScript final : public Script {
	GDCLASS(LuauScript, Script);

	String source_code;
	StringName base_type = "Node";
	PackedByteArray bytecode;
	HashMap<StringName, int> method_lines;

public:
	const PackedByteArray &get_bytecode() const { return bytecode; }

	bool can_instantiate() const override;
	Ref<Script> get_base_script() const override { return {}; }
	StringName get_global_name() const override { return {}; }
	bool inherits_script(const Ref<Script> &p_script) const override { return false; }
	StringName get_instance_base_type() const override { return base_type; }
	ScriptInstance *instance_create(Object *p_owner) override;
	bool has_source_code() const override { return !source_code.is_empty(); }
	String get_source_code() const override { return source_code; }
	void set_source_code(const String &p_code) override { source_code = p_code; }
	Error reload(bool p_keep_state = false) override;
	bool has_method(const StringName &p_method) const override { return method_lines.has(p_method); }
	MethodInfo get_method_info(const StringName &p_method) const override;
	int get_member_line(const StringName &p_member) const override;
	bool is_tool() const override { return false; }
	bool is_script_valid() const override { return !bytecode.is_empty(); }
	bool is_abstract() const override { return false; }
	ScriptLanguage *get_language() const override;
	bool has_script_signal(const StringName &p_signal) const override { return false; }
	void get_script_signal_list(List<MethodInfo> *r_signals) const override {}
	bool get_property_default_value(const StringName &p_property, Variant &r_value) const override { return false; }
	void get_script_method_list(List<MethodInfo> *r_list) const override;
	void get_script_property_list(List<PropertyInfo> *r_list) const override {}
	const Variant get_rpc_config() const override { return {}; }

#ifdef TOOLS_ENABLED
	PlaceHolderScriptInstance *placeholder_instance_create(Object *p_owner) override;
	StringName get_doc_class_name() const override { return {}; }
	Vector<DocData::ClassDoc> get_documentation() const override { return {}; }
	String get_class_icon_path() const override { return {}; }
#endif
};

class ResourceFormatLoaderLuau final : public ResourceFormatLoader {
	GDSOFTCLASS(ResourceFormatLoaderLuau, ResourceFormatLoader);

public:
	Ref<Resource> load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) override;
	void get_recognized_extensions(List<String> *r_extensions) const override;
	bool handles_type(const String &p_type) const override;
	String get_resource_type(const String &p_path) const override;
};

class ResourceFormatSaverLuau final : public ResourceFormatSaver {
	GDSOFTCLASS(ResourceFormatSaverLuau, ResourceFormatSaver);

public:
	Error save(const Ref<Resource> &p_resource, const String &p_path, uint32_t p_flags) override;
	void get_recognized_extensions(const Ref<Resource> &p_resource, List<String> *r_extensions) const override;
	bool recognize(const Ref<Resource> &p_resource) const override;
};
