#pragma once

#include "core/string/string_name.h"

namespace VoidLuau {

struct Service {
	const char *name;
	const char *singleton;
};

inline constexpr Service services[] = {
	{ "TweenService", nullptr },
	{ "Input", "Input" },
	{ "UserInputService", "Input" },
	{ "AudioService", "AudioServer" },
	{ "PhysicsService", "PhysicsServer3D" },
	{ "TimeService", "Time" },
};

struct MethodAlias {
	const char *class_name;
	const char *name;
	const char *method;
};

inline constexpr MethodAlias method_aliases[] = {
	{ "Input", "GetVector", "get_vector" },
	{ "Input", "GetActionStrength", "get_action_strength" },
	{ "Input", "IsActionPressed", "is_action_pressed" },
	{ "Input", "IsActionJustPressed", "is_action_just_pressed" },
	{ "Input", "IsActionJustReleased", "is_action_just_released" },
	{ "Time", "GetTicksMsec", "get_ticks_msec" },
	{ "Tween", "Play", "play" },
	{ "Tween", "Pause", "pause" },
	{ "Tween", "Cancel", "kill" },
	{ "Tween", "IsRunning", "is_running" },
};

inline bool can_bridge_method(const StringName &p_name) {
	return p_name != "free" && p_name != "set_script" && p_name != "set" && p_name != "set_deferred" &&
			p_name != "call" && p_name != "callv" && p_name != "call_deferred" && p_name != "notification";
}

} // namespace VoidLuau
