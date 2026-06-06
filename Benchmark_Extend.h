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

// Store transactions. read the active store's inventory as JSON
// ({"buy":[{i,name,price,count}...],"sell":[...]}, "" when not at a store); buy
// vStoreBoxes[index] / sell vItemBoxes[index] (StoreBox::Purchase handles scrap+item).
const char* hs_benchmark_store_read();
bool hs_benchmark_store_buy(int index);
bool hs_benchmark_store_sell(int index);

// --- Special-system actions (native paths not exposed to Lua) ---

// Fire a BEAM weapon: arm `weapon_slot` and sweep from room_a's center to room_b's center
// on ship `target_ship_id` (0=player, 1=enemy). Two-point swipe (beams report
// NumTargetsRequired()==2); room_b==room_a degenerates to a point. Returns false unless the
// slot is a powered beam. SAFE: builds a BeamWeapon Projectile, never a crew/drone.
bool hs_benchmark_fire_beam(int weapon_slot, int target_ship_id, int room_a, int room_b);

// Deploy the player's hacking drone at enemy system `target_system_id` and arm the hack.
// HackingDrone is a SpaceDrone (not a CrewDrone) -> outside the Rosetta teardown SIGBUS class;
// dedups the space.drones push by pointer-scan so the drone is never double-processed.
bool hs_benchmark_hack_system(int target_system_id);

// Send (command=1) / recall (command=2) ORGANIC player boarders to/from enemy room
// `target_room_id` via CompleteShip::InitiateTeleport. Refuses to send if only IsDrone()
// crew would go (crew-drone teardown is the SIGBUS class); organic crew free safely.
bool hs_benchmark_teleport_crew(int command, int target_room_id);

// Override the output directory (used by harness fixtures / tests). M2-reserved.
void hs_benchmark_set_observation_path(const char* path);
