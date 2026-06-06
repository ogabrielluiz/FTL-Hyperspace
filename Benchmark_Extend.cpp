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

    // A multi-shot weapon needs NumTargetsRequired() aim points or it stays powered +
    // charged + fire_when_ready yet NEVER releases a shot (the "Burst Laser II ready but
    // won't fire" bug: it has 3 shots -> needs 3 points; one point is never enough). Fill
    // the point list to the required count, all on the chosen room (what clicking a single
    // room does for a burst weapon). The dev-script apply_fire_weapon does the same top-up
    // in Lua so the fix is live without a rebuild.
    Pointf center = targetShip->GetRoomCenter(target_room_id);
    int nReq = weapon->NumTargetsRequired();
    if (nReq < 1) nReq = 1;
    std::vector<Pointf> points;
    for (int i = 0; i < nReq; ++i) points.push_back(center);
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

// --- M3+ store transactions: read inventory + buy/sell at the active store ---

namespace {
    std::string json_escape(const std::string& s)
    {
        std::string o;
        o.reserve(s.size() + 2);
        for (char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; o += c; }
            else if (c == '\n' || c == '\r' || c == '\t') o += ' ';
            else o += c;
        }
        return o;
    }

    // The active store lives on the current location's event (set when you arrive at a
    // store beacon). CustomEvents.cpp uses world->baseLocationEvent->pStore for the same.
    Store* benchmark_active_store()
    {
        Global* g = Global::GetInstance();
        CApp* app = g ? g->GetCApp() : nullptr;
        if (!app || !app->world) return nullptr;
        LocationEvent* ev = app->world->baseLocationEvent;
        return ev ? ev->pStore : nullptr;
    }

    std::string serialize_boxes(std::vector<StoreBox*>& boxes)
    {
        std::string j = "[";
        for (size_t i = 0; i < boxes.size(); ++i) {
            StoreBox* b = boxes[i];
            if (!b) continue;
            std::string name;
            try { name = b->desc.title.GetText(); } catch (...) { name = ""; }
            if (j.size() > 1) j += ",";
            j += "{\"i\":" + std::to_string((int)i)
               + ",\"name\":\"" + json_escape(name) + "\""
               + ",\"price\":" + std::to_string(b->desc.cost)
               + ",\"count\":" + std::to_string(b->count) + "}";
        }
        j += "]";
        return j;
    }
}

// JSON: {"buy":[{i,name,price,count}...],"sell":[...]} or "" when not at a store.
const char* hs_benchmark_store_read()
{
    static std::string buf;          // static lifetime for the SWIG Lua string typemap
    buf.clear();
    Store* store = benchmark_active_store();
    if (!store) return buf.c_str();
    try {
        buf = "{\"buy\":" + serialize_boxes(store->vStoreBoxes)
            + ",\"sell\":" + serialize_boxes(store->vItemBoxes) + "}";
    } catch (...) { buf.clear(); }
    return buf.c_str();
}

// Buy the store box at `index` (from the "buy" list). StoreBox::Purchase is virtual, so the
// right subclass (WeaponStoreBox/SystemStoreBox/...) handles scrap deduction + adding the item.
bool hs_benchmark_store_buy(int index)
{
    Store* store = benchmark_active_store();
    if (!store) return false;
    if (index < 0 || index >= (int)store->vStoreBoxes.size()) return false;
    StoreBox* b = store->vStoreBoxes[index];
    if (!b || b->count == 0) return false;        // sold out / unavailable
    b->Purchase();
    return true;
}

// Sell the player item at `index` (from the "sell" list / vItemBoxes).
bool hs_benchmark_store_sell(int index)
{
    Store* store = benchmark_active_store();
    if (!store) return false;
    if (index < 0 || index >= (int)store->vItemBoxes.size()) return false;
    StoreBox* b = store->vItemBoxes[index];
    if (!b) return false;
    b->Purchase();
    return true;
}

// --- Special-system actions ---

// Fire a BEAM weapon: a swipe from room_a's center to room_b's center on the target ship.
// Mirrors hs_benchmark_fire_weapon but builds a TWO-point vector with DISTINCT endpoints (a
// beam's NumTargetsRequired()==2: SpaceManager::CreateBeam sweeps target1 -> target2),
// instead of one room center repeated. SAFE under Rosetta: WeaponControl::Fire ->
// SpaceManager::CreateBeam builds a BeamWeapon (a Projectile), never a CrewMember/CrewDrone.
bool hs_benchmark_fire_beam(int weapon_slot, int target_ship_id, int room_a, int room_b)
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

    // Refuse non-beams: a 2-point swipe at a 1-point laser leaves it charged but never
    // releasing. A beam reports 2 aim points.
    if (weapon->NumTargetsRequired() != 2) return false;

    WeaponControl& wc = app->gui->combatControl.weapControl;   // value members
    wc.SelectArmament((unsigned int)weapon_slot);

    // Two DISTINCT endpoints define the sweep. room_b == room_a degenerates to a zero-length
    // point (harmless, hits one room, no chaining) -- the agent should pick room_a != room_b.
    Pointf a = targetShip->GetRoomCenter(room_a);
    Pointf b = targetShip->GetRoomCenter(room_b);
    std::vector<Pointf> points;   // named lvalue: WeaponControl::Fire takes vector<Pointf>&
    points.push_back(a);
    points.push_back(b);

    wc.Fire(points, targetShip->iShipId, false);   // persistent 2-point target on armed weapon
    weapon->SetAutoFire(true);                      // per-weapon autofire flag
    wc.SetAutofiring(true, false);                  // GLOBAL autofire (AUTOFIRE button)
    return true;
}

// Deploy the player's hacking drone at an ENEMY system and arm the hack. Mirrors the engine's
// own deploy: set queued/current system to the chosen enemy system, point the drone at the
// enemy ship's targetable, and push &drone into space.drones so HackingSystem::OnLoop flies it
// in and lands the disruption. SpaceManager::drones is unwritable from Lua, which is why this
// lives in C++. HackingDrone is a by-value SpaceDrone member (NOT a CrewMember) -> OUTSIDE the
// Rosetta CrewDrone-teardown SIGBUS class. The only teardown hazard is a DUPLICATE space.drones
// pointer (a hacking drone can already be in the list with deployed==false via the store-buy
// path), so we dedup by POINTER-SCAN, not by the unreliable drone.deployed flag.
bool hs_benchmark_hack_system(int target_system_id)
{
    Global* g = Global::GetInstance();
    CApp* app = g->GetCApp();
    if (!app || !app->world) return false;

    ShipManager* player = g->GetShipManager(0);
    ShipManager* enemy  = g->GetShipManager(1);
    if (!player || !enemy) return false;
    if (player->bJumping || player->bDestroyed) return false;   // never mid-warp
    if (enemy->bDestroyed) return false;                        // nothing to hack

    HackingSystem* hs = player->hackingSystem;
    if (!hs) return false;                       // Kestrel hasn't bought Hacking
    if (!hs->Powered()) return false;            // needs >= 1 power bar
    if (hs->iLockCount != -1) return false;      // our own hacking is ion-locked/hacked

    // Resolve the enemy system -> its room. HasSystem guards a destroyed/absent system.
    if (!enemy->HasSystem(target_system_id)) return false;
    ShipSystem* targetSys = enemy->GetSystem(target_system_id);
    if (!targetSys) return false;
    int targetRoom = enemy->GetSystemRoom(target_system_id);
    if (targetRoom < 0) return false;

    // Bind the hack to the chosen enemy system. queuedSystem/currentSystem are what
    // HackingSystem::OnLoop (closed binary) reads to apply the disruption once the drone
    // arrives. We set the documented driving fields; OnLoop owns the actual pulse/effectTimer.
    hs->queuedSystem  = targetSys;
    hs->currentSystem = targetSys;
    hs->bCanHack      = true;
    hs->bHacking      = true;                    // system is hacking -> OnLoop flies the drone in
    hs->drone.prefRoom = targetRoom;             // bound int field; the enemy room the drone heads to
    hs->drone.arrived       = false;             // force OnLoop to re-run approach + land
    hs->drone.finishedSetup = false;

    // Deploy the drone the SAME way the engine dedups it: scan space.drones for THIS pointer
    // and push only if absent. The `deployed` flag is NOT a reliable dedup (a store-buy push
    // leaves it false), so a duplicate pointer would double-process on teardown.
    std::vector<SpaceDrone*>& sdrones = app->world->space.drones;
    bool alreadyQueued = false;
    for (SpaceDrone* d : sdrones) { if (d == &hs->drone) { alreadyQueued = true; break; } }
    hs->drone.SetMovementTarget(&enemy->_targetable);
    hs->drone.SetDeployed(true);
    if (!alreadyQueued) sdrones.push_back(&hs->drone);
    return true;
}

// Send (command=1) / recall (command=2) ORGANIC player boarders to/from a chosen ENEMY room,
// via the game's room-targeted primitive CompleteShip::InitiateTeleport (the same call the
// TeleportBox send/return buttons drive). In FTL-Hyperspace this is reimplemented by
// InfiniteTeleport.cpp: command==1 pulls non-intruders from the player teleporter room;
// command==2 pulls intruders FROM the named room ONLY, and targetRoom==-1 becomes a RANDOM
// enemy room -- so recall MUST target the room the boarders are actually in.
//
// ROSETTA GUARD: only ever sends NON-drone crew. An organic boarder dying aboard the enemy is
// freed via ~CrewMember -> ~CrewAnimation (race animation, uncorrupted vtable) -- proven safe.
// A CrewDrone's teardown hits the corrupt RepairAnimation vtable (~RepairDrone SIGBUS), so we
// pre-screen the send and refuse if only drones are in the room. iShipId is the OWNER ship
// (player crew is 0 even while boarding); currentShipId is where the crew physically is.
bool hs_benchmark_teleport_crew(int command, int target_room_id)
{
    Global* g = Global::GetInstance();
    CApp* app = g ? g->GetCApp() : nullptr;
    if (!app || !app->world) return false;

    CompleteShip* pShip = app->world->playerShip;
    if (!pShip || !pShip->shipManager) return false;
    ShipManager* player = pShip->shipManager;
    if (player->bJumping) return false;

    if (!player->HasSystem(9)) return false;
    if (!player->teleportSystem || !player->teleportSystem->Charged()) return false;

    CompleteShip* enemy = pShip->enemyShip;
    if (!enemy || !enemy->shipManager ||
        enemy->shipManager->bDestroyed || enemy->shipManager->bJumping) return false;

    if (command == 1) {
        // SEND: require >=1 ORGANIC, living, controllable, AT-HOME crew standing in the
        // player teleporter room (the exact set InitiateTeleport's command==1 will move).
        int teleRoom = player->GetSystemRoom(9);
        if (teleRoom < 0) return false;
        bool haveOrganic = false;
        for (CrewMember* c : player->vCrewList) {
            if (c && !c->bDead && c->iShipId == 0 && c->currentShipId == 0
                && c->iRoomId == teleRoom && !c->IsDrone() && !c->OutOfGame()) {
                haveOrganic = true; break;
            }
        }
        if (!haveOrganic) return false;                  // empty/drone-only tele room -> no-op
        pShip->InitiateTeleport(target_room_id, 1);      // -1 -> random enemy room (fine for send)
        return true;
    } else if (command == 2) {
        // RECALL: must name the enemy room our boarders are in. If caller passed -1, resolve it
        // by scanning for the first enemy room holding one of OUR boarders (iShipId==0 owner,
        // currentShipId==1 physically aboard enemy). Otherwise InitiateTeleport(-1,2) picks a
        // RANDOM room and recalls nobody.
        int recallRoom = target_room_id;
        if (recallRoom < 0) {
            for (CrewMember* c : player->vCrewList) {
                if (c && !c->bDead && c->iShipId == 0 && c->currentShipId == 1
                    && !c->IsDrone() && !c->OutOfGame()) { recallRoom = c->iRoomId; break; }
            }
            if (recallRoom < 0) return false;            // no boarders aboard -> nothing to recall
        }
        pShip->InitiateTeleport(recallRoom, 2);          // command==2 pulls intruders from THIS room
        return true;
    }
    return false;
}

void hs_benchmark_set_observation_path(const char* path)
{
    observation_directory = (path != nullptr) ? path : "";
}
