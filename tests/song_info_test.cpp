// Genres and tempos (song_info.cpp) with made-up music, files and answers: no network, no decoder.
// Usage: gta6cr_song_info_tests <new folder>
#include "../src/song_info.hpp"
#include "../src/tags.hpp"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace fs = std::filesystem;
static int g_checks = 0, g_bad = 0;
#define T(x) do { ++g_checks; if (!(x)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// A drum on every beat and a quieter one between, at any sample rate. bpm 0: noise without a beat.
static std::vector<int16_t> music(double bpm, unsigned rate, unsigned channels, double secs)
{
    std::vector<int16_t> v;
    unsigned noise = 1;
    for (size_t i = 0; i < size_t(secs * rate); ++i) {
        const double t = double(i) / rate;
        noise = noise * 1664525u + 1013904223u;
        const double n = double(int(noise >> 16) - 32768) / 32768;
        double x = 0.02 * n;
        if (bpm > 0) {
            const double beat = std::fmod(t, 60 / bpm), off = std::fmod(t + 30 / bpm, 60 / bpm);
            x += 0.6 * std::sin(6.283 * 60 * beat) * std::exp(-beat * 18) + 0.15 * n * std::exp(-off * 60) + 0.1 * std::sin(6.283 * 220 * t);
        } else x = 0.2 * n;
        for (unsigned c = 0; c < channels; ++c) v.push_back(int16_t(x * 30000));
    }
    return v;
}

static int tempo(double bpm, unsigned rate, unsigned channels, double secs, size_t piece = 4096)
{
    const auto v = music(bpm, rate, channels, secs);
    fm::TempoFinder f;
    for (size_t at = 0, all = v.size() / channels; at < all; at += piece)
        if (!f.add(v.data() + at * channels, std::min(piece, all - at), channels, rate)) break;
    return f.bpm();
}

static std::string result(const char* artist, const char* track, const char* genre, double secs)
{
    return std::string("{\"wrapperType\":\"track\",\"kind\":\"song\",\"artistName\":\"") + artist + "\",\"trackName\":\"" + track +
           "\",\"trackTimeMillis\":" + std::to_string(int(secs * 1000)) + ",\"primaryGenreName\":\"" + genre + "\"}";
}
static std::string answer(std::initializer_list<std::string> r)
{
    std::string s = "\n\n\n{\"resultCount\":" + std::to_string(r.size()) + ",\"results\":[";
    for (const auto& x : r) s += (s.back() == '[' ? "" : ",") + x;
    return s + "]}";
}
static std::string genre(const std::string& json, const char* title, const char* artist, double len)
{
    std::string g = "?";
    return fm::genre_answer(json, fm::song_name(title, artist), len, g) ? g : "not an answer";
}

static std::string frame(const char* id, const std::string& text)
{
    std::string f = id;
    const size_t n = text.size() + 1;
    f += {char(n >> 24), char(n >> 16), char(n >> 8), char(n), 0, 0, 3};
    return f + text;
}
static std::string mp3(const std::string& frames)
{
    std::string s = "ID3";
    const size_t n = frames.size();
    s += {3, 0, 0, char(n >> 21 & 127), char(n >> 14 & 127), char(n >> 7 & 127), char(n & 127)};
    return s + frames + std::string(64, 0);
}
static std::string le(size_t n) { return {char(n), char(n >> 8), char(n >> 16), char(n >> 24)}; }
static std::string be(size_t n) { return {char(n >> 24), char(n >> 16), char(n >> 8), char(n)}; }
static std::string box(const std::string& type, const std::string& body) { return be(body.size() + 8) + type + body; }
static std::string mp4(const std::string& item)
{
    return box("ftyp", "M4A \0\0\0\0") + box("moov", box("udta", box("meta", std::string(4, 0) + box("ilst", item))));
}
static void write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::string tag_genre(const fs::path& p, const std::string& bytes)
{
    write(p, bytes);
    fm::TrackTags t;
    if (FILE* f = _wfopen(p.c_str(), L"rb")) { fm::read_tags(f, t); fclose(f); }
    return t.genre;
}

static void check_tags(const fs::path& dir)
{
    const fs::path p = dir / "tag.bin";
    const auto id3 = [&](const char* g) { return tag_genre(p, mp3(frame("TIT2", "A") + frame("TCON", g))); };
    T(id3("Hip-Hop") == "Hip-Hop" && id3("(17)") == "Rock" && id3("17") == "Rock" && id3("(17)Hard Rock") == "Hard Rock");
    T(id3("(255)") == "" && id3("Other") == "" && id3("(12)") == "" && id3("()") == "()" && id3("1980s") == "1980s");
    T(tag_genre(p, mp3(frame("TIT2", "A"))) == "");
    std::string old(200, 'x');
    old += "TAG" + std::string("Song") + std::string(120, 0) + char(8);
    T(tag_genre(p, old) == "Jazz");
    old.back() = char(255);
    T(tag_genre(p, old) == "");
    const std::string c1 = "TITLE=A", c2 = "genre=Shaabi";
    const std::string comments = le(0) + le(2) + le(c1.size()) + c1 + le(c2.size()) + c2;
    T(tag_genre(p, "fLaC" + (char(0x84) + be(comments.size()).substr(1)) + comments) == "Shaabi");
    const std::string info = "INFO" + ("INAM" + le(2)) + std::string("A\0", 2) + "IGNR" + le(4) + "Rai" + std::string(1, 0);
    T(tag_genre(p, "RIFF" + le(4 + 8 + info.size()) + "WAVE" + "LIST" + le(info.size()) + info) == "Rai");
    T(tag_genre(p, mp4(box("\xA9gen", box("data", be(1) + be(0) + "Pop")))) == "Pop");
    T(tag_genre(p, mp4(box("gnre", box("data", be(0) + be(0) + std::string("\0\x12", 2))))) == "Rock");
}

static void check_names()
{
    const auto is = [](const char* title, const char* artist, const char* t, const char* a) {
        const auto n = fm::song_name(title, artist);
        if (n.title == t && n.artist == a) return true;
        printf("  got '%s' by '%s'\n", n.title.c_str(), n.artist.c_str());
        return false;
    };
    T(is("Get Lucky", "Daft Punk", "Get Lucky", "Daft Punk"));
    T(is("Daft Punk - Get Lucky (Official Audio) ft. Pharrell Williams", "DaftPunkVEVO", "Get Lucky", "Daft Punk"));
    T(is("Get Lucky (feat. Pharrell Williams) [Radio Edit]", "Daft Punk - Topic", "Get Lucky", "Daft Punk"));
    T(is("Heroes - 2017 Remaster", "David Bowie", "Heroes", "David Bowie"));
    T(is("Amr Diab - Tamally Maak | Rotana", "Rotana", "Tamally Maak", "Amr Diab"));
    T(is("(Everything I Do)", "Bryan Adams, Somebody", "(Everything I Do)", "Bryan Adams"));
    T(is("", "", "", ""));
    T(fm::genre_url(fm::song_name("Get Lucky", "Daft Punk"), "US") ==
      "https://itunes.apple.com/search?media=music&entity=song&limit=25&country=US&term=Daft+Punk+Get+Lucky");
    T(fm::genre_url(fm::song_name("\xD9\x84\xD9\x8A&x=1", ""), "EG").ends_with("country=EG&term=%D9%84%D9%8A%26x%3D1"));
    T(fm::genre_url(fm::song_name("...", "Somebody"), "US").empty());

    const std::string lucky = answer({result("Daft Punk", "One More Time", "Dance", 320), result("Daft Punk", "Get Lucky (feat. Pharrell Williams)", "Pop", 369),
                                      result("Some Tribute Band", "Get Lucky", "Karaoke", 369)});
    T(genre(lucky, "Get Lucky", "Daft Punk", 369) == "Pop");
    T(genre(lucky, "get lucky!", "DAFT PUNK", 0) == "Pop");
    T(genre(lucky, "Another Song", "Daft Punk", 100) == "Dance");           // not there: what the artist makes
    T(genre(lucky, "Another Song", "Somebody", 100) == "");
    T(genre(lucky, "Get Lucky", "Somebody", 100) == "" && genre(lucky, "Get", "Somebody", 369) == "");   // another song of that name
    T(genre(answer({result("Beyonc\xC3\xA9", "D\xC3\xA9j\xC3\xA0 Vu", "R&B/Soul", 240)}), "Deja Vu", "Beyonce", 0) == "R&B/Soul");
    // Written with another alef and another last letter; then with the artist in Latin letters.
    const char *leila = "\xD9\x84\xD9\x8A\xD9\x84\xD8\xA9", *leilh = "\xD9\x84\xD9\x8A\xD9\x84\xD9\x87", *ahmad = "\xD8\xA3\xD8\xAD\xD9\x85\xD8\xAF", *ahmad2 = "\xD8\xA7\xD8\xAD\xD9\x85\xD8\xAF";
    T(genre(answer({result(ahmad, leila, "Arabic", 200)}), leilh, ahmad2, 0) == "Arabic");
    T(genre(answer({result("The Boss", leila, "Arabic", 200)}), leilh, ahmad2, 207) == "Arabic" && genre(answer({result("The Boss", leila, "Arabic", 200)}), leilh, ahmad2, 260) == "");
    // Names that Apple only has in Latin letters: by how they sound.
    const char *halim = "\xD8\xB9\xD8\xA8\xD8\xAF \xD8\xA7\xD9\x84\xD8\xAD\xD9\x84\xD9\x8A\xD9\x85 \xD8\xAD\xD8\xA7\xD9\x81\xD8\xB8", *ahwak = "\xD8\xA3\xD9\x87\xD9\x88\xD8\xA7\xD9\x83",
               *fairouz = "\xD9\x81\xD9\x8A\xD8\xB1\xD9\x88\xD8\xB2", *thoma = "\xD8\xA3\xD9\x85 \xD9\x83\xD9\x84\xD8\xAB\xD9\x88\xD9\x85";
    const std::string old = answer({result("Fairouz", "Kan Inna Tahoun", "Arabic", 165), result("Umm Kulthum", "Enta Omry", "Tarab", 3000), result("Abdel Halim Hafez", "Ahwak", "Arabic Pop", 296)});
    T(genre(old, ahwak, halim, 0) == "Arabic Pop" && genre(old, leila, fairouz, 0) == "Arabic" && genre(old, leila, thoma, 0) == "Tarab" && genre(old, leila, ahmad, 0) == "");
    T(genre(answer({result("Oum Kalsoum", "Alf Leila", "Tarab", 0)}), ahwak, thoma, 0) == "Tarab");
    T(genre(old, "Something", "Kylie", 0) == "" && genre(answer({result("Ahmed", "Song", "Arabic", 1)}), "Song", "Hamada", 0) == "");   // both in Latin letters: as written
    const char* wegz = "\xD9\x88\xD9\x8A\xD8\xAC\xD8\xB2";   // few letters: enough when only the artist was asked for
    T(genre(answer({result("Wegz", "Other", "Rap", 0)}), "", wegz, 0) == "Rap" && genre(answer({result("Wegz", "Other", "Rap", 0)}), leila, wegz, 0) == "");
    T(fm::genre_url({"", "Daft Punk"}, "US").ends_with("&term=Daft+Punk") && fm::genre_url({"", ""}, "US").empty());
    T(genre(answer({result("Ahmad", "Leila", "Arabic", 200)}), "Leila", "Omar", 207) == "");
    T(genre(answer({}), "A", "B", 0) == "" && genre(answer({result("B", "A", "Music", 1)}), "A", "B", 0) == "");
    for (const char* bad : {"", "<html>", "{\"resultCount\":1,\"results\":[{\"art", "{}", "[]", "{\"results\":3}"}) T(genre(bad, "A", "B", 0) == "not an answer");
}

static void check_tempo()
{
    const auto near_to = [](int got, int want) { if (std::abs(got - want) <= 1) return true; printf("  got %d, expected %d\n", got, want); return false; };
    T(near_to(tempo(128, 48000, 2, 100), 128));
    T(near_to(tempo(92, 44100, 2, 100, 1000), 92));
    T(near_to(tempo(104, 44100, 1, 45, 1), 104));
    T(near_to(tempo(120, 22050, 2, 60), 120));
    T(near_to(tempo(87, 96000, 2, 60), 87));
    T(near_to(tempo(174, 48000, 2, 60), 87));   // faster than 146: half
    T(tempo(0, 48000, 2, 60) == 0);
    T(tempo(120, 48000, 2, 8) == 0 && tempo(120, 48000, 2, 0) == 0);
}

// The thread as a whole.
static std::mutex g_mu;
static std::vector<std::string> g_asked;
static std::vector<std::wstring> g_decoded;
static std::atomic<unsigned long> g_status{200};
static std::atomic<bool> g_ready{false};

static void no_log(const char*, ...) {}
static fm::SongInfoSetup setup(const fs::path& dir)
{
    fm::SongInfoSetup s;
    s.dir = dir.wstring();
    s.log = no_log;
    s.pace_ms = 20;
    s.rest_ms = 300;
    s.downloaded = [](const std::wstring& id) { return id != L"later" || g_ready; };
    s.decode = [](const std::wstring& song, bool, const fm::SongSink& sink) {
        { std::lock_guard<std::mutex> lk(g_mu); g_decoded.push_back(song); }
        if (song == L"broken") return false;
        static const auto v = music(110, 48000, 2, 40);
        for (size_t at = 0; at < v.size() / 2; at += 4096)
            if (!sink(v.data() + at * 2, std::min<size_t>(4096, v.size() / 2 - at), 2, 48000)) break;
        return true;
    };
    s.get = [](const std::string& url, std::string& body, const std::atomic<bool>&) -> unsigned long {
        std::lock_guard<std::mutex> lk(g_mu);
        g_asked.push_back(url);
        if (g_status == 200) body = url.find("Nowhere") != std::string::npos ? answer({}) : answer({result("Band", "Song", "Pop", 200), result("Band", "Tagless", "Rock", 200)});
        return g_status;
    };
    return s;
}
template <class F> static bool soon(F f)
{
    for (int i = 0; i < 500; ++i, Sleep(20)) if (f()) return true;
    return false;
}
static fm::SongFact fact(const std::wstring& song)
{
    const auto f = fm::song_facts();
    const auto it = f->find(song);
    return it == f->end() ? fm::SongFact{} : it->second;
}
static size_t asked() { std::lock_guard<std::mutex> lk(g_mu); return g_asked.size(); }
static size_t decoded() { std::lock_guard<std::mutex> lk(g_mu); return g_decoded.size(); }

static void check_thread(const fs::path& dir)
{
    const std::wstring tagged = (dir / L"\x0644 tagged.mp3").wstring(), bare = (dir / "bare.mp3").wstring();
    write(tagged, mp3(frame("TIT2", "Song") + frame("TPE1", "Band") + frame("TCON", "Funk")));
    write(bare, mp3(frame("TIT2", "Tagless") + frame("TPE1", "Band")));
    const auto tracks = std::make_shared<const std::vector<fm::YtTrack>>(std::vector<fm::YtTrack>{
        {"first", "Song", "Band", 200}, {"later", "Nowhere", "Nobody", 100}, {"broken", "Song", "Band", 200}, {"playing", "Song", "Band", 200}});
    const auto files = std::make_shared<const std::vector<std::wstring>>(std::vector<std::wstring>{tagged, bare, (dir / "gone.mp3").wstring()});
    const std::vector<fm::SongList> lists = {{tracks, nullptr}, {nullptr, files}};

    fm::song_info_use(false, false);
    fm::song_info_start(setup(dir));
    fm::song_info_want(lists, {L"playing", "Song", "Band", 200});
    Sleep(200);
    T(asked() == 0 && decoded() == 0 && fm::song_facts()->empty());   // off: nothing at all

    // The page on, look-ups off: tempos and tags only, the song playing first. Nothing leaves this PC.
    fm::song_info_use(true, false);
    T(soon([&] { return fact(tagged).bpm && fact(bare).bpm; }));
    T(std::abs(fact(L"playing").bpm - 110) <= 1 && fact(tagged).genre == "Funk" && fact(bare).genre.empty() && fact(L"playing").genre.empty());
    T(asked() == 0 && decoded() == 5 && g_decoded.front() == L"playing" && !fact(L"later").bpm && !fact(L"broken").bpm);
    const auto same = fm::song_facts();
    fm::song_info_want(lists, {L"playing", "Song", "Band", 200});
    Sleep(100);
    T(fm::song_facts() == same);

    // Look-ups on, but Apple says "too many": it rests, and nothing is written down as not found.
    g_status = 403;
    fm::song_info_use(true, true);
    T(soon([] { return asked() >= 4; }));   // tried a few times, further and further apart, then it rests
    Sleep(150);
    T(asked() == 4);
    g_status = 200;
    T(soon([&] { return fact(L"first").genre == "Pop" && fact(L"playing").genre == "Pop" && fact(L"broken").genre == "Pop" && fact(bare).genre == "Rock"; }));
    T(soon([] { return asked() == 10; }));   // the four refused, one for each song without a tag, and the artist of the one not found
    Sleep(150);
    T(asked() == 10 && fact(L"later").genre.empty() && fact(tagged).genre == "Funk" && decoded() == 5);
    fm::song_info_stop();
    T(fm::song_facts()->empty());

    // The next start knows it all; a changed file and a song downloaded meanwhile are looked at (again).
    g_ready = true;
    write(tagged, mp3(frame("TIT2", "Song") + frame("TPE1", "Band") + frame("TCON", "Soul Music")));
    fm::song_info_start(setup(dir));
    fm::song_info_want(lists, {L"playing", "Song", "Band", 200});
    T(soon([&] { return fact(tagged).genre == "Soul Music" && fact(L"later").bpm && fact(tagged).bpm; }));
    T(fact(L"playing").genre == "Pop" && fact(bare).genre == "Rock" && fact(bare).bpm);
    T(asked() == 10 && decoded() == 8);   // (and the broken one once more)
    const auto before = GetTickCount64();
    fm::song_info_stop();
    T(GetTickCount64() - before < 2000);
    fm::song_info_stop();
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 2;
    const fs::path dir = argv[1];
    fs::create_directories(dir);
    check_tags(dir);
    check_names();
    check_tempo();
    check_thread(dir);
    printf("Songs' genres and tempos: %d checks, %d failed.\n", g_checks, g_bad);
    return g_bad ? 1 : 0;
}
