#pragma once

#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/variant/variant.h"

namespace VoidLuau {

struct SourceError {
	String message;
	int line = 1;
	int column = 1;
};

StringName get_base_type(const String &p_code);
bool parse(const String &p_code, HashMap<StringName, int> &r_methods, SourceError &r_error);
PackedByteArray compile(const String &p_code);

} // namespace VoidLuau
