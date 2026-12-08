#include "register_types.h"

#include "luau_language.h"
#include "luau_script.h"

#include "core/object/class_db.h"

namespace {
Ref<ResourceFormatLoaderLuau> loader;
Ref<ResourceFormatSaverLuau> saver;
}

void initialize_luau_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SERVERS) {
		return;
	}
	GDREGISTER_CLASS(LuauScript);
	ScriptServer::register_language(memnew(LuauLanguage));
	loader.instantiate();
	ResourceLoader::add_resource_format_loader(loader);
	saver.instantiate();
	ResourceSaver::add_resource_format_saver(saver);
}

void uninitialize_luau_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SERVERS) {
		return;
	}
	ResourceSaver::remove_resource_format_saver(saver);
	saver.unref();
	ResourceLoader::remove_resource_format_loader(loader);
	loader.unref();
	LuauLanguage *language = LuauLanguage::get_singleton();
	ScriptServer::unregister_language(language);
	memdelete(language);
}
