#include "Benchmark_Extend.h"
#include "Global.h"   // hs_log_file (Global.h:92); FileHelper::getUserFolder via FTLGame.h (Global.h:7)
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
    std::string observation_directory = "";

    std::string get_observation_dir()
    {
        if (!observation_directory.empty()) {
            return observation_directory;
        }
        return FileHelper::getUserFolder();   // returns path with trailing separator
    }

    const char* kObservationFile = "ftl_agent_observation.json";
    const char* kObservationTemp = "ftl_agent_observation.json.tmp";
}

bool hs_benchmark_write_observation(const char* json_str)
{
    if (json_str == nullptr) {
        return false;
    }
    std::string dir = get_observation_dir();
    std::string final_path = dir + kObservationFile;
    std::string temp_path = dir + kObservationTemp;

    try {
        {
            std::ofstream temp_file(temp_path, std::ios::binary);
            if (!temp_file.is_open()) {
                hs_log_file("[Benchmark] Failed to open temp file: %s\n", temp_path.c_str());
                return false;
            }
            temp_file << json_str;
            if (!temp_file) {
                hs_log_file("[Benchmark] Failed to write temp file: %s\n", temp_path.c_str());
                return false;
            }
        } // ofstream closed/flushed here before rename

#ifdef _WIN32
        if (!ReplaceFileA(final_path.c_str(), temp_path.c_str(), nullptr, 0, nullptr, nullptr)) {
            if (std::rename(temp_path.c_str(), final_path.c_str()) != 0) {
                hs_log_file("[Benchmark] Rename failed: %s -> %s\n", temp_path.c_str(), final_path.c_str());
                return false;
            }
        }
#else
        if (std::rename(temp_path.c_str(), final_path.c_str()) != 0) {
            hs_log_file("[Benchmark] Rename failed: %s -> %s\n", temp_path.c_str(), final_path.c_str());
            return false;
        }
#endif
        return true;
    } catch (const std::exception& e) {
        hs_log_file("[Benchmark] Exception in write_observation: %s\n", e.what());
        return false;
    }
}

std::string hs_benchmark_read_observation()
{
    std::string dir = get_observation_dir();
    std::string path = dir + kObservationFile;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return "";
    }
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

const char* hs_benchmark_read_action()
{
    static std::string buffer;          // static lifetime → valid for SWIG Lua string typemap
    buffer.clear();
    std::string path = get_observation_dir() + "ftl_agent_action.json";
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return buffer.c_str();          // "" — absent action file is normal, not an error
    }
    buffer.assign((std::istreambuf_iterator<char>(file)),
                  std::istreambuf_iterator<char>());
    return buffer.c_str();
}

void hs_benchmark_reload_dev()
{
    std::string dir = get_observation_dir();

    // Only reload when a marker file is present (cheap to check each tick).
    std::string marker = dir + "ftl_bench_reload";
    {
        std::ifstream mk(marker);
        if (!mk.is_open()) {
            return;
        }
    }
    std::remove(marker.c_str());

    std::string path = dir + "ftl_bench_dev.lua";
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        hs_log_file("[Benchmark] reload: dev script not found: %s\n", path.c_str());
        return;
    }
    std::string code((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    // runLuaString uses the C luaL_loadbufferx (bypasses the stripped Lua 'load').
    Global::GetInstance()->getLuaContext()->runLuaString(code);
}

// --- Autonomy: programmatic game start/continue ---

// Click a main-menu button via the game's own MouseClick handler (which goes
// through Hyperspace's hooks, e.g. hs_continue.sav). More robust than calling
// WorldManager::LoadGame directly, which skips the menu->game transition.
static bool click_menu_button(Button& btn)
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app) return false;
    MainMenu& menu = app->menu;
    if (!menu.bOpen) return false;
    Globals::Rect& hb = btn.hitbox;
    int cx = hb.x + hb.w / 2;
    int cy = hb.y + hb.h / 2;
    // FTL buttons activate on the hovered button, so set hover (MouseMove) first.
    menu.MouseMove(cx, cy);
    menu.MouseClick(cx, cy);
    return true;
}

void hs_benchmark_continue_game()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app) return;
    click_menu_button(app->menu.continueButton);   // resume hs_continue.sav
}

void hs_benchmark_new_game()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app) return;
    click_menu_button(app->menu.startButton);       // opens the new-game flow
}

// Advance the new-game menu flow by ONE step based on the current screen, clicking
// the "forward" button via its own window's MouseMove+MouseClick. Call repeatedly
// (over several ticks) until the run starts: New Game -> CONFIRM (overwrite warning)
// -> hangar Start. Idempotent-ish: clicking an already-handled screen is harmless.
void hs_benchmark_advance_menu()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app) return;
    MainMenu& menu = app->menu;
    if (!menu.bOpen) return;

    if (menu.confirmNewGame.bOpen) {
        Globals::Rect& hb = menu.confirmNewGame.yesButton.hitbox;   // CONFIRM
        int cx = hb.x + hb.w / 2, cy = hb.y + hb.h / 2;
        menu.confirmNewGame.MouseMove(cx, cy);
        menu.confirmNewGame.MouseClick(cx, cy);
    } else if (menu.shipBuilder.bOpen) {
        Globals::Rect& hb = menu.shipBuilder.startButton.hitbox;    // hangar Start
        int cx = hb.x + hb.w / 2, cy = hb.y + hb.h / 2;
        menu.shipBuilder.MouseMove(cx, cy);
        menu.shipBuilder.MouseClick(cx, cy);
    } else {
        click_menu_button(menu.startButton);                        // New Game
    }
}

// --- Return-to-menu primitives (experimental) ---

void hs_benchmark_open_menu()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return;
    app->gui->menuBox.Open();
}

void hs_benchmark_set_menu_command(int cmd)
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return;
    app->gui->menuBox.command = cmd;   // CommandGui::OnLoop dispatches this
}

void hs_benchmark_confirm_menu()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return;
    ConfirmWindow& cd = app->gui->menuBox.confirmDialog;
    if (!cd.bOpen) return;
    Globals::Rect& hb = cd.yesButton.hitbox;
    int cx = hb.x + hb.w / 2, cy = hb.y + hb.h / 2;
    cd.MouseMove(cx, cy);
    cd.MouseClick(cx, cy);
}

int hs_benchmark_menu_button_count()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return -1;
    return (int)app->gui->menuBox.buttons.size();
}

const char* hs_benchmark_menu_button_text(int i)
{
    static std::string buf;
    buf.clear();
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return buf.c_str();
    std::vector<TextButton*>& btns = app->gui->menuBox.buttons;
    if (i < 0 || i >= (int)btns.size() || !btns[i]) return buf.c_str();
    buf = btns[i]->label.GetText();
    return buf.c_str();
}

// Robust return-to-menu: open the in-game menu, find the "Main Menu" button by its
// label (case-insensitive), and set its command value (which CommandGui::OnLoop then
// dispatches). A confirm dialog follows — call benchmark_confirm_menu() after.
bool hs_benchmark_return_to_menu()
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return false;
    MenuScreen& m = app->gui->menuBox;
    if (!m.bOpen) m.Open();
    std::vector<TextButton*>& btns = m.buttons;
    for (int i = 0; i < (int)btns.size() && i < (int)m.commands.size(); ++i) {
        if (!btns[i]) continue;
        std::string t = btns[i]->label.GetText();
        for (char& c : t) { if (c >= 'A' && c <= 'Z') c += 32; }  // lowercase
        if (t.find("main menu") != std::string::npos) {
            m.command = m.commands[i];
            return true;
        }
    }
    return false;
}

// --- M3 agent actions ---

bool hs_benchmark_jump_to_beacon(int beacon_index)
{
    Global* g = Global::GetInstance();
    CApp* app = g->GetCApp();
    if (!app || !app->world || !app->gui) return false;
    StarMap& starMap = app->world->starMap;          // value member
    Location* cur = starMap.currentLoc;
    if (!cur) return false;
    std::vector<Location*>& connected = cur->connectedLocations;
    if (beacon_index < 0 || beacon_index >= (int)connected.size()) return false;
    Location* target = connected[beacon_index];
    if (!target) return false;

    // Require fuel (the agent sees fuel_count in the observation).
    ShipManager* player = g->GetShipManager(0);
    if (player && player->fuel_count <= 0) return false;

    // Trigger a REAL jump the way the game does (CustomEvents.cpp:6881 precedent):
    // TravelToLocation alone only moves the cursor; setting potentialLoc +
    // readyToTravel lets the normal StarMap::OnLoop run the full warp / arrival /
    // event / fuel sequence while the bridge is unpaused for advance_frames.
    starMap.potentialLoc = target;
    starMap.readyToTravel = true;
    starMap.outOfFuel = false;
    app->gui->waitLocation = false;
    return true;
}

bool hs_benchmark_choose_event(int index)
{
    CApp* app = Global::GetInstance()->GetCApp();
    if (!app || !app->gui) return false;
    if (!app->gui->choiceBoxOpen) return false;       // only act with the choice box open
    if (index < 0 || index > 8) return false;          // number keys 1..9

    // Use the game's NATIVE choice-commit path: pressing the choice's number key.
    // baseLocationEvent is unreliable (it can differ from the live choiceBox event);
    // ChoiceBox::KeyDown validates requirements and applies the consequence exactly
    // as a player keypress would. SDLK_1 + index selects choice `index`.
    return app->gui->choiceBox.KeyDown((SDLKey)((int)SDLKey::SDLK_1 + index));
}

bool hs_benchmark_fire_weapon(int weapon_slot, int target_ship_id, int target_room_id)
{
    Global* g = Global::GetInstance();
    CApp* app = g->GetCApp();
    if (!app || !app->gui) return false;

    ShipManager* targetShip = g->GetShipManager(target_ship_id);
    ShipManager* playerShip = g->GetShipManager(0);
    if (!targetShip || !playerShip) return false;

    std::vector<ProjectileFactory*> weapons = playerShip->GetWeaponList();
    if (weapon_slot < 0 || weapon_slot >= (int)weapons.size()) return false;
    ProjectileFactory* weapon = weapons[weapon_slot];
    if (!weapon || !weapon->powered) return false;     // skip unpowered

    // Go through WeaponControl::Fire (high-level): it sets the PERSISTENT target
    // (targets vector + targetId) so autofire keeps re-hitting the room — using the
    // lower-level ProjectileFactory::Fire fired at no persistent target and missed.
    WeaponControl& wc = app->gui->combatControl.weapControl;   // value members
    wc.SelectArmament((unsigned int)weapon_slot);

    Pointf center = targetShip->GetRoomCenter(target_room_id);
    std::vector<Pointf> points;
    points.push_back(center);
    wc.Fire(points, targetShip->iShipId, false);       // sets persistent target on the armed weapon
    weapon->SetAutoFire(true);                          // per-weapon autofire flag
    // GLOBAL autofire ON. Without it a powered+charged+targeted weapon just SITS there
    // (fire_when_ready stays set but it never releases the shot) -- the "burst laser fully
    // charged but not firing" bug. SetAutofiring is what the AUTOFIRE button does: every
    // armed weapon fires the moment it's charged, and re-fires each cooldown.
    wc.SetAutofiring(true, false);
    return true;
}

bool hs_benchmark_leave_sector()
{
    Global* g = Global::GetInstance();
    CApp* app = g->GetCApp();
    if (!app || !app->world) return false;
    StarMap& sm = app->world->starMap;                 // value member

    // Must be standing on the sector EXIT beacon (the "Long-Range Beacon").
    if (!sm.currentLoc || !sm.currentLoc->beacon) return false;
    if (!sm.currentSector) return false;

    // The exit jump costs fuel, exactly like the game's endButton.
    ShipManager* player = g->GetShipManager(0);
    if (!player || player->fuel_count < 1) return false;

    // REFUSE during active combat. Driving the sector transition while a live enemy
    // ship is present at the exit beacon SIGBUS-crashes the engine (observed at a
    // PIRATE_BRIBER finish beacon). The agent must clear/kill the enemy first.
    ShipManager* enemy = g->GetShipManager(1);
    if (enemy && !enemy->bDestroyed) return false;

    // GetRandomSectorChoice can return -1 (no choice); NeighboringSector validates it
    // is a real neighbour so the OnLoop commit (SelectNewSector) never indexes garbage.
    int choice = sm.GetRandomSectorChoice();
    if (choice < 0 || !sm.NeighboringSector(choice)) return false;

    // Open the sector-choice map and set the choice. The game's StarMap::OnLoop hook
    // (CustomMap.cpp) commits it next frame: SelectNewSector + AdvanceWorldLevel +
    // readyToTravel -> travel to the new sector.
    sm.bOpen = true;
    sm.bChoosingNewSector = true;
    sm.finalSectorChoice = choice;
    return true;
}

void hs_benchmark_set_observation_path(const char* path)
{
    observation_directory = (path != nullptr) ? path : "";
}
