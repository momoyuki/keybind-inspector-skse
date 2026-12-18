#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#ifdef GetObject
#undef GetObject
#endif

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace logger = SKSE::log;
using namespace std::literals;
