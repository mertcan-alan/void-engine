#include "luau_source.h"

#include "core/object/class_db.h"

#include "Luau/Parser.h"
#include "luacode.h"

#include <cstdlib>
#include <cstring>

namespace VoidLuau {

constexpr const char *BASE_DIRECTIVE = "-- extends ";

StringName get_base_type(const String &p_code) {
	const String first_line = p_code.get_slice("\n", 0).strip_edges();
	if (first_line.begins_with(BASE_DIRECTIVE)) {
		return first_line.trim_prefix(BASE_DIRECTIVE).strip_edges();
	}
	return "Node";
}

bool parse(const String &p_code, HashMap<StringName, int> &r_methods, SourceError &r_error) {
	const StringName base = get_base_type(p_code);
	if (!ClassDB::class_exists(base) || !ClassDB::is_parent_class(base, "Node")) {
		r_error.message = vformat("%s is not a Node class.", base);
		return false;
	}
	const CharString source = p_code.utf8();
	Luau::Allocator allocator;
	Luau::AstNameTable names(allocator);
	const Luau::ParseResult result = Luau::Parser::parse(source.get_data(), source.length(), names, allocator);
	if (!result.errors.empty()) {
		const Luau::ParseError &error = result.errors.front();
		r_error.message = String::utf8(error.getMessage().c_str());
		r_error.line = error.getLocation().begin.line + 1;
		r_error.column = error.getLocation().begin.column + 1;
		return false;
	}
	const Luau::AstLocal *returned_table = nullptr;
	for (Luau::AstStat *statement : result.root->body) {
		const auto *return_statement = statement->as<Luau::AstStatReturn>();
		if (return_statement && return_statement->list.size == 1) {
			if (const auto *returned = return_statement->list.data[0]->as<Luau::AstExprLocal>()) {
				returned_table = returned->local;
			}
		}
	}
	if (returned_table) {
		for (Luau::AstStat *statement : result.root->body) {
			const auto *function = statement->as<Luau::AstStatFunction>();
			const auto *member = function ? function->name->as<Luau::AstExprIndexName>() : nullptr;
			const auto *owner = member ? member->expr->as<Luau::AstExprLocal>() : nullptr;
			if (owner && owner->local == returned_table) {
				r_methods.insert(String::utf8(member->index.value), statement->location.begin.line + 1);
			}
		}
	}
	return true;
}

PackedByteArray compile(const String &p_code) {
	const CharString source = p_code.utf8();
	static const char *const mutable_globals[] = { "script", nullptr };
	lua_CompileOptions options = {};
	options.optimizationLevel = 1;
	options.debugLevel = 1;
	options.mutableGlobals = mutable_globals;
	size_t size = 0;
	char *compiled = luau_compile(source.get_data(), source.length(), &options, &size);
	PackedByteArray bytecode;
	if (compiled && size > 0 && compiled[0] != '\0' && bytecode.resize(size) == OK) {
		std::memcpy(bytecode.ptrw(), compiled, size);
	}
	std::free(compiled);
	return bytecode;
}

} // namespace VoidLuau
