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

// Reserved (observation read-back). Implemented but NOT exposed to Lua.
std::string hs_benchmark_read_observation();

// M2 action channel: reads {getUserFolder()}ftl_agent_action.json and returns its
// contents, or "" if absent/unreadable. Uses a static buffer so the returned
// const char* stays valid for the SWIG Lua string typemap. Call at most ONCE per
// tick (the buffer is overwritten on each call).
const char* hs_benchmark_read_action();

// Dev hot-reload: if {getUserFolder()}ftl_bench_reload exists, delete it, read
// {getUserFolder()}ftl_bench_dev.lua, and execute it in the main Lua state via
// runLuaString. Lets the bridge logic be reloaded live without re-patching or
// relaunching (the in-.dat bridge is a thin bootstrap that calls this).
void hs_benchmark_reload_dev();

// --- Autonomy: programmatic game start/continue (so the harness can reset the
//     environment without a human clicking Continue / New Game) ---
void hs_benchmark_continue_game();   // click Continue (resume the saved run)
void hs_benchmark_new_game();        // click New Game (start the new-game flow)
void hs_benchmark_advance_menu();    // step the new-game flow (New Game->CONFIRM->Start)

// Return-to-menu primitives (experimental; the in-game menu command value is
// found empirically). open the pause menu, set its command, confirm the dialog.
void hs_benchmark_open_menu();
void hs_benchmark_set_menu_command(int cmd);
void hs_benchmark_confirm_menu();
int  hs_benchmark_menu_button_count();   // # of in-game menu buttons (for inspection)
const char* hs_benchmark_menu_button_text(int i);  // label of in-game menu button i
bool hs_benchmark_return_to_menu();      // open menu + select "Main Menu" by label

// --- M3 agent actions (ints only; object lookup done internally) ---

// Jump to connectedLocations[beacon_index] of the current StarMap location.
bool hs_benchmark_jump_to_beacon(int beacon_index);

// Execute choice [index] of the current location event (applies its consequences
// via WorldManager::UpdateLocation). Only acts when the choice box is open.
bool hs_benchmark_choose_event(int index);

// Arm player weapon `weapon_slot`, target room `target_room_id` on ship
// `target_ship_id` (0=player, 1=enemy), and fire. Single-point (laser/missile).
bool hs_benchmark_fire_weapon(int weapon_slot, int target_ship_id, int target_room_id);

// Leave the current sector from the exit beacon and travel to a random valid next
// sector (advances map.sector). Returns false unless: at the exit beacon, fuel>=1,
// NO active enemy (a combat-time transition SIGBUS-crashes the engine), and a valid
// neighboring sector choice exists. The game's StarMap::OnLoop hook commits it.
bool hs_benchmark_leave_sector();

// Override the output directory (used by harness fixtures / tests). M2-reserved.
void hs_benchmark_set_observation_path(const char* path);
