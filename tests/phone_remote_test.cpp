// The phone page's server (src/phone_remote.cpp), asked over real sockets on 127.0.0.1.
//   gta6cr_phone_tests <empty folder>            the checks
//   gta6cr_phone_tests <folder> --serve [port]   a made-up radio to try the page with (PIN 2468)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "../src/json_lite.hpp"
#include "../src/phone_remote.hpp"

using fm::PhoneCommand;
using fm::PhoneState;

static int checks = 0;
#define T(x) do { ++checks; if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (0)

static std::string g_log;
static void log_line(const char* f, ...)
{
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_log += std::string(b) + "\n";
}

static int g_port = 18690;

struct Reply { int status = 0; std::string head, body; };

// Sends the text in the given pieces and reads until the server closes.
static Reply raw(const std::vector<std::string>& pieces)
{
    Reply r;
    const SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)g_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a)) { closesocket(s); return r; }
    for (const auto& p : pieces) {
        send(s, p.data(), (int)p.size(), 0);
        if (pieces.size() > 1) Sleep(30);
    }
    std::string all;
    char b[4096];
    for (int n; (n = recv(s, b, sizeof b, 0)) > 0;) all.append(b, (size_t)n);
    closesocket(s);
    if (const size_t cut = all.find("\r\n\r\n"); cut != std::string::npos) {
        r.status = atoi(all.c_str() + 9);
        r.head = all.substr(0, cut);
        r.body = all.substr(cut + 4);
    }
    return r;
}
static std::string request(const std::string& method, const std::string& path, const std::string* token, const std::string& body = {})
{
    return method + " " + path + " HTTP/1.1\r\nHost: x\r\n" + (token ? "X-Radio-Token: " + *token + "\r\n" : std::string()) +
           (method == "POST" ? "Content-Length: " + std::to_string(body.size()) + "\r\n" : std::string()) + "\r\n" + body;
}
static Reply ask(const std::string& method, const std::string& path, const std::string* token, const std::string& body = {})
{
    return raw({request(method, path, token, body)});
}
static fm::json::Json read(const std::string& s)
{
    fm::json::Json j;
    fm::json::JsonParser p{s.data(), s.data() + s.size()};
    T(p.value(j) && j.kind == fm::json::Json::Obj);
    return j;
}

static PhoneState sample()
{
    PhoneState s;
    s.here = true;
    s.volume = 60;
    s.pos_s = 61.5;
    s.len_s = 201;
    s.name = "Custom";
    s.title = "Say \"hi\" \\ <b>\n\xD9\x84\xD9\x8A\xD9\x84";   // quotes, a backslash, markup, a line break, Arabic
    s.artist = "Artist";
    s.source = 2;
    s.sources = {{0, "Local Music"}, {2, "Chill Mix"}};
    return s;
}

static int serve_demo(const std::wstring& dir)
{
    std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "2468";
    if (!fm::phone_start(log_line, dir, g_port)) { std::cerr << fm::phone_help() << "\n"; return 1; }
    std::cout << fm::phone_help() << std::endl;
    static const char* songs[][2] = {{"Night Drive", "The Example Band"}, {"\xD9\x84\xD9\x8A\xD9\x84\xD8\xA9 \xD8\xB5\xD9\x8A\xD9\x81", "\xD9\x81\xD8\xB1\xD9\x82\xD8\xA9 \xD9\x85\xD8\xAB\xD8\xA7\xD9\x84"},
                                     {"A Very Long Song Title That Goes On And On (Extended Club Remix) [Remastered]", "Someone feat. Someone Else"}};
    PhoneState s = sample();
    int song = 0;
    for (auto last = GetTickCount64();;) {
        Sleep(16);
        const auto now = GetTickCount64();
        if (!s.paused) s.pos_s += double(now - last) / 1000;
        last = now;
        const PhoneCommand c = fm::phone_take();
        switch (c.kind) {
        case PhoneCommand::next_song: song = (song + 1) % 3; s.pos_s = 0; break;
        case PhoneCommand::prev_song: song = (song + 2) % 3; s.pos_s = 0; break;
        case PhoneCommand::source: s.source = c.value; break;
        case PhoneCommand::pause: s.paused = c.value != 0; break;
        case PhoneCommand::shuffle: s.shuffle = c.value != 0; break;
        case PhoneCommand::repeat: s.repeat = c.value != 0; break;
        case PhoneCommand::volume: s.volume = c.value; break;
        case PhoneCommand::seek: s.pos_s = c.value; break;
        default: break;
        }
        s.title = songs[song][0];
        s.artist = songs[song][1];
        // Files in the folder switch the made-up radio to its other states.
        s.here = !std::filesystem::exists(std::filesystem::path(dir) / "away");
        s.game_paused = std::filesystem::exists(std::filesystem::path(dir) / "paused");
        fm::phone_publish(s);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) { std::cerr << "usage: gta6cr_phone_tests <folder> [--serve [port]]\n"; return 2; }
    std::filesystem::create_directories(argv[1]);
    const std::wstring dir = std::filesystem::path(argv[1]).wstring();
    if (argc > 3) g_port = atoi(argv[3]);
    if (argc > 2) return serve_demo(dir);
    WSADATA w;
    T(WSAStartup(MAKEWORD(2, 2), &w) == 0);

    // Who is answered: home networks and this PC only.
    for (unsigned long ip : {0x0A000001ul, 0xAC100001ul, 0xAC1FFFFFul, 0xC0A80114ul, 0x7F000001ul, 0xA9FE0001ul}) T(fm::phone_home_address(ip));
    for (unsigned long ip : {0x08080808ul, 0xAC0FFFFFul, 0xAC200000ul, 0xC0A90001ul, 0x0B000001ul, 0x64400001ul, 0ul}) T(!fm::phone_home_address(ip));

    T(fm::phone_help().empty() && !fm::phone_running());
    T(fm::phone_start(log_line, dir, g_port) && fm::phone_running());

    // The PIN: made once, six digits, shown in the menu, never logged.
    std::string pin;
    std::ifstream(std::filesystem::path(dir) / "phone-pin.txt") >> pin;
    T(pin.size() == 6 && pin.find_first_not_of("0123456789") == std::string::npos);
    T(fm::phone_help().find("PIN: " + pin) != std::string::npos);

    // The page is for everyone; the rest needs the page's header, then a session.
    Reply r = ask("GET", "/", nullptr);
    T(r.status == 200 && r.body.find("</html>") != std::string::npos && r.body.find(pin) == std::string::npos);
    T(r.head.find("Content-Security-Policy: default-src 'none'") != std::string::npos);
    T(r.head.find("Access-Control") == std::string::npos);
    T(ask("GET", "/phone-pin.txt", nullptr).status == 404 && ask("GET", "/../radio.ini", nullptr).status == 404);
    const std::string none, bad(32, 'a');
    T(ask("GET", "/api/state", nullptr).status == 403);
    T(ask("POST", "/api/login", nullptr, "{\"pin\":\"" + pin + "\"}").status == 403);
    T(ask("OPTIONS", "/api/do", nullptr).status == 403);
    T(ask("GET", "/api/state", &none).status == 401 && ask("GET", "/api/state", &bad).status == 401);
    T(ask("POST", "/api/do", &bad, "{\"do\":\"next\"}").status == 401);

    const auto login = [&](const std::string& p) { return ask("POST", "/api/login", &none, "{\"pin\":\"" + p + "\"}"); };
    T(login("0").status == 401 && login("").status == 401);
    r = login(pin);
    T(r.status == 200);
    const std::string token = read(r.body).s("token");
    T(token.size() == 32);

    // Nothing published yet: the page says the game isn't running, and presses are refused, not kept.
    T(read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    const auto press = [&](const std::string& what, const std::string& value = "0") {
        return ask("POST", "/api/do", &token, "{\"do\":\"" + what + "\",\"value\":" + value + ",\"station\":-1}").status;
    };
    T(press("next") == 409);

    fm::phone_publish(sample());
    auto j = read(ask("GET", "/api/state", &token).body);
    T(j.get("running")->num == 1 && j.get("here")->num == 1 && j.get("paused")->num == 0);
    T(j.s("title") == sample().title && j.s("artist") == "Artist" && j.n("volume") == 60 && j.n("pos") == 61500 && j.n("len") == 201000);
    T(j.n("station") == -1 && j.n("source") == 2 && j.get("sources")->arr.size() == 2);
    T(j.get("sources")->arr[1].arr[0].num == 2 && j.get("sources")->arr[1].arr[1].str == "Chill Mix");

    // Presses arrive in order; a dragged slider only as its last place.
    T(fm::phone_take().kind == PhoneCommand::none);
    T(press("next") == 200 && press("pause", "1") == 200 && press("volume", "30") == 200 && press("volume", "45") == 200 && press("source", "2") == 200);
    T(fm::phone_take().kind == PhoneCommand::next_song);
    PhoneCommand c = fm::phone_take();
    T(c.kind == PhoneCommand::pause && c.value == 1);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::volume && c.value == 45);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::source && c.value == 2 && c.station == -1);
    T(fm::phone_take().kind == PhoneCommand::none);
    for (const char* v : {"101", "-1", "1e99", "\"5\"x"}) T(press("volume", v) == 400);
    T(press("quit") == 400 && press("source", "-2") == 400 && ask("POST", "/api/do", &token, "[]").status == 400);
    T(fm::phone_take().kind == PhoneCommand::none);
    for (int i = 0; i < 40; ++i) { fm::phone_publish(sample()); T(press("next") == 200); }
    int kept = 0;
    while (fm::phone_take().kind != PhoneCommand::none) ++kept;
    T(kept == 16);

    // The game paused, or no tick for a while.
    PhoneState paused = sample();
    paused.game_paused = true;
    fm::phone_publish(paused);
    T(press("next") == 409 && read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    fm::phone_publish(sample());
    T(press("next") == 200);
    Sleep(1700);
    T(press("next") == 409 && read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    while (fm::phone_take().kind != PhoneCommand::none) {}

    // Requests in pieces, broken ones, and too long ones.
    const std::string whole = request("POST", "/api/do", &token, "{\"do\":\"next\",\"station\":-1}");
    fm::phone_publish(sample());
    T(raw({whole.substr(0, 10), whole.substr(10, 50), whole.substr(60)}).status == 200);
    T(fm::phone_take().kind == PhoneCommand::next_song);
    T(raw({"hello\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nContent-Length: 99999\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nContent-Length: -1\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"}).status == 400);
    raw({"GET / HTTP/1.1\r\nA: " + std::string(9000, 'x')});
    raw({"\r\n\r\n"});
    T(ask("POST", "/api/do", &token, std::string(3000, '[')).status == 400);

    // Someone who connects and says nothing doesn't hold up the others, and is let go.
    std::vector<SOCKET> idle;
    for (int i = 0; i < 10; ++i) {
        const SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)g_port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        T(connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0);
        idle.push_back(s);
    }
    T(ask("GET", "/api/state", &token).status == 200);
    char b;
    T(recv(idle[0], &b, 1, 0) <= 0);
    for (SOCKET s : idle) closesocket(s);

    // Five wrong PINs in a row: a minute without new phones (the right PIN too); connected ones go on.
    for (int i = 0; i < 5; ++i) T(login("0000").status == 401);
    r = login(pin);
    T(r.status == 429 && read(r.body).n("wait") > 50 && read(r.body).n("wait") <= 61);
    T(ask("GET", "/api/state", &token).status == 200);

    // The port is taken: a second radio says so.
    const SOCKET other = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)(g_port + 1));
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    T(bind(other, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0 && listen(other, 1) == 0);
    fm::phone_stop();
    T(!fm::phone_running() && fm::phone_help().empty() && ask("GET", "/", nullptr).status == 0);
    T(!fm::phone_start(log_line, dir, g_port + 1) && fm::phone_help().find("phone_remote_port") != std::string::npos);
    closesocket(other);

    // On again: the same PIN, a new session. A PIN of your own is kept, a bad one replaced.
    T(fm::phone_start(log_line, dir, g_port) && ask("GET", "/api/state", &token).status == 401 && login(pin).status == 200);
    fm::phone_stop();
    { std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "4321\n"; }
    T(fm::phone_start(log_line, dir, g_port) && login("4321").status == 200);
    fm::phone_stop();
    { std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "abc"; }
    T(fm::phone_start(log_line, dir, g_port) && login("abc").status == 401);
    fm::phone_stop();

    T(g_log.find(pin) == std::string::npos && g_log.find(token) == std::string::npos && g_log.find("4321") == std::string::npos);
    std::cout << "Phone remote: " << checks << " checks passed.\n";
    return 0;
}
