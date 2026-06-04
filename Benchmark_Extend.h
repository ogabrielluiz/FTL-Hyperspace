#pragma once
#include <string>

// ftl_bench transport binding (Milestone 1).
//
// Free functions exposed to Lua via lua/modules/hyperspace.i (the codebase
// exposes free functions like random32()/srandom32(), so we match that style
// rather than static struct methods — that is what makes the Lua call appear
// as a top-level Hyperspace.write_json_observation(...) ).
//
// The Lua sandbox disables io/os, so this C++ binding is the only way for the
// in-game bridge to reach disk.

// Atomically write a JSON observation string to disk.
// Path: {getUserFolder()}ftl_agent_observation.json
//   FileHelper::getUserFolder() returns a path WITH a trailing separator, so the
//   filename is concatenated directly (matches SaveFile.cpp usage).
// Uses temp-file-then-rename for consistency. Returns true on success, false on
// write error (errors logged via the C++ hs_log_file).
bool hs_benchmark_write_observation(const char* json_str);

// Reserved for M2 (action read channel). Implemented but NOT yet exposed to Lua.
std::string hs_benchmark_read_observation();

// Override the output directory (used by harness fixtures / tests). M2-reserved.
void hs_benchmark_set_observation_path(const char* path);
