// Archipelago for the New Super Mario Bros. U recompilation.
// The port calls in through linker wraps (patch/build_game.py) and hooked game functions (hooks_archipelago.txt).
// Game addresses are the USA 1.3.0 ones; GC and GD turn them into this disc's.
#include "courses.h"
#include "guest_addr.h"
#include "imgui.h"
#include "json.h"
#include "ppc.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <mutex>
#include <set>
#include <thread>

// The port's runtime, as its own headers declare it.
void log_msg(const char *format, ...);
uint32_t guest_call(Cpu *c, uint32_t function, std::initializer_list<uint32_t> args = {});
namespace input {
enum : uint32_t { A = 0x8000, B = 0x4000, X = 0x2000, Y = 0x1000, Left = 0x800, Right = 0x400, Up = 0x200, Down = 0x100,
                  ZL = 0x80, ZR = 0x40 };
struct PadState {
    uint32_t buttons = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0;
    bool touch = false;
    float tx = 0, ty = 0;
};
void release_keys();
} // namespace input
namespace mem {
uint32_t host_alloc(uint32_t size, uint32_t align);
}
namespace mods::scene {
Cpu *cpu();
bool open_course_select(std::string &error);
} // namespace mods::scene
namespace map_menu { // the map's start menu
struct ButtonProbe {
    int index;
    bool selected, rect;
    float x0, y0, x1, y1;
    char name[48];
};
struct MenuProbe {
    bool open;
    int cursor, count;
    ButtonProbe buttons[16];
};
void probe(MenuProbe &out);
} // namespace map_menu
#define LOG log_msg

namespace ap {
namespace {
namespace fs = std::filesystem;

constexpr const char *game_name = "New Super Mario Bros. U";

// Ids, shared with worlds/nsmbu. A course location is base + (campaign * 82 + index in courses) * 8 + kind.
constexpr int64_t base_id = 4'300'000;
constexpr int stride = 8, course_count = int(std::size(courses)), final_battle = 72;
enum Kind { Clear, SecretExit, StarCoin, Checkpoint = 5, Flagpole }; // StarCoin + 0..2
constexpr int64_t world_coins = base_id + 2000;  // + campaign * 10 + world
constexpr int64_t challenge = base_id + 3000;    // + challenge * 3 + medal
constexpr int64_t boost_rush = base_id + 4000;   // + pack
constexpr int64_t coin_battle = base_id + 4100;  // + battles played
constexpr int64_t item_world = base_id + 5000;   // + world; + 20 for Luigi's own
constexpr int64_t item_power = base_id + 5100;   // + Power
constexpr int64_t item_progressive = base_id + 5120;
constexpr int64_t item_star_coin = base_id + 5200;
constexpr int64_t item_mode = base_id + 5300;    // + Mode
constexpr int64_t item_filler = base_id + 5400;  // + Filler
constexpr int64_t item_trap = base_id + 5500;    // + Trap
enum Power { Mushroom, Fire, Ice, Acorn, Propeller, Penguin, Mini, Star, PAcorn, PowerCount };
enum Mode { Challenges, BoostRush, CoinBattle };
enum Filler { OneUp, ThreeUp, MoreTime, Coins50, ReserveMushroom, ReserveFire, ReserveIce, ReserveAcorn, ReserveStar };
enum Trap { TimerTrap, PowerDownTrap, ReverseTrap, NoDashTrap };
constexpr const char *power_names[] = {"Super Mushroom", "Fire Flower", "Ice Flower", "Super Acorn", "Propeller Mushroom",
                                       "Penguin Suit", "Mini Mushroom", "Super Star", "P-Acorn"};
constexpr const char *mode_names[] = {"Challenges", "Boost Rush", "Coin Battle"};

enum class State { Off, Connecting, On };

using Colour = ImU32;
struct Segment {
    std::string text;
    Colour colour;
};
struct Line {
    std::vector<Segment> segments;
    uint64_t at;
};
constexpr Colour white = IM_COL32(235, 235, 240, 255), gold = IM_COL32(250, 210, 80, 255),
                 magenta = IM_COL32(238, 90, 238, 255), prog = IM_COL32(185, 163, 245, 255),
                 useful = IM_COL32(125, 155, 240, 255), trap_red = IM_COL32(250, 128, 114, 255),
                 cyan = IM_COL32(0, 225, 225, 255), green = IM_COL32(60, 240, 140, 255),
                 red = IM_COL32(255, 100, 100, 255), grey = IM_COL32(165, 165, 180, 255), dim = IM_COL32(95, 95, 110, 255);

// ---- shared state: `mu` guards everything in this block ----
std::mutex mu;
std::deque<Line> lines;
std::string server = "archipelago.gg:38281", slot_name, password;
std::string seed;
int my_slot = -1;
std::map<int, std::string> player_names, player_games;
std::map<std::string, std::map<int64_t, std::string>> item_names, location_names;
std::set<int64_t> slot_locations, server_checked;
// kept in the save folder, so a run works the same while the server is away:
std::map<std::string, int> options; // the world's slot data
std::vector<int64_t> items;         // in the server's order
size_t applied = 0;                 // items whose one-time effect was queued
std::deque<int64_t> effects;        // one-time effects still to happen
std::set<int64_t> local_checks;
bool unsent_checks = false, have_slot = false, goal_done = false;
bool show_tracker = false;
std::string dialog_note;            // why connecting did not work, for the connect window

std::atomic<State> state{State::Off};
std::atomic<bool> stopping{false}, typing{false}, death_pending{false};
std::atomic<uint64_t> link_kill_until{0}, reverse_until{0}, no_dash_until{0};
std::atomic<int> current_course{-1}, map_world{0}; // index in courses; the world the map shows, 0 elsewhere
std::atomic<int> world_step{0};                    // ZL or ZR was pressed on the map
std::atomic<int> campaign{-1};                     // of the open save file: 0 Mario, 1 Luigi, -1 none
bool run_active = false;                           // this process plays a run; set once at startup
fs::path run_dir;                                  // this run's save folder
std::string run_key;                               // which seed and slot it belongs to
std::thread worker;
std::mutex send_lock;
HINTERNET socket_handle = nullptr;

uint64_t ticks() { return GetTickCount64(); }
std::wstring widen(const std::string &s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
std::string narrow(const std::wstring &w) {
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
std::wstring get_env(const wchar_t *name) {
    std::wstring value(32768, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), DWORD(value.size())));
    return value;
}
std::string take_env(const wchar_t *name) {
    const std::wstring value = get_env(name);
    SetEnvironmentVariableW(name, nullptr);
    return narrow(value);
}
// The port's own folder: <data>/bin/nsmbu.exe keeps its settings in <data>/nsmbu.
const fs::path &data_dir() {
    static const fs::path dir = [] {
        if (const std::wstring user = get_env(L"NSMBU_USER_DIR"); !user.empty()) return fs::path(user);
        std::wstring exe(32768, L'\0');
        exe.resize(GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size())));
        return fs::path(exe).parent_path().parent_path() / "nsmbu";
    }();
    return dir;
}

void add_line(const std::vector<Segment> &segments) { // mu held
    lines.push_back({{}, ticks()});
    for (const Segment &segment : segments)
        for (size_t at = 0; at <= segment.text.size();) { // the server's help has line breaks
            const size_t end = std::min(segment.text.find('\n', at), segment.text.size());
            if (at) lines.push_back({{}, ticks()});
            lines.back().segments.push_back({segment.text.substr(at, end - at), segment.colour});
            at = end + 1;
        }
    while (lines.size() > 200) lines.pop_front();
}
void add_text(const std::string &text, Colour colour) { // mu held
    LOG("[archipelago] %s", text.c_str());
    add_line({{text, colour}});
}
void notify(const std::string &text, Colour colour) {
    std::lock_guard lk(mu);
    add_text(text, colour);
}

fs::path ini_path() { return data_dir() / "archipelago.ini"; }
void load_ini() { // the server and slot; the password is never written to disk
    std::ifstream f(ini_path());
    for (std::string l; std::getline(f, l);) {
        if (l.starts_with("server=")) server = l.substr(7);
        else if (l.starts_with("slot=")) slot_name = l.substr(5);
    }
}
void save_ini() { // mu held
    std::ofstream(ini_path(), std::ios::trunc)
        << "server=" << server << "\nslot=" << slot_name << "\n";
}

// mu held for both
void load_run() {
    std::ifstream f(run_dir / "run.txt");
    std::string key;
    int64_t n;
    while (f >> key >> n) {
        if (key.starts_with("option.")) options[key.substr(7)] = int(n), have_slot = true;
        else if (key == "applied") applied = size_t(n);
        else if (key == "goal_done") goal_done = n != 0;
        else if (key == "item") items.push_back(n);
        else if (key == "effect") effects.push_back(n);
        else if (key == "check") local_checks.insert(n);
    }
}
void save_run() {
    if (run_dir.empty() || !have_slot) return;
    const auto pending = run_dir / "run.txt.new";
    std::ofstream f(pending, std::ios::trunc);
    for (const auto &[name, value] : options) f << "option." << name << " " << value << "\n";
    f << "applied " << applied << "\ngoal_done " << goal_done << "\n";
    for (int64_t id : items) f << "item " << id << "\n";
    for (int64_t id : effects) f << "effect " << id << "\n";
    for (int64_t id : local_checks) f << "check " << id << "\n";
    f.close();
    std::error_code ec;
    if (f) fs::rename(pending, run_dir / "run.txt", ec);
    if (!f || ec) LOG("[archipelago] could not save %s", (run_dir / "run.txt").string().c_str());
}

// mu held for all of these
bool have(int64_t id) { return std::find(items.begin(), items.end(), id) != items.end(); }
int count(int64_t id) { return int(std::count(items.begin(), items.end(), id)); }
bool playing_campaign(int c) { return options["games"] >= 2 || options["games"] == c; }
int64_t world_item(int c, int world) { return item_world + world + (c == 1 && options["games"] == 3 ? 20 : 0); }
bool world_open(int c, int world) { // 1..9
    if (world <= 1 || !playing_campaign(c)) return true;
    return have(world_item(c, world)) && (world != 8 || count(item_star_coin) >= options["castle_coins"]);
}
bool have_power(int power) {
    const int kind = options["power_ups"];
    return kind == 0 || (kind == 1 ? have(item_power + power) : count(item_progressive) > power);
}
bool mode_open(int mode) {
    static const char *const names[] = {"challenges", "boost_rush", "coin_battles"};
    return !options[names[mode]] || have(item_mode + mode);
}
int64_t course_location(int c, int index, int kind) { return base_id + (c * course_count + index) * stride + kind; }

// ---- server ----
void send(const std::string &json) {
    std::lock_guard lk(send_lock);
    if (socket_handle)
        WinHttpWebSocketSend(socket_handle, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                             const_cast<char *>(json.data()), DWORD(json.size()));
}

void send_checks() {
    std::string ids;
    bool won;
    {
        std::lock_guard lk(mu);
        for (int64_t id : local_checks)
            if (slot_locations.count(id) && !server_checked.count(id))
                ids += (ids.empty() ? "" : ",") + std::to_string(id);
        won = goal_done;
    }
    if (state != State::On) return;
    if (!ids.empty()) send("[{\"cmd\":\"LocationChecks\",\"locations\":[" + ids + "]}]");
    if (won) send("[{\"cmd\":\"StatusUpdate\",\"status\":30}]");
}

double unix_time() {
    using namespace std::chrono;
    return double(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count()) / 1000.0;
}

std::string lookup(std::map<std::string, std::map<int64_t, std::string>> &table, int player, int64_t id) {
    auto &names = table[player_games[player]];
    auto it = names.find(id);
    return it == names.end() ? "#" + std::to_string(id) : it->second;
}

void on_print(const Json &m) { // mu held
    std::vector<Segment> out;
    for (const Json &part : m["data"].a) {
        const std::string &type = part["type"].s, &text = part["text"].s;
        const int owner = int(part["player"].i());
        if (type == "player_id") {
            const int id = std::atoi(text.c_str());
            out.push_back({player_names.count(id) ? player_names[id] : "Player " + text, id == my_slot ? magenta : gold});
        } else if (type == "item_id") {
            const int flags = int(part["flags"].i());
            out.push_back({lookup(item_names, owner, std::atoll(text.c_str())),
                           flags & 1 ? prog : flags & 2 ? useful : flags & 4 ? trap_red : cyan});
        } else if (type == "location_id") {
            out.push_back({lookup(location_names, owner, std::atoll(text.c_str())), green});
        } else {
            out.push_back({text, white});
        }
    }
    if (!out.empty()) add_line(out);
}

std::string key_for(const std::string &seed_name, const std::string &slot) {
    // FNV-1a of the exact slot name: two names must not share a folder once unsafe characters are dropped
    uint32_t hash = 2166136261u;
    for (unsigned char c : slot) hash = (hash ^ c) * 16777619u;
    std::string key;
    for (char c : seed_name + "_" + slot)
        if (std::isalnum((unsigned char)c) || c == '_' || c == '-') key += c;
    char suffix[16];
    std::snprintf(suffix, sizeof suffix, "_%08x", hash);
    return key.substr(0, 64) + suffix;
}

// The game reads its save once at startup, so a run starts in a new process with its own save folder.
void relaunch(const std::string &key, const std::string &pass) {
    const auto folder = data_dir() / "archipelago" / key;
    std::error_code ec;
    fs::create_directories(folder, ec);
    SetEnvironmentVariableW(L"NSMBU_SAVE_DIR", folder.c_str());
    SetEnvironmentVariableW(L"NSMBU_AP_RUN", widen(key).c_str());
    SetEnvironmentVariableW(L"NSMBU_AP_PASSWORD", pass.empty() ? nullptr : widen(pass).c_str());
    SetEnvironmentVariableW(L"NSMBU_AP_WAIT", std::to_wstring(GetCurrentProcessId()).c_str());
    wchar_t exe[32768];
    GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
    std::wstring command = GetCommandLineW();
    STARTUPINFOW info{sizeof info};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &process)) {
        notify("Could not restart the game for this run (error " + std::to_string(GetLastError()) + ").", red);
        return;
    }
    std::fflush(stderr);
    std::_Exit(0);
}

void handle(const Json &m) {
    const std::string &cmd = m["cmd"].s;
    if (cmd == "RoomInfo") {
        {
            std::lock_guard lk(mu);
            seed = m["seed_name"].s;
        }
        std::string games;
        for (const Json &g : m["games"].a) games += (games.empty() ? "" : ",") + quote(g.s);
        send("[{\"cmd\":\"GetDataPackage\",\"games\":[" + games + "]}]");
        return;
    }
    std::unique_lock lk(mu);
    if (cmd == "DataPackage") {
        for (const auto &[game, data] : m["data"]["games"].o) {
            for (const auto &[name, id] : data["item_name_to_id"].o) item_names[game][id.i()] = name;
            for (const auto &[name, id] : data["location_name_to_id"].o) location_names[game][id.i()] = name;
        }
        const std::string packet = "[{\"cmd\":\"Connect\",\"game\":" + quote(game_name) + ",\"name\":" + quote(slot_name) +
            ",\"password\":" + quote(password) + ",\"uuid\":\"nsmbu-recompiled\",\"version\":{\"major\":0,\"minor\":6,"
            "\"build\":0,\"class\":\"Version\"},\"items_handling\":7,\"tags\":[],\"slot_data\":true}]";
        lk.unlock();
        send(packet);
    } else if (cmd == "Connected") {
        const std::string key = key_for(seed, slot_name);
        if (!run_active || key != run_key) {
            const std::string pass = password;
            lk.unlock();
            relaunch(key, pass);
            stopping = true;
            return;
        }
        my_slot = int(m["slot"].i());
        for (const Json &p : m["players"].a) player_names[int(p["slot"].i())] = p["alias"].s;
        for (const auto &[k, info] : m["slot_info"].o) player_games[std::atoi(k.c_str())] = info["game"].s;
        slot_locations.clear(), server_checked.clear();
        for (const Json &id : m["checked_locations"].a) slot_locations.insert(id.i()), server_checked.insert(id.i());
        for (const Json &id : m["missing_locations"].a) slot_locations.insert(id.i());
        for (const auto &[name, value] : m["slot_data"].o) options[name] = int(value.i());
        have_slot = true;
        save_run();
        state = State::On;
        add_text("Connected as " + slot_name + ". Press T to chat, F7 for the tracker.", green);
        const bool link = options["death_link"] != 0;
        if (link) add_text("DeathLink is on.", trap_red);
        lk.unlock();
        if (link) send("[{\"cmd\":\"ConnectUpdate\",\"tags\":[\"DeathLink\"]}]");
        send_checks();
    } else if (cmd == "ConnectionRefused") {
        static const std::map<std::string, std::string> reasons = {
            {"InvalidSlot", "No slot has that name."}, {"InvalidGame", "That slot plays another game."},
            {"InvalidPassword", "Wrong password."}};
        dialog_note.clear();
        for (const Json &e : m["errors"].a) {
            const auto reason = reasons.find(e.s);
            dialog_note += (dialog_note.empty() ? "" : " ") + (reason == reasons.end() ? e.s : reason->second);
        }
        add_text(dialog_note, red);
        stopping = true;
    } else if (cmd == "ReceivedItems") {
        size_t index = size_t(m["index"].i());
        if (index == 0) items.clear();
        if (index > items.size()) { // missed some: ask for the whole list
            lk.unlock();
            send("[{\"cmd\":\"Sync\"}]");
            return;
        }
        for (const Json &it : m["items"].a) {
            if (index++ < items.size()) continue;
            const int64_t id = it["item"].i();
            items.push_back(id);
            if (items.size() <= applied) continue; // its effect was queued in an earlier session
            applied = items.size();
            if (id >= item_filler) effects.push_back(id);
        }
        save_run();
    } else if (cmd == "RoomUpdate") {
        for (const Json &id : m["checked_locations"].a) server_checked.insert(id.i());
        for (const Json &p : m["players"].a) player_names[int(p["slot"].i())] = p["alias"].s;
    } else if (cmd == "PrintJSON") {
        on_print(m);
    } else if (cmd == "Bounced") {
        bool death = false;
        for (const Json &tag : m["tags"].a) death |= tag.s == "DeathLink";
        const Json &d = m["data"];
        if (!death || !options["death_link"] || d["source"].s == slot_name) return;
        death_pending = true;
        add_text("DeathLink: " + (d["cause"].s.empty() ? d["source"].s + " died." : d["cause"].s), trap_red);
    }
}

bool open_socket(const std::string &host, int port, bool tls, HINTERNET &session, HINTERNET &conn, HINTERNET &ws,
                 std::string &why) {
    session = WinHttpOpen(L"NSMBU-Archipelago/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                          WINHTTP_NO_PROXY_BYPASS, 0);
    if (session) WinHttpSetTimeouts(session, 5000, 5000, 5000, 0); // the server can be quiet for long
    conn = session ? WinHttpConnect(session, widen(host).c_str(), INTERNET_PORT(port), 0) : nullptr;
    HINTERNET req = conn ? WinHttpOpenRequest(conn, L"GET", L"/", nullptr, WINHTTP_NO_REFERER,
                                              WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    bool ok = req && WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
              WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
              WinHttpReceiveResponse(req, nullptr);
    if (ok) {
        DWORD code = 0, size = sizeof code;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &code, &size, WINHTTP_NO_HEADER_INDEX);
        ok = code == 101;
    }
    ws = ok ? WinHttpWebSocketCompleteUpgrade(req, 0) : nullptr;
    if (!ws) why = "error " + std::to_string(GetLastError());
    if (req) WinHttpCloseHandle(req);
    if (ws) return true;
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    conn = session = nullptr;
    return false;
}

void run_once(const std::string &host, int port, int scheme) {
    HINTERNET session = nullptr, conn = nullptr, ws = nullptr;
    std::string why;
    // no scheme given: wss first (archipelago.gg), then ws (a local server)
    if (!(scheme != 0 && open_socket(host, port, true, session, conn, ws, why)) &&
        !(scheme != 1 && !stopping && open_socket(host, port, false, session, conn, ws, why))) {
        std::lock_guard lk(mu);
        dialog_note = "Could not reach " + host + ":" + std::to_string(port) + ".";
        add_text(dialog_note + " (" + why + ")", red);
        return;
    }
    {
        std::lock_guard lk(send_lock);
        socket_handle = ws;
    }
    std::string message;
    std::vector<char> buffer(1 << 16);
    while (!stopping) {
        DWORD got = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
        if (WinHttpWebSocketReceive(ws, buffer.data(), DWORD(buffer.size()), &got, &type) != NO_ERROR ||
            type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
        message.append(buffer.data(), got);
        if (type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) continue;
        Json packets;
        const char *p = message.c_str();
        if (parse(p, packets)) for (const Json &m : packets.a) handle(m);
        else LOG("archipelago: unreadable message (%zu bytes)", message.size());
        message.clear();
    }
    {
        std::lock_guard lk(send_lock);
        socket_handle = nullptr;
    }
    WinHttpWebSocketClose(ws, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
    WinHttpCloseHandle(ws);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
}

void work(std::string host, int port, int scheme) {
    for (int delay = 5; !stopping; delay = std::min(delay * 2, 60)) {
        state = State::Connecting;
        const uint64_t began = ticks();
        run_once(host, port, scheme);
        const bool was_on = state == State::On;
        state = State::Off;
        if (was_on || stopping) notify("Disconnected.", grey);
        if (!run_active) break; // the first connection: the player is at the window and can try again
        if (ticks() - began > 60'000) delay = 5;
        if (!stopping) notify("Checks are kept. Trying again in " + std::to_string(delay) + " seconds.", grey);
        for (int i = 0; i < delay * 10 && !stopping; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void stop() {
    stopping = true;
    std::lock_guard lk(send_lock); // wakes the receive
    if (socket_handle) WinHttpWebSocketShutdown(socket_handle, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
}

void connect() {
    stop();
    if (worker.joinable()) worker.join();
    std::string host;
    {
        std::lock_guard lk(mu);
        host = server;
        save_ini();
        add_text("Connecting to " + server + "...", grey);
    }
    int scheme = -1;
    if (host.starts_with("wss://")) scheme = 1, host = host.substr(6);
    else if (host.starts_with("ws://")) scheme = 0, host = host.substr(5);
    int port = 38281;
    if (const size_t colon = host.rfind(':'); colon != std::string::npos)
        port = std::atoi(host.c_str() + colon + 1), host.resize(colon);
    stopping = false;
    state = State::Connecting;
    worker = std::thread(work, host, port, scheme);
}

// ---- the running game ----
uint32_t mario_game() { return ld32(GD(0x101E7D7C)); } // the open file: flags, coins, place on the map
uint32_t field_game() { // players, lives, game mode
    const uint32_t p = ld32(GD(0x101D1604));
    return p ? p + 0x10 : 0;
}
uint32_t course_task() { return ld32(GD(0x101D15F0)); }
bool on_map() { return ld32(GD(0x101CC96C)) != 0; }
enum : uint32_t { Life = 4, CoinCount = 0x134, Stars = 0x13D, GameMode = 0x15C, Players = 0x14, PlayerSize = 0x48 };
bool in_story() { return campaign >= 0 && mario_game() && field_game() && ld32(field_game() + GameMode) == 0; }

int course_index() { // the course being played, or -1
    const uint32_t info = ld32(GD(0x101D18EC));
    if (!course_task() || !ld32(GD(0x101D1598)) || !info) return -1;
    for (int i = 0; i < course_count; ++i)
        if (courses[i].world == ld8(info + 0x10) && courses[i].course == ld8(info + 0x11)) return i;
    return -1;
}

uint32_t player_body() { // the first player, once the course is ready; 0 before that and between areas
    const uint32_t manager = ld32(GD(0x101E6994)), actor = manager ? ld32(manager + 0x20) : 0;
    return actor && ld32(actor + 0x275C) ? actor : 0;
}

void check(int64_t id) { unsent_checks |= local_checks.insert(id).second; } // mu held; saved and sent by scan

void scan_story(int c) { // mu held
    const uint32_t game = mario_game();
    for (int i = 0; i < course_count; ++i) {
        const uint8_t flags = ld8(game + 0x31C + courses[i].flag), coins = ld8(game + 0x38 + uint32_t(i) / 2) >> (i & 1 ? 4 : 0);
        if (flags & 0x40) check(course_location(c, i, Clear));
        if (flags & 0x80) check(course_location(c, i, SecretExit));
        for (int n = 0; n < 3; ++n)
            if (coins >> n & 1) check(course_location(c, i, StarCoin + n));
    }
    if (const int course = current_course; course >= 0 && player_body()) {
        const uint32_t data = course_task() + 0x124;
        for (int n = 0; n < 3; ++n) // who collected it
            if (ld8(data + Stars + uint32_t(n)) != 0xFF) check(course_location(c, course, StarCoin + n));
        for (uint32_t d : {data, field_game()}) // where a lost life starts again: the flag's number, world, course
            if (int32_t(ld32(d)) >= 0 && ld8(d + 4) == courses[course].world && ld8(d + 5) == courses[course].course)
                check(course_location(c, course, Checkpoint));
    }
    bool full[9];
    std::fill(std::begin(full), std::end(full), true);
    for (int i = 0; i < course_count; ++i)
        for (int n = 0; n < 3; ++n) full[courses[i].world] &= local_checks.count(course_location(c, i, StarCoin + n)) != 0;
    for (int w = 0; w < 9; ++w)
        if (full[w]) check(world_coins + c * 10 + w + 1);
}

void scan_modes() { // mu held. These records are in the save file, whichever file is open.
    const uint32_t manager = ld32(GD(0x101E7DA4)), save = manager ? ld32(manager + 0x24) : 0;
    if (!save) return;
    for (int i = 0; options["challenges"] && i < 80; ++i) { // 0 closed, 1 new, 2 seen, then the best medal
        const uint32_t at = save + 0x1848 + uint32_t(i) * 0x6C;
        if (have(item_mode + Challenges) && !ld8(at)) st8(at, 1); // the game opens them one after another
        for (int medal = 0; medal < ld8(at) - 2 && medal < 3; ++medal) check(challenge + i * 3 + medal);
    }
    for (uint32_t i = 0; options["boost_rush"] && i < 8; ++i) {
        if (ld32(save + 0x4E50 + i * 4)) check(boost_rush + i);
        if (have(item_mode + BoostRush) && !ld8(save + 0x4ED0 + i)) st8(save + 0x4ED0 + i, 1); // the packs the story opens
    }
    const int battles = int(std::min<uint32_t>(ld32(save + 0xAE2C + 0x44), uint32_t(options["coin_battles"])));
    for (int n = 1; n <= battles; ++n) check(coin_battle + n);
}

void scan() { // mu held
    const bool was_done = goal_done;
    if (in_story()) scan_story(campaign);
    scan_modes();
    if (options["goal"] == 1) {
        goal_done |= count(item_star_coin) >= options["hunt_goal"];
    } else {
        bool beaten = true;
        for (int c = 0; c < 2; ++c)
            beaten &= !playing_campaign(c) || local_checks.count(course_location(c, final_battle, Clear)) != 0;
        goal_done |= beaten;
    }
    if (!unsent_checks && goal_done == was_done) return;
    unsent_checks = false;
    if (goal_done && !was_done) add_text("Goal complete!", gold);
    save_run();
    std::thread(send_checks).detach(); // the socket may block; the game must not
}

void add_lives(int n) {
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t player = field_game() + Players + i * PlayerSize;
        if (ld8(player)) st32(player + Life, uint32_t(std::min(99, int(ld32(player + Life)) + n)));
    }
}

void apply_effects(Cpu *cpu, std::unique_lock<std::mutex> &lk) { // in the story
    static bool clock_halved = false;
    const uint32_t timer = ld32(GD(0x101D15F4));
    const bool playing = current_course >= 0 && timer;
    if (!playing) clock_halved = false;
    if (effects.empty()) return;
    const int64_t id = effects.front();
    uint32_t actor = 0, mode = 0;
    const auto later = [] { // the others need not wait for this one
        if (effects.size() > 1) effects.push_back(effects.front()), effects.pop_front();
    };
    if (id >= item_trap) {
        if (!playing) return later(); // traps wait for a course
        switch (int(id - item_trap)) {
        case TimerTrap: { // half the clock, never below 50, and once per try at a course
            if (std::exchange(clock_halved, true)) return later();
            const uint32_t time = ld32(timer + 0x14);
            st32(timer + 0x14, std::max(std::min<uint32_t>(time, 50 << 12), time / 2));
            break;
        }
        case PowerDownTrap:
            if (!(actor = player_body())) return later();
            mode = ld32(actor + 0x500);
            break;
        case ReverseTrap: reverse_until = ticks() + 15'000; break;
        case NoDashTrap: no_dash_until = ticks() + 20'000; break;
        }
    } else {
        if (!playing && !map_world) return;
        const int filler = int(id - item_filler);
        if (filler == OneUp || filler == ThreeUp) {
            add_lives(filler == OneUp ? 1 : 3);
        } else if (filler == Coins50) {
            const uint32_t coins = ld32(field_game() + CoinCount) + 50;
            st32(field_game() + CoinCount, coins % 100);
            if (coins >= 100) add_lives(1);
        } else if (filler == MoreTime) {
            if (!playing) return later();
            st32(timer + 0x14, std::min<uint32_t>(999 << 12, ld32(timer + 0x14) + (100 << 12)));
        } else {
            static constexpr uint32_t kinds[] = {0, 1, 3, 8, 2};
            const uint32_t first = mario_game() + 0x180B8; // ten items, 14 is an empty place
            uint32_t place = first;
            while (place < first + 40 && ld32(place) != 14) place += 4;
            if (place < first + 40) st32(place, kinds[filler - ReserveMushroom]);
            else add_lives(1);
        }
    }
    effects.pop_front();
    save_run();
    if (!mode) return;
    lk.unlock(); // the game asks this client about the new power
    guest_call(cpu, GC(0x02931D18), {actor, mode > 1 ? 1u : 0u}); // also sets the mode being changed to, as damage needs
    lk.lock();
}

void watch_lives() { // mu held, in the story
    static int before = -1, course = -1;
    int now = 0;
    for (uint32_t i = 0; i < 4; ++i)
        if (const uint32_t player = field_game() + Players + i * PlayerSize; ld8(player)) now += int(ld32(player + Life));
    const bool died = course >= 0 && course == current_course && now < before;
    before = now, course = current_course;
    if (!died || ticks() < link_kill_until.exchange(0) || !options["death_link"] || state != State::On) return;
    add_text("DeathLink: you died.", trap_red);
    const std::string packet = "[{\"cmd\":\"Bounce\",\"tags\":[\"DeathLink\"],\"data\":{\"time\":" + std::to_string(unix_time()) +
                               ",\"source\":" + quote(slot_name) + ",\"cause\":" +
                               quote(slot_name + " lost a life in New Super Mario Bros. U.") + "}}]";
    std::thread([packet] { send(packet); }).detach();
}

// Where the first course of each world is on the map: part of the world, and place in it.
// Every save file has that course open, whatever was finished before it.
constexpr uint32_t world_starts[9][2] = {{0, 1}, {0, 0}, {0, 0}, {0, 4}, {0, 4}, {0, 0}, {0, 0}, {1, 0}, {1, 0}};

void change_world(int step) { // mu held
    const uint32_t place = mario_game() + 0x19C; // world, part, point; and the world again at +0x20
    const int from = int(ld32(place));
    for (int w = from + step; w >= 0 && w < 9; w += step) {
        if (!world_open(campaign, w + 1)) continue;
        const uint32_t old[] = {ld32(place), ld32(place + 4), ld32(place + 8), ld32(place + 0x20)};
        st32(place, uint32_t(w)), st32(place + 4, world_starts[w][0]), st32(place + 8, world_starts[w][1]);
        st32(place + 0x20, uint32_t(w));
        if (w == 1) // its first course is on moving sand, so the map stands Mario at a kept place: -5600, 690, 830
            st32(place + 0x6BC, 0xC5AF0000), st32(place + 0x6C0, 0x442C8000), st32(place + 0x6C4, 0x444F8000);
        std::string error;
        if (mods::scene::open_course_select(error)) return;
        LOG("[archipelago] world change: %s", error.c_str());
        st32(place, old[0]), st32(place + 4, old[1]), st32(place + 8, old[2]), st32(place + 0x20, old[3]);
        return;
    }
}

void tick(Cpu *cpu) { // on the game's thread, before each step of its logic
    static uint64_t last = 0, last_scan = 0;
    const uint64_t now = ticks();
    if (now - last < 15) return;
    last = now;
    std::unique_lock lk(mu);
    if (!have_slot) return;
    uint32_t registers[13];
    std::copy_n(cpu->r, 13, registers);
    const bool story = in_story();
    current_course = story ? course_index() : -1;
    map_world = story && on_map() && !course_task() ? int(ld32(mario_game() + 0x19C)) + 1 : 0;
    if (story) {
        if (const uint32_t timer = ld32(GD(0x101D15F4)); timer && current_course >= 0 && death_pending.exchange(false)) {
            link_kill_until = now + 15'000;
            st32(timer + 0x14, 1); // time up
        }
        watch_lives();
        apply_effects(cpu, lk);
        if (const uint32_t opened = mario_game() + 0x208; world_open(campaign, 9) && !(ld16(opened) & 0x100))
            st16(opened, uint16_t(ld16(opened) | 0x100)); // Superstar Road is a world the player has reached
        if (const int step = world_step.exchange(0); step && map_world) change_world(step);
    }
    if (now - last_scan >= 200) last_scan = now, scan();
    std::copy_n(registers, 13, cpu->r);
}

void say_locked(const std::string &what) { // mu held
    static uint64_t told = 0;
    if (ticks() - told < 2000) return;
    told = ticks();
    add_text(what, red);
}

// Locked power-ups do nothing in the story. Modes: 0 small, 1 super, then the suits.
uint32_t allowed_mode(uint32_t now, uint32_t wanted) {
    static constexpr int needs[] = {-1, Mushroom, Fire, Mini, Propeller, Penguin, Ice, Acorn, PAcorn};
    std::lock_guard lk(mu);
    if (!have_slot || !in_story() || wanted == now || wanted == 0 || wanted >= std::size(needs) ||
        (wanted == 1 && now > 1)) return wanted; // losing a power-up is always allowed
    if (have_power(needs[wanted])) return wanted;
    say_locked(std::string(power_names[needs[wanted]]) + " is still locked.");
    return now == 0 && wanted != 1 && have_power(Mushroom) ? 1 : now;
}

// ---- connecting: a message window of the game's own, with text typed into it ----
// The main menu runs it in the state where Bonus Videos' neighbour, SpotPass, shows its windows (hooks at the end).
enum class Dialog { Off, Opening, Shown, Again, Leaving };
std::atomic<Dialog> dialog{Dialog::Off};
std::atomic<bool> dialog_changed{false};
std::atomic<int> dialog_key{0}; // 1: connect was asked for with Enter, 2: Escape
int dialog_field = 0;           // mu held: server, slot name, password

void dialog_type(const char *text) { // mu held
    std::string &field = *std::array{&server, &slot_name, &password}[size_t(dialog_field)];
    std::string clean;
    for (const char *p = text; *p; ++p)
        if (uint8_t(*p) >= 0x20) clean += *p;
    if (field.size() + clean.size() <= 80) field += clean;
    dialog_changed = true;
}

void dialog_press(int code, bool ctrl) {
    constexpr int tab = 0x30, enter = 0x24, pad_enter = 0x4C, backspace = 0x33, escape = 0x35, up = 0x7E, down = 0x7D, v = 0x09;
    std::lock_guard lk(mu);
    if (code == escape) dialog_key = 2;
    if (state != State::Off) return;
    if (((code == enter || code == pad_enter) && dialog_field == 2)) dialog_key = 1;
    else if (code == tab || code == down || code == enter || code == pad_enter) dialog_field = (dialog_field + 1) % 3;
    else if (code == up) dialog_field = (dialog_field + 2) % 3;
    else if (code == backspace) {
        std::string &field = *std::array{&server, &slot_name, &password}[size_t(dialog_field)];
        while (!field.empty() && (field.back() & 0xC0) == 0x80) field.pop_back();
        if (!field.empty()) field.pop_back();
    } else if (code == v && ctrl && OpenClipboard(nullptr)) {
        if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
            if (const auto *text = static_cast<const wchar_t *>(GlobalLock(data))) {
                dialog_type(narrow(text).c_str());
                GlobalUnlock(data);
            }
        CloseClipboard();
    }
    dialog_changed = true;
}

// The window's three texts: the game finds a text's number by its label, then the text by its number.
constexpr std::string_view dialog_labels[] = {"CmnWindow_WinText_Boss_01", "CmnWindow_BtnL_Cancel_00", "CmnWindow_BtnR_OK_00"};
uint32_t dialog_numbers[] = {~0u, ~0u, ~0u};

uint32_t dialog_text(int which) {
    static const uint32_t memory = mem::host_alloc(3 * 1024, 16);
    std::lock_guard lk(mu);
    const State now = state;
    std::string text = which == 1 ? "Close" : now == State::Off ? "Connect" : "Disconnect";
    if (which == 0) {
        const std::string values[] = {server, slot_name, std::string(password.size(), '*')};
        static constexpr const char *names[] = {"Server: ", "Slot name: ", "Password: "};
        text.clear();
        for (int i = 0; i < (now == State::Off ? 3 : 2); ++i)
            text += names[i] + values[i] + (now == State::Off && i == dialog_field ? "_" : "") + "\r\n";
        text += "\r\n";
        if (now == State::On) text += "Connected.";
        else if (now == State::Connecting) text += "Connecting...";
        else if (dialog_note.empty()) text += "Type here. Enter goes to the next line.";
        else text += dialog_note;
    }
    const std::wstring wide = widen(text).substr(0, 500);
    const uint32_t to = memory + uint32_t(which) * 1024;
    for (uint32_t i = 0; i <= wide.size(); ++i) st16(to + i * 2, i < wide.size() ? uint16_t(wide[i]) : 0);
    return to;
}

bool dialog_step(Cpu *cpu, uint32_t menu) { // once per frame while the menu is in that state; false: not our window
    enum : uint32_t { Cursor = 0xEE8, Choice = 0x1138, Decided = 0x1147, Kind = 0x1A34, Open = 0x1A3C, Visible = 0x1A3D, Close = 0x1A3F };
    const Dialog now = dialog;
    if (now == Dialog::Off) return false;
    const uint32_t window = ld32(GD(0x101D73DC));
    static State seen = State::Off;
    if (now == Dialog::Opening) {
        st32(window + Kind, 2), st32(window + Choice, 1); // the window with two buttons; the right one is chosen
        st8(window + Decided, 0), st8(window + Close, 0), st8(window + Open, 1);
        dialog_key = 0, seen = state, dialog = Dialog::Shown;
        return true;
    }
    if (now != Dialog::Shown) { // closing
        if (ld8(window + Visible)) return true;
        dialog = now == Dialog::Again ? Dialog::Opening : Dialog::Off;
        if (dialog == Dialog::Off) guest_call(cpu, GC(0x029C4AF0), {menu + 0x20, GD(0x10219D7C)}); // back to choosing a button
        return true;
    }
    if (!ld8(window + Visible)) return true;
    if (seen != state) seen = state, dialog_changed = true;
    if (dialog_changed.exchange(false)) guest_call(cpu, GC(0x025D065C), {window});
    const int key = dialog_key.exchange(0);
    uint32_t result = guest_call(cpu, GC(0x025D0D30), {window}); // 0 decided, 1 back
    if (key) result = uint32_t(key - 1), st32(window + Choice, 1);
    if (result > 1) return true;
    dialog = Dialog::Leaving;
    if (result == 0 && ld32(window + Choice) == 1) {
        dialog = Dialog::Again;
        bool ready;
        {
            std::lock_guard lk(mu);
            ready = !server.empty() && !slot_name.empty();
            dialog_note = ready ? "" : "Enter a server and a slot name.";
        }
        if (state != State::Off) stop();
        else if (ready) connect();
    }
    if (result == 0) guest_call(cpu, GC(0x025F8788), {window + Cursor}); // press the button
    st8(window + Close, 1);
    return true;
}

void open_dialog() {
    std::lock_guard lk(mu);
    dialog_note.clear();
    dialog_field = slot_name.empty() ? 1 : 0;
    input::release_keys(); // their release will not reach the game while text is typed
    dialog = Dialog::Opening;
}

// ---- input ----
struct Event { // for ImGui, whose context belongs to the thread that draws
    enum { Key, Move, Button, Text } kind;
    int code = 0;
    bool down = false;
    float x = 0, y = 0;
    std::string text = {};
};
std::mutex event_lock;
std::vector<Event> events;
void push(Event e) {
    std::lock_guard lk(event_lock);
    events.push_back(std::move(e));
}

ImGuiKey imgui_key(int code) { // the port names keys by their macOS codes
    static const std::map<int, ImGuiKey> keys = {
        {0x00, ImGuiKey_A}, {0x08, ImGuiKey_C}, {0x09, ImGuiKey_V}, {0x07, ImGuiKey_X}, {0x06, ImGuiKey_Z},
        {0x24, ImGuiKey_Enter}, {0x4C, ImGuiKey_Enter}, {0x30, ImGuiKey_Tab}, {0x31, ImGuiKey_Space},
        {0x33, ImGuiKey_Backspace}, {0x35, ImGuiKey_Escape}, {0x75, ImGuiKey_Delete}, {0x73, ImGuiKey_Home},
        {0x77, ImGuiKey_End}, {0x7B, ImGuiKey_LeftArrow}, {0x7C, ImGuiKey_RightArrow}, {0x7D, ImGuiKey_DownArrow},
        {0x7E, ImGuiKey_UpArrow}};
    const auto it = keys.find(code);
    return it == keys.end() ? ImGuiKey_None : it->second;
}

void feed_imgui() {
    std::vector<Event> now;
    {
        std::lock_guard lk(event_lock);
        now.swap(events);
    }
    ImGuiIO &io = ImGui::GetIO();
    for (const Event &e : now) {
        switch (e.kind) {
        case Event::Key:
            io.AddKeyEvent(ImGuiMod_Shift, e.x != 0), io.AddKeyEvent(ImGuiMod_Ctrl, e.y != 0);
            if (e.code != ImGuiKey_None) io.AddKeyEvent(ImGuiKey(e.code), e.down);
            break;
        case Event::Move: io.AddMousePosEvent(e.x * io.DisplaySize.x, e.y * io.DisplaySize.y); break;
        case Event::Button: io.AddMouseButtonEvent(e.code, e.down); break;
        case Event::Text: io.AddInputCharactersUTF8(e.text.c_str()); break;
        }
    }
}

void filter_input(input::PadState &pad, int player) { // on the game's thread
    static bool release[4]; // after typing, wait until the buttons are let go
    static uint32_t held[4];
    player &= 3;
    const uint32_t pressed = pad.buttons & ~held[player];
    held[player] = pad.buttons;
    if (typing) {
        if (pressed & input::B) typing = false;
        pad = {}, release[player] = true;
        return;
    }
    if (release[player]) {
        if (pad.buttons) {
            pad = {};
            return;
        }
        release[player] = false;
    }
    if (!run_active) return;
    if (const int world = map_world) {
        if (pressed & (input::ZL | input::ZR)) world_step = pressed & input::ZL ? -1 : 1;
        if (!(pad.buttons & input::A)) return;
        const uint32_t windows = ld32(GD(0x101D15E8));
        map_menu::MenuProbe menu;
        map_menu::probe(menu);
        if (menu.open || (windows && ld8(windows + 0x1ABA))) return;
        std::lock_guard lk(mu);
        if (world_open(campaign, world)) return;
        pad.buttons &= ~uint32_t(input::A);
        if (!(pressed & input::A)) return;
        std::string why = "World " + std::to_string(world) + " is still locked. ";
        if (have(world_item(campaign, world)))
            why += std::to_string(count(item_star_coin)) + " of " + std::to_string(options["castle_coins"]) + " Star Coins. ";
        say_locked(why + "ZL and ZR go to your open worlds.");
    } else if (current_course >= 0) {
        const uint64_t now = ticks();
        if (now < reverse_until) {
            constexpr uint32_t sides = input::Left | input::Right;
            pad.lx = -pad.lx;
            if (const uint32_t side = pad.buttons & sides; side && side != sides) pad.buttons ^= sides;
        }
        if (now < no_dash_until) pad.buttons &= ~uint32_t(input::X | input::Y);
    }
}

// ---- windows ----
std::vector<std::vector<Segment>> tracker_rows() { // mu held
    std::vector<std::vector<Segment>> rows;
    const int need = options["goal"] == 1 ? options["hunt_goal"] : options["castle_coins"];
    rows.push_back({{"Archipelago  ", gold},
                    {std::to_string(server_checked.size()) + "/" + std::to_string(slot_locations.size()) + " checks   ", white},
                    {"Star Coins " + std::to_string(count(item_star_coin)) + "/" + std::to_string(need), gold}});
    for (int c = 0; c < 2; ++c) {
        if (!playing_campaign(c) || (c == 1 && options["games"] == 2)) continue;
        std::vector<Segment> row{{options["games"] == 3 ? (c ? "Luigi U  " : "Mario U  ") : "Worlds  ", grey}};
        for (int w = 1; w <= (options["superstar_road"] ? 9 : 8); ++w)
            row.push_back({std::to_string(w) + " ", world_open(c, w) ? green : have(world_item(c, w)) ? gold : dim});
        rows.push_back(std::move(row));
    }
    std::vector<Segment> powers{{"Power-ups  ", grey}}, modes{{"Modes  ", grey}};
    for (int p = 0; p < PowerCount; ++p)
        powers.push_back({std::string(power_names[p]) + (p + 1 < PowerCount ? ", " : ""), have_power(p) ? green : dim});
    for (int m = 0; m < 3; ++m) modes.push_back({std::string(mode_names[m]) + (m < 2 ? ", " : ""), mode_open(m) ? green : dim});
    rows.push_back(std::move(powers));
    rows.push_back(std::move(modes));
    const auto done = [](int64_t id) { return server_checked.count(id) || local_checks.count(id); };
    if (const int course = current_course, c = campaign; course >= 0 && c >= 0) {
        rows.push_back({{"This course", gold}});
        for (int kind = 0; kind < stride; ++kind) {
            const int64_t id = course_location(c, course, kind);
            if (slot_locations.count(id))
                rows.push_back({{(done(id) ? "[x] " : "[  ] ") + location_names[game_name][id], done(id) ? green : white}});
        }
        return rows;
    }
    std::map<std::string, int> left;
    for (int64_t id : slot_locations) {
        if (done(id)) continue;
        if (const int course = int(id - base_id) / stride; course < course_count * 2) {
            const int c = course / course_count, w = courses[course % course_count].world + 1;
            if (world_open(c, w)) ++left[(c ? "Luigi U World " : "World ") + std::to_string(w)];
        } else if (id >= challenge) {
            const int mode = id >= coin_battle ? CoinBattle : id >= boost_rush ? BoostRush : Challenges;
            if (mode_open(mode)) ++left[mode_names[mode]];
        }
    }
    rows.push_back({{"Checks left in open places", gold}});
    for (const auto &[name, n] : left) rows.push_back({{name + ": ", white}, {std::to_string(n), cyan}});
    return rows;
}

void draw_row(const std::vector<Segment> &row, float width, float alpha = 1) { // words in colours, wrapped
    const float left = ImGui::GetCursorPosX();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    bool first = true;
    float x = 0;
    for (const Segment &segment : row)
        for (size_t at = 0; at < segment.text.size();) {
            size_t end = segment.text.find(' ', at);
            if (end != std::string::npos) end = segment.text.find_first_not_of(' ', end);
            end = std::min(end, segment.text.size());
            const char *from = segment.text.c_str() + at, *to = segment.text.c_str() + end;
            const float w = ImGui::CalcTextSize(from, to).x;
            if (!first && x + w <= width) ImGui::SameLine();
            else x = 0, ImGui::SetCursorPosX(left);
            ImGui::PushStyleColor(ImGuiCol_Text, segment.colour);
            ImGui::TextUnformatted(from, to);
            ImGui::PopStyleColor();
            x += w, first = false, at = end;
        }
    ImGui::PopStyleVar(2);
}

constexpr ImGuiWindowFlags panel_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

void draw_chat() {
    static char text[400];
    static std::vector<std::string> history;
    static size_t at = 0;
    static bool was_typing = false;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float width = std::min(620.0f, screen.x * 0.6f);
    float bottom = screen.y - 20;
    const bool chatting = typing;
    if (chatting) {
        ImGui::SetNextWindowPos(ImVec2(16, bottom), ImGuiCond_Always, ImVec2(0, 1));
        ImGui::SetNextWindowBgAlpha(0.9f);
        if (!was_typing) text[0] = 0, at = history.size(), ImGui::SetNextWindowFocus();
        ImGui::Begin("##ap_chat", nullptr, panel_flags & ~ImGuiWindowFlags_NoNav);
        if (!was_typing) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(width);
        const auto recall = [](ImGuiInputTextCallbackData *data) {
            if (data->EventKey == ImGuiKey_UpArrow && at > 0) --at;
            else if (data->EventKey == ImGuiKey_DownArrow && at < history.size()) ++at;
            else return 0;
            data->DeleteChars(0, data->BufTextLen);
            if (at < history.size()) data->InsertChars(0, history[at].c_str());
            return 0;
        };
        const bool enter = ImGui::InputText("##text", text, sizeof text,
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, recall);
        bottom -= ImGui::GetWindowHeight() + 4;
        if (enter || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) typing = false;
        ImGui::End();
        if (enter && text[0]) {
            history.push_back(text);
            if (state == State::On)
                std::thread([said = std::string(text)] { send("[{\"cmd\":\"Say\",\"text\":" + quote(said) + "}]"); }).detach();
            else notify("Not connected.", red);
        }
    }
    was_typing = chatting;
    std::lock_guard lk(mu);
    const uint64_t now = ticks();
    std::vector<std::pair<const Line *, float>> shown;
    for (auto it = lines.rbegin(); it != lines.rend() && shown.size() < (chatting ? 14u : 6u); ++it) {
        const uint64_t age = now - it->at;
        if (!chatting && age > 10'000) break;
        shown.push_back({&*it, chatting || age < 9000 ? 1.0f : float(10'000 - age) / 1000.0f});
    }
    if (shown.empty()) return;
    ImGui::SetNextWindowPos(ImVec2(16, bottom), ImGuiCond_Always, ImVec2(0, 1));
    ImGui::SetNextWindowBgAlpha(0.7f * shown.front().second);
    if (ImGui::Begin("##ap_feed", nullptr, panel_flags | ImGuiWindowFlags_NoInputs))
        for (auto it = shown.rbegin(); it != shown.rend(); ++it) draw_row(it->first->segments, width, it->second);
    ImGui::End();
}

void draw_tracker() {
    std::lock_guard lk(mu);
    if (!show_tracker || !have_slot) return;
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 16, 60), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(0.8f);
    if (ImGui::Begin("##ap_tracker", nullptr, panel_flags | ImGuiWindowFlags_NoInputs))
        for (const auto &row : tracker_rows()) draw_row(row, 380);
    ImGui::End();
}

bool needs_drawing() {
    if (typing) return true;
    if (!run_active) return false; // the connect window says what happens
    std::lock_guard lk(mu);
    return (show_tracker && have_slot) || (!lines.empty() && ticks() - lines.back().at < 10'000);
}

void startup() { // before the game opens its first file
    static std::once_flag once;
    std::call_once(once, [] {
        run_key = take_env(L"NSMBU_AP_RUN");
        password = take_env(L"NSMBU_AP_PASSWORD");
        if (const std::string pid = take_env(L"NSMBU_AP_WAIT"); !pid.empty()) // the process this one replaces
            if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, DWORD(std::strtoul(pid.c_str(), nullptr, 10)))) {
                WaitForSingleObject(process, 10'000);
                CloseHandle(process);
            }
        load_ini();
        if (run_key.empty()) return;
        {
            std::lock_guard lk(mu);
            run_dir = data_dir() / "archipelago" / run_key;
            load_run();
        }
        run_active = true;
        LOG("[archipelago] run %s", run_key.c_str());
        connect();
    });
}

// The button's text and picture, made by patch/content.py.
std::string own_file(const std::string &guest) {
    constexpr std::string_view root = "/vol/content/";
    static const std::set<std::string_view> ours = {"US/English/message.msbt", "US/French/message.msbt",
                                                    "US/Spanish/message.msbt", "Common/layout/Common.szs"};
    if (!guest.starts_with(root)) return {};
    const std::string path = guest.substr(root.size());
    if (!ours.count(path)) return {};
    const fs::path file = data_dir() / "archipelago" / "content" / path;
    std::error_code ec;
    return fs::is_regular_file(file, ec) ? narrow(file.wstring()) : std::string();
}
} // namespace
} // namespace ap

#pragma clang diagnostic ignored "-Wreturn-type-c-linkage"
extern "C" {
using namespace ap;

// The port's functions. Where its own window is open, it comes first.
bool __real__ZN7overlay7is_openEv();
bool __real__ZN7overlay8capturesEv();
bool __real__ZN7overlay16wants_text_inputEv();
bool __real__ZN7overlay3keyEibbi(int, bool, bool, int);
bool __real__ZN7overlay4textEPKc(const char *);
bool __real__ZN7overlay10mouse_moveEffb(float, float, bool);
bool __real__ZN7overlay12mouse_buttonEibb(int, bool, bool);
input::PadState __real__ZN8crashrec4readEii(int, int);
void __real_hook_029C52CC(Cpu *);
void __real_hook_02994164(Cpu *);
#define REPLACEMENT(prefix) prefix##_ZN4mods7content11replacementERKNSt3__112basic_stringIcNS1_11char_traitsIcEENS1_9allocatorIcEEEES9_
std::string REPLACEMENT(__real_)(const std::string &, const std::string &);

bool __wrap__ZN7overlay7is_openEv() { return __real__ZN7overlay7is_openEv() || typing || dialog != Dialog::Off; }
bool __wrap__ZN7overlay8capturesEv() { return __real__ZN7overlay8capturesEv() || typing; }
bool __wrap__ZN7overlay16wants_text_inputEv() {
    return __real__ZN7overlay16wants_text_inputEv() || dialog != Dialog::Off ||
           (typing && ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
}
bool __wrap__ZN7overlay3keyEibbi(int code, bool down, bool repeat, int mods) {
    constexpr int key_t = 0x11, key_f7 = 0x62, key_left_bracket = 0x21, key_right_bracket = 0x1E, shift = 1, ctrl = 2;
    if (__real__ZN7overlay8capturesEv()) return __real__ZN7overlay3keyEibbi(code, down, repeat, mods);
    if (dialog != Dialog::Off) {
        if (down) dialog_press(code, mods & ctrl);
        return true;
    }
    if (typing) {
        push({Event::Key, imgui_key(code), down, mods & shift ? 1.0f : 0.0f, mods & ctrl ? 1.0f : 0.0f});
        return true;
    }
    if (down && !repeat) {
        if (code == key_t && run_active) return input::release_keys(), typing = true;
        if (code == key_f7 && run_active) {
            std::lock_guard lk(mu);
            show_tracker = !show_tracker;
            return true;
        }
        if (map_world && (code == key_left_bracket || code == key_right_bracket)) {
            world_step = code == key_left_bracket ? -1 : 1;
            return true;
        }
    }
    return __real__ZN7overlay3keyEibbi(code, down, repeat, mods);
}
bool __wrap__ZN7overlay4textEPKc(const char *text) {
    if (__real__ZN7overlay8capturesEv()) return __real__ZN7overlay4textEPKc(text);
    if (dialog != Dialog::Off) {
        std::lock_guard lk(mu);
        if (text && state == State::Off) dialog_type(text);
        return true;
    }
    if (!typing) return __real__ZN7overlay4textEPKc(text);
    if (text) push({Event::Text, 0, false, 0, 0, text});
    return true;
}
bool __wrap__ZN7overlay10mouse_moveEffb(float x, float y, bool touch) {
    if (__real__ZN7overlay8capturesEv() || !typing) return __real__ZN7overlay10mouse_moveEffb(x, y, touch);
    push({Event::Move, 0, false, x, y});
    return true;
}
bool __wrap__ZN7overlay12mouse_buttonEibb(int button, bool down, bool touch) {
    if (__real__ZN7overlay8capturesEv() || !typing) return __real__ZN7overlay12mouse_buttonEibb(button, down, touch);
    push({Event::Button, button, down});
    return true;
}

// The port asks this each frame whether to draw a map button of its own; it no longer has one.
bool __wrap__ZN8map_menu7visibleEv() {
    startup();
    return needs_drawing();
}
void __wrap__ZN8map_menu4drawEv() {
    feed_imgui();
    draw_tracker();
    draw_chat();
}
input::PadState __wrap__ZN8crashrec4readEii(int pad, int player) {
    input::PadState state = __real__ZN8crashrec4readEii(pad, player);
    filter_input(state, player);
    return state;
}
std::string REPLACEMENT(__wrap_)(const std::string &guest, const std::string &mode) {
    startup();
    std::string file = REPLACEMENT(__real_)(guest, mode);
    return file.empty() && (mode == "r" || mode == "rb") ? own_file(guest) : file;
}

void __wrap_hook_029C52CC(Cpu *c) { // one step of the game's logic
    tick(c);
    __real_hook_029C52CC(c);
}
void __wrap_hook_02994164(Cpu *c) { // Scene::setNextScene(scene, from, {kind, creator}, ...)
    const uint32_t creator = ld32(c->r[5] + 4);
    if (creator == GC(0x0202B61C) || creator == GC(0x0202B51C)) campaign = -1; // main menu, title screen
    __real_hook_02994164(c);
}

// Hooked game functions; f_X_orig is the game's own code.
#define HOOK(address) void f_##address##_orig(Cpu *); void hook_##address(Cpu *c)
HOOK(029D7648) { // SaveMgr::applySaveFile(manager, file): files 0-2 are Mario's, 3-5 Luigi's
    const int file = int(c->r[4] & 0xFF);
    f_029D7648_orig(c);
    campaign = file / 3;
}
HOOK(02924E98) { // PlayerObject::setPlayerMode(player, mode, temporary)
    const uint32_t wanted = c->r[4];
    c->r[4] = allowed_mode(ld32(c->r[3] + 0x500), wanted);
    if (c->r[4] != wanted) st32(c->r[3] + 0x2770, c->r[4]); // the mode being changed to: nothing hurts the player until both agree
    f_02924E98_orig(c);
}
HOOK(0294FD04) { // PlayerBase: the Super Star starts
    {
        std::lock_guard lk(mu);
        if (have_slot && in_story() && !have_power(Star)) return say_locked("Super Star is still locked.");
    }
    f_0294FD04_orig(c);
}
HOOK(0224A288) { // map: is this course of Superstar Road open? The game wants all Star Coins of a world for it.
    f_0224A288_orig(c);
    std::lock_guard lk(mu);
    if (!c->r[3] && have_slot && campaign >= 0 && world_open(campaign, 9)) c->r[3] = 2; // 2: its coins are complete
}
HOOK(027820DC) { // goal pole: a player grabbed it. Gives back the height, in eight bands from the top.
    const uint32_t pole = c->r[3], player = c->r[5];
    f_027820DC_orig(c);
    std::lock_guard lk(mu);
    if (have_slot && in_story() && current_course >= 0 && c->r[3] == 0 && player < 4 && ld8(pole + 0x1D8F) >> player & 1)
        check(course_location(campaign, current_course, Flagpole)); // the same two things the game wants for its 1-Up
}
HOOK(02632748) { // main menu: a button was chosen
    const uint32_t menu = c->r[3], button = c->r[4];
    bool stay = false;
    if (button == 8) { // Bonus Videos
        open_dialog();
        c->r[4] = 7; // the state SpotPass has: it waits for a window
    } else if (button >= 4 && button <= 6) {
        static constexpr Mode modes[] = {BoostRush, Challenges, CoinBattle}; // on screen, from the left: 5, 4, 6
        const Mode mode = modes[button - 4];
        std::lock_guard lk(mu);
        if (have_slot && !mode_open(mode)) {
            stay = true;
            add_text("Still locked: " + std::string(mode_names[mode]) + ".", red);
        }
    }
    if (stay) st8(menu + 0x3FDB, 0);
    else f_02632748_orig(c);
}
HOOK(02633978) { // main menu: one frame of the state for SpotPass' windows
    if (!dialog_step(c, c->r[3])) f_02633978_orig(c);
}
HOOK(029E42FC) { // the number of a label's text
    const uint32_t label = c->r[4];
    f_029E42FC_orig(c);
    if (dialog == Dialog::Off) return;
    for (int i = 0; i < 3; ++i)
        if (dialog_labels[i] == reinterpret_cast<const char *>(PPC_MEM_BASE + label)) dialog_numbers[i] = c->r[3];
}
HOOK(029E4418) { // a text by its number, in UTF-16
    if (dialog != Dialog::Off)
        for (int i = 0; i < 3; ++i)
            if (dialog_numbers[i] == c->r[4]) {
                c->r[3] = dialog_text(i);
                return;
            }
    f_029E4418_orig(c);
}
}
