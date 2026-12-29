// jellyfin.cpp  --  music from a Jellyfin server (see jellyfin.hpp).
//
// Jellyfin's web API, as its own apps use it (answers in JSON):
//   POST /Users/AuthenticateByName          log in with a user name and password: a token and the user's id
//   /Users                                  the users (with an API key, to find whose music to play)
//   /Items?userId=..&IncludeItemTypes=Audio every song (older servers: /Users/<id>/Items)
//   /Items?..&IncludeItemTypes=Playlist     the playlists (music ones have MediaType "Audio")
//   /Playlists/<id>/Items?userId=..         a playlist's songs
//   /Audio/<id>/stream?static=true          the song's file, as it is on the server
//   /Audio/<id>/stream.mp3?audioCodec=mp3   the song converted to MP3 (formats the mod can't decode)
// Every request carries the token in the Authorization header (never in an address, never in the log).
#include "jellyfin.hpp"
#include "json_lite.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace fm {

const char kDefaultJellyfin[] =
    "# GTA6 Custom Radio - Jellyfin\n"
    "#\n"
    "# Plays the music on your Jellyfin server on the Custom station. Fill in server= and either\n"
    "# username= and password=, or api_key=, then restart the game.\n"
    "#\n"
    "# server: where Jellyfin is, with its port, e.g. http://192.168.1.20:8096\n"
    "#   (http://127.0.0.1:8096 when Jellyfin runs on this PC).\n"
    "# username / password: the Jellyfin account whose music and playlists play.\n"
    "# api_key: instead of the password, a key made in Jellyfin's Dashboard > API Keys. With it, username\n"
    "#   says whose playlists play (empty = the first user).\n"
    "#   Keep these to yourself: they let anyone use your Jellyfin server.\n"
    "#\n"
    "# Then the music sources, one per line. Each is a source on Custom:\n"
    "#   *          every music playlist of the account (what you get when no line is given)\n"
    "#   library    all the music on the server, shuffled\n"
    "#   Road Trip  a music playlist, by its name\n"
    "#\n"
    "# Songs are downloaded from the server as they come up and kept in cache\\jellyfin, up to cache_mb MB.\n"
    "# Lines starting with # are ignored.\n"
    "\n"
    "server=\n"
    "username=\n"
    "password=\n"
    "api_key=\n"
    "cache_mb=2048\n"
    "\n"
    "*\n";

namespace {

using json::Json;
using json::JsonParser;
using server::lower;
using server::url_encode;
using server::widen;

LogFn g_log = nullptr;
JellyfinConfig g_cfg;
std::atomic<bool> g_quit{false};
std::thread g_lister;

std::mutex g_mu;                 // the two below, and g_info
std::string g_token, g_user;     // the token every request carries; the user's id
bool g_old_items = false;        // the server has /Users/<id>/Items, not /Items?userId=

struct Info {
    std::string ext;     // ".mp3", ".flac", ... ; empty = have the server convert it to MP3
    std::string title;
};
std::map<std::string, Info> g_info;   // by track id

#define L(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string clean_server(std::string s)
{
    while (!s.empty() && s.back() == '/') s.pop_back();
    if (!s.empty() && s.find("://") == std::string::npos) s = "http://" + s;
    return s;
}

// A text for a JSON string, with what JSON needs escaped.
std::string json_text(const std::string& s)
{
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    return out + "\"";
}

// The header that says who asks, with the token once there is one.
std::wstring auth_header()
{
    std::string token;
    { std::lock_guard<std::mutex> lk(g_mu); token = g_token; }
    std::string h = "Authorization: MediaBrowser Client=\"GTA6 Custom Radio\", Device=\"Windows PC\", "
                    "DeviceId=\"gta6-custom-radio\", Version=\"1.0\"";
    if (!token.empty()) h += ", Token=\"" + token + "\"";
    return widen(h) + L"\r\n";
}

// GET (or, with post set, POST that JSON) to the server: the answer into *body, or (file set) into that file.
// Returns the HTTP status. For https to a home network address the certificate isn't checked (servers at
// home have certificates of their own making).
unsigned long http(const std::string& path, std::string* body, const std::wstring& file = {}, const std::string& post = {})
{
    server::Get get;
    get.url = g_cfg.server + path;
    get.agent = L"GTA6CustomRadio-Jellyfin/1.0";
    get.headers = auth_header();
    get.post = post;
    get.lan_any_certificate = true;
    get.quit = &g_quit;
    return server::http_get(get, body, file);
}

bool parse(const std::string& body, Json& root)
{
    JsonParser ps{body.data(), body.data() + body.size()};
    return ps.value(root);
}

// What `Items` holds in an answer ({"Items":[...], "TotalRecordCount":n}); nullptr when it isn't that.
const Json* items_of(const Json& root)
{
    if (root.kind != Json::Obj) return nullptr;
    const Json* it = root.get("Items");
    return it && it->kind == Json::Arr ? it : nullptr;
}

std::string user_id()
{
    std::lock_guard<std::mutex> lk(g_mu);
    return g_user;
}

// The path to list items of the user, with these arguments ("IncludeItemTypes=Audio&...").
std::string items_path(const std::string& args)
{
    const std::string u = url_encode(user_id());
    bool old;
    { std::lock_guard<std::mutex> lk(g_mu); old = g_old_items; }
    return old ? "/Users/" + u + "/Items?" + args : "/Items?userId=" + u + "&" + args;
}

// GET an item list as JSON. Servers before 10.9 have no /Items?userId=: then their own address is used.
bool get_items(const std::string& args, Json& root, unsigned long* status = nullptr)
{
    std::string body;
    unsigned long st = http(items_path(args), &body);
    if (st == 404 || st == 400) {
        bool was;
        { std::lock_guard<std::mutex> lk(g_mu); was = g_old_items; g_old_items = !g_old_items; }
        body.clear();
        st = http(items_path(args), &body);
        if (st != 200) { std::lock_guard<std::mutex> lk(g_mu); g_old_items = was; }
    }
    if (status) *status = st;
    return st == 200 && parse(body, root) && items_of(root);
}

// Songs from a list answer (a playlist's songs or the library's).
std::vector<YtTrack> tracks_from(const Json& items)
{
    std::vector<YtTrack> out;
    std::lock_guard<std::mutex> lk(g_mu);
    for (const Json& m : items.arr) {
        if (m.kind != Json::Obj || (m.s("Type") != "Audio" && !m.s("Type").empty())) continue;
        const std::string id = m.s("Id");
        if (id.empty() || id.find_first_of("\\/:*?\"<>|. ") != std::string::npos) continue;
        std::string container = m.s("Container"), codec;
        double channels = 0;
        if (const Json* ms = m.get("MediaSources"); ms && ms->kind == Json::Arr && !ms->arr.empty() && ms->arr[0].kind == Json::Obj) {
            const Json& src = ms->arr[0];
            if (!src.s("Container").empty()) container = src.s("Container");
            if (const Json* st = src.get("MediaStreams"); st && st->kind == Json::Arr)
                for (const Json& s : st->arr)
                    if (s.kind == Json::Obj && s.s("Type") == "Audio") { codec = s.s("Codec"); channels = s.n("Channels"); break; }
        }
        Info info;
        info.ext = jellyfin_extension(container, codec);
        if (channels > 2) info.ext.clear();   // surround: the server mixes it to stereo MP3
        YtTrack t;
        t.id = "jellyfin-" + id;
        t.title = m.s("Name");
        if (const Json* a = m.get("Artists"); a && a->kind == Json::Arr && !a->arr.empty() && a->arr[0].kind == Json::Str)
            t.artist = a->arr[0].str;   // the song's own artist, when not the album's
        if (t.artist.empty()) t.artist = m.s("AlbumArtist");
        t.duration = m.n("RunTimeTicks") / 1e7;
        info.title = t.artist.empty() ? t.title : t.artist + " - " + t.title;
        g_info[t.id] = std::move(info);
        out.push_back(std::move(t));
    }
    return out;
}

enum class Login { ok, refused, unreachable };

// Logs in (user name and password), or finds the user the API key plays for. Says why not in the log on the
// first try.
Login log_in(bool first, unsigned long* status)
{
    std::string body;
    Json root;
    if (g_cfg.api_key.empty()) {
        { std::lock_guard<std::mutex> lk(g_mu); g_token.clear(); }
        const unsigned long st = http("/Users/AuthenticateByName", &body, {},
                                      "{\"Username\":" + json_text(g_cfg.username) + ",\"Pw\":" + json_text(g_cfg.password) + "}");
        *status = st;
        if (st == 401 || st == 403) return Login::refused;
        if (st != 200 || !parse(body, root) || root.kind != Json::Obj) return Login::unreachable;
        const Json* user = root.get("User");
        const std::string token = root.s("AccessToken"), id = user && user->kind == Json::Obj ? user->s("Id") : std::string();
        if (token.empty() || id.empty()) return Login::unreachable;
        std::lock_guard<std::mutex> lk(g_mu);
        g_token = token;
        g_user = id;
        return Login::ok;
    }
    { std::lock_guard<std::mutex> lk(g_mu); g_token = g_cfg.api_key; }
    const unsigned long st = http("/Users", &body);
    *status = st;
    if (st == 401 || st == 403) return Login::refused;
    if (st != 200 || !parse(body, root) || root.kind != Json::Arr) return Login::unreachable;
    std::string id, name;
    for (const Json& u : root.arr) {
        if (u.kind != Json::Obj || u.s("Id").empty()) continue;
        if (g_cfg.username.empty() || lower(u.s("Name")) == lower(g_cfg.username)) { id = u.s("Id"); name = u.s("Name"); break; }
    }
    if (id.empty()) {
        if (first) L("jellyfin: the server has no user named as username= in jellyfin.txt says: fix it, then restart the game");
        return Login::refused;
    }
    std::lock_guard<std::mutex> lk(g_mu);
    g_user = id;
    return Login::ok;
}

// A refused login isn't tried again until the game starts again: Jellyfin locks an account after a few wrong
// passwords.
Login reach_server(bool first)
{
    unsigned long st = 0;
    const Login r = log_in(first, &st);
    if (r == Login::ok) return r;
    if (r == Login::refused) {
        if (st != 200)   // 200: no such user, said already
            L("jellyfin: the server refused the login (HTTP %lu): check %s in jellyfin.txt, then restart the game", st,
              g_cfg.api_key.empty() ? "username= and password=" : "api_key=");
        return r;
    }
    if (!first) return r;
    if (st)
        L("jellyfin: the server answered HTTP %lu; trying again every %d s", st, g_cfg.retry_s);
    else
        L("jellyfin: can't reach the server at %s (is Jellyfin running? is the address right?); trying again every %d s",
          g_cfg.server.c_str(), g_cfg.retry_s);
    return r;
}

const char kSongFields[] = "Fields=MediaSources&EnableImages=false&EnableUserData=false";

std::vector<YtTrack> library_tracks()
{
    std::vector<YtTrack> all;
    const int page = 2000;
    for (int start = 0; !g_quit;) {
        Json root;
        if (!get_items("IncludeItemTypes=Audio&Recursive=true&SortBy=SortName&" + std::string(kSongFields) +
                           "&StartIndex=" + std::to_string(start) + "&Limit=" + std::to_string(page),
                       root)) {
            L("jellyfin: couldn't read the music library");
            break;
        }
        const Json* items = items_of(root);
        auto t = tracks_from(*items);
        all.insert(all.end(), std::make_move_iterator(t.begin()), std::make_move_iterator(t.end()));
        start += (int)items->arr.size();
        const double total = root.n("TotalRecordCount");
        if (items->arr.empty() || (total > 0 && start >= total) || (int)items->arr.size() < page) break;
    }
    L("jellyfin: library: %zu song(s)", all.size());
    return all;
}

struct Playlist { std::string name, id; };

std::vector<Playlist> playlists()
{
    std::vector<Playlist> out;
    Json root;
    if (!get_items("IncludeItemTypes=Playlist&Recursive=true&SortBy=SortName&EnableImages=false", root)) return out;
    for (const Json& m : items_of(root)->arr) {
        if (m.kind != Json::Obj || m.s("Id").empty()) continue;
        const std::string media = m.s("MediaType");
        if (!media.empty() && media != "Audio") continue;   // a video playlist
        out.push_back({m.s("Name"), m.s("Id")});
    }
    return out;
}

std::vector<YtTrack> playlist_tracks(const Playlist& p)
{
    std::string body;
    Json root;
    if (http("/Playlists/" + url_encode(p.id) + "/Items?userId=" + url_encode(user_id()) + "&" + kSongFields, &body) != 200 ||
        !parse(body, root) || !items_of(root))
        return {};
    return tracks_from(*items_of(root));
}

void wait_s(int s)
{
    for (int i = 0; i < s * 10 && !g_quit; ++i) Sleep(100);
}

void lister(std::vector<std::string> wanted, std::function<void(int, std::string, std::vector<YtTrack>, std::string)> on_list)
{
    for (bool first = true; !g_quit; first = false) {
        const Login r = reach_server(first);
        if (r == Login::ok) break;
        if (r == Login::refused) return;
        wait_s(g_cfg.retry_s);
    }
    if (g_quit) return;
    L("jellyfin: connected to %s", g_cfg.server.c_str());
    std::vector<Playlist> lists;
    bool have_lists = false;
    std::set<std::string> named;   // playlists asked for by name: "*" leaves them out
    for (const auto& w : wanted)
        if (w != "*" && lower(w) != "library") named.insert(lower(w));
    for (size_t i = 0; i < wanted.size() && !g_quit; ++i) {
        const std::string& w = wanted[i];
        if (lower(w) == "library") {
            on_list((int)i, w, library_tracks(), "library");
            continue;
        }
        if (!have_lists) {
            lists = playlists();
            have_lists = true;
            L("jellyfin: %zu music playlist(s) on the server", lists.size());
        }
        if (w == "*") {
            for (const Playlist& p : lists) {
                if (named.count(lower(p.name)) || g_quit) continue;
                auto t = playlist_tracks(p);
                L("jellyfin: playlist '%s': %zu song(s)", p.name.c_str(), t.size());
                if (!t.empty()) on_list(-1, p.name, std::move(t), p.id);
            }
            continue;
        }
        const auto it = std::find_if(lists.begin(), lists.end(), [&](const Playlist& p) { return lower(p.name) == lower(w); });
        if (it == lists.end()) {
            L("jellyfin: there's no music playlist named '%s' on the server", w.c_str());
            on_list((int)i, w, {}, {});
            continue;
        }
        auto t = playlist_tracks(*it);
        L("jellyfin: playlist '%s': %zu song(s)", it->name.c_str(), t.size());
        on_list((int)i, w, std::move(t), it->id);
    }
}

// Downloads a song for the cache (see SongCache::Fetch).
std::string fetch(const std::string& id, const std::wstring& file)
{
    Info info;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        const auto it = g_info.find(id);
        if (it == g_info.end()) return {};
        info = it->second;
    }
    const std::string item = url_encode(id.substr(9));   // after "jellyfin-"
    const ULONGLONG t0 = GetTickCount64();
    unsigned long st;
    std::string ext = info.ext;
    if (!ext.empty()) {
        st = http("/Audio/" + item + "/stream?static=true", nullptr, file);
    } else {
        ext = ".mp3";
        st = http("/Audio/" + item + "/stream.mp3?audioCodec=mp3&container=mp3&audioBitRate=320000&maxAudioChannels=2"
                  "&mediaSourceId=" + item + "&static=false", nullptr, file);
    }
    if (st == 200) {
        L("jellyfin: got %s (%s, %.1f s)", info.title.c_str(), ext.c_str() + 1, (GetTickCount64() - t0) / 1000.0);
        return ext;
    }
    if (!g_quit)
        L("jellyfin: couldn't get %s from the server (%s, HTTP %lu)", info.title.c_str(),
          info.ext.empty() ? "converted to mp3" : "file", st);
    return {};
}

} // namespace

std::string jellyfin_extension(const std::string& container_list, const std::string& codec_in)
{
    const std::string codec = lower(codec_in);
    std::string list = lower(container_list);
    // Jellyfin can name a container by all its names ("mov,mp4,m4a,3gp,3g2,mj2"): any one that is known will do.
    for (size_t pos = 0; pos <= list.size();) {
        const size_t e = std::min(list.find(',', pos), list.size());
        const std::string c = trim(list.substr(pos, e - pos));
        pos = e + 1;
        if (c == "mp3") return ".mp3";
        if (c == "flac") return ".flac";
        if (c == "ogg") return codec == "vorbis" || codec.empty() ? ".ogg" : "";
        if (c == "wav") return ".wav";
        if (c == "mp4" || c == "m4a" || c == "m4b" || c == "mov")
            return codec.empty() || codec == "aac" || codec == "alac" || codec == "mp3" ? ".m4a" : "";
        if (c == "aac") return ".aac";
        if (c == "asf" || c == "wma") return ".wma";
    }
    return "";
}

JellyfinConfig jellyfin_parse(const std::string& text, std::vector<std::string>* sources)
{
    JellyfinConfig c;
    std::vector<std::string> wanted;
    for (size_t pos = 0; pos < text.size();) {
        const size_t e = std::min(text.find('\n', pos), text.size());
        std::string line = trim(text.substr(pos, e - pos));
        pos = e + 1;
        if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
            line = trim(line.substr(3));   // a BOM
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        const std::string key = eq == std::string::npos ? std::string() : lower(trim(line.substr(0, eq)));
        std::string val = eq == std::string::npos ? std::string() : trim(line.substr(eq + 1));   // passwords can have # and ;
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') val = val.substr(1, val.size() - 2);
        if (key == "server") c.server = clean_server(val);
        else if (key == "username") c.username = val;
        else if (key == "password") c.password = val;
        else if (key == "api_key" || key == "apikey") c.api_key = val;
        else if (key == "cache_mb") c.cache_mb = atoi(val.c_str());
        else if (std::find(wanted.begin(), wanted.end(), line) == wanted.end()) wanted.push_back(line);
    }
    if (wanted.empty()) wanted.push_back("*");
    if (sources) *sources = std::move(wanted);
    return c;
}

void jellyfin_start(LogFn log, const JellyfinConfig& cfg, std::vector<std::string> wanted,
                    std::function<void(int, std::string, std::vector<YtTrack>, std::string)> on_list)
{
    g_log = log;
    g_cfg = cfg;
    g_cfg.server = clean_server(g_cfg.server);
    if (g_cfg.retry_s < 1) g_cfg.retry_s = 1;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_token.clear();
        g_user.clear();
        g_old_items = false;
    }
    CreateDirectoryW((cfg.dir + L"\\cache").c_str(), nullptr);
    g_quit = false;
    L("jellyfin: server %s, %zu source(s) asked for in jellyfin.txt", g_cfg.server.c_str(), wanted.size());
    jellyfin_songs().start(log, cfg.dir + L"\\cache\\jellyfin", g_cfg.cache_mb, fetch);
    g_lister = std::thread(lister, std::move(wanted), std::move(on_list));
}

void jellyfin_stop()
{
    g_quit = true;
    if (g_lister.joinable()) g_lister.join();
    jellyfin_songs().stop();
}

SongCache& jellyfin_songs()
{
    static SongCache songs("jellyfin-");
    return songs;
}

} // namespace fm
