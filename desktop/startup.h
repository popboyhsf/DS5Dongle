#pragma once
#include <windows.h>

enum class StartupRegistration { disabled, enabled, other };
LSTATUS read_startup_registration(StartupRegistration& state);
LSTATUS set_startup_registration(bool enabled);
