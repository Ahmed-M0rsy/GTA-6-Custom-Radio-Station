// song_info.cpp  --  see song_info.hpp.
#include "song_info.hpp"

#include "beat_track.hpp"
#include "json_lite.hpp"
#include "tags.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace fm {
namespace {

constexpr double kListen = 100.0;                 // seconds of a song that are listened to
constexpr float kClear = 0.12f;                   // less than this on the beat (Beat::clear): there is none
constexpr long long kAskAgain = 30ll * 24 * 3600;   // a song that wasn't found is looked up again after 30 days
constexpr unsigned kNewSongs = 30000, kPublish = 5000;   // ms

std::string narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring widen(const std::string& s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

// ---- names ---------------------------------------------------------------------------------

// Lower case words of letters and digits, without accents, and Arabic letters that are written in several ways as one.
std::wstring plain(const std::string& text)
{
    const std::wstring w = widen(text);
    if (w.empty()) return {};
    std::wstring apart(w.size() * 4 + 16, L'\0');   // accents as characters of their own
    const int n = FoldStringW(MAP_COMPOSITE, w.c_str(), (int)w.size(), apart.data(), (int)apart.size());
    if (n > 0) apart.resize((size_t)n); else apart = w;
    std::vector<WORD> kind(apart.size()), mark(apart.size());
    GetStringTypeW(CT_CTYPE1, apart.c_str(), (int)apart.size(), kind.data());
    GetStringTypeW(CT_CTYPE3, apart.c_str(), (int)apart.size(), mark.data());
    CharLowerBuffW(apart.data(), (DWORD)apart.size());
    std::wstring out;
    for (size_t i = 0; i < apart.size(); ++i) {
        wchar_t c = apart[i];
        if (c == 0x0640 || c == L'\'' || c == 0x2019 || (c >= 0x064B && c <= 0x065F) || (c >= 0x0300 && c <= 0x036F)) continue;
        if (c == 0x0622 || c == 0x0623 || c == 0x0625) c = 0x0627;
        else if (c == 0x0629) c = 0x0647;
        else if (c == 0x0649) c = 0x064A;
        else if (!(kind[i] & (C1_ALPHA | C1_DIGIT)) && c < 0x2E80) {   // (beyond: Asian scripts, kept as they are)
            if ((mark[i] & C3_NONSPACING) || out.empty() || out.back() == L' ') continue;
            c = L' ';
        }
        out += c;
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

bool has_arabic(const std::string& s)
{
    const std::wstring w = widen(s);
    return std::any_of(w.begin(), w.end(), [](wchar_t c) { return c >= 0x0600 && c <= 0x06FF; });
}

// The consonants of a name, so that it reads the same in Arabic and in Latin letters: "Fairouz" is frz both ways.
// Vowels, the letters written like them, doubled letters and an h at a word's end are left out.
std::string consonants(const std::wstring& name)
{
    static const std::pair<wchar_t, char> kArabic[] = {
        {0x0628, 'b'}, {0x062A, 't'}, {0x062B, 't'}, {0x062C, 'g'}, {0x062D, 'h'}, {0x062E, 'x'}, {0x062F, 'd'}, {0x0630, 'd'}, {0x0631, 'r'},
        {0x0632, 'z'}, {0x0633, 's'}, {0x0634, 'S'}, {0x0635, 's'}, {0x0636, 'd'}, {0x0637, 't'}, {0x0638, 'z'}, {0x063A, 'g'}, {0x0641, 'f'},
        {0x0642, 'k'}, {0x0643, 'k'}, {0x0644, 'l'}, {0x0645, 'm'}, {0x0646, 'n'}, {0x0647, 'h'}};
    std::string out;
    const size_t n = name.size();
    for (size_t i = 0; i < n; ++i) {
        const wchar_t c = name[i];
        const bool h = i + 1 < n && name[i + 1] == L'h';   // kh, sh, th ...
        char to = 0;
        if (c < 0x80) switch (c) {
            case L'k': to = h ? 'x' : 'k'; break;
            case L's': case L'c': to = h ? 'S' : c == L's' ? 's' : 'k'; break;
            case L'p': to = h ? 'f' : 'b'; break;
            case L'q': to = 'k'; break;
            case L'j': to = 'g'; break;
            case L'v': to = 'f'; break;
            case L'7': to = 'h'; break;
            case L'5': to = 'x'; break;
            case L'b': case L'd': case L'f': case L'g': case L'h': case L'l': case L'm': case L'n': case L'r': case L't': case L'z': to = (char)c; break;
            default: break;
        }
        else for (const auto& [a, latin] : kArabic) if (a == c) to = latin;
        if (!to || (to == 'h' && (i + 1 == n || name[i + 1] == L' '))) continue;
        if (c < 0x80 && h && strchr("xSftgd", to)) ++i;
        if (out.empty() || out.back() != to) out += to;
    }
    return out;
}

// Whether a and b, one in Arabic and one in Latin letters, can be the same name: 0 no, 1 perhaps (few letters), 2 yes.
int sounds_same(const std::wstring& a, const std::wstring& b)
{
    const std::string x = consonants(a), y = consonants(b);
    if (x.size() < 2 || y.size() < 2) return 0;
    if (x == y) return x.size() > 2 ? 2 : 1;
    if (std::min(x.size(), y.size()) < 5 || std::max(x.size(), y.size()) - std::min(x.size(), y.size()) > 1) return 0;
    // One letter more, less or different: Kalsoum and Kulthum.
    size_t i = 0, j = 0;
    while (i < x.size() && i < y.size() && x[i] == y[i]) ++i;
    while (j < x.size() - i && j < y.size() - i && x[x.size() - 1 - j] == y[y.size() - 1 - j]) ++j;
    return std::max(x.size(), y.size()) - i - j <= 1 ? 2 : 0;
}

// Whether one holds the other as whole words.
bool holds(const std::wstring& a, const std::wstring& b)
{
    if (a.empty() || b.empty()) return false;
    return (L" " + a + L" ").find(L" " + b + L" ") != std::wstring::npos || (L" " + b + L" ").find(L" " + a + L" ") != std::wstring::npos;
}

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t-|"), b = s.find_last_not_of(" \t-|");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string no_brackets(const std::string& s)
{
    std::string out;
    int in = 0;
    for (char c : s) {
        if (c == '(' || c == '[') ++in;
        else if ((c == ')' || c == ']') && in) --in;
        else if (!in) out += c;
    }
    out = trim(out);
    return out.empty() ? s : out;
}

// Before " feat. somebody".
std::string no_guests(const std::string& s)
{
    std::string low = s;
    for (char& c : low) if (c >= 'A' && c <= 'Z') c += 32;
    size_t cut = s.size();
    for (const char* w : {" feat. ", " feat ", " ft. ", " ft ", " featuring "}) cut = std::min(cut, low.find(w));
    return trim(s.substr(0, cut));
}

// ---- what is known -------------------------------------------------------------------------

struct Entry {
    int bpm = -1;                  // -1 = not listened to yet, 0 = no steady beat
    char from = '?';               // the genre: ? not looked at, t the file's tag, e the file has none, o iTunes, n not there
    long long asked = 0;           // n: when (seconds since 1970)
    unsigned long long size = 0, mtime = 0;   // a file, as it was
    std::string genre;
};

struct Job { std::wstring song; bool file = false; std::string title, artist; double len = 0; };

SongInfoSetup g_set;
std::thread g_thread;
std::atomic<bool> g_quit{true};
std::mutex g_mu;                   // all below
std::condition_variable g_cv;
bool g_on = false, g_online = false;
std::vector<SongList> g_lists;
SongNow g_now;
unsigned g_change = 0;             // counts new lists, songs and settings
std::shared_ptr<const SongFacts> g_facts = std::make_shared<const SongFacts>();

bool file_stamp(const std::wstring& path, Entry& e)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return false;
    e.size = (unsigned long long)a.nFileSizeHigh << 32 | a.nFileSizeLow;
    e.mtime = (unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime;
    return true;
}

// The worker's own; nobody else touches it.
class Worker {
public:
    void run()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // for the MP4 decoder
        load();
        publish();
        unsigned seen = 0;
        unsigned long long looked = 0;
        while (!g_quit) {
            std::vector<SongList> lists;
            SongNow now;
            bool again = false;
            {
                std::unique_lock<std::mutex> lk(g_mu);
                g_cv.wait(lk, [] { return g_quit || g_on; });
                if (g_quit) break;
                online_ = g_online;
                if (g_change != seen || (waiting_ && GetTickCount64() - looked > kNewSongs)) {
                    seen = g_change;
                    lists = g_lists;
                    now = g_now;
                    again = true;
                }
            }
            if (again) {
                plan(lists, now);
                looked = GetTickCount64();
            }
            const bool worked = step();
            if (dirty_ && (urgent_ || GetTickCount64() - published_ > kPublish || !worked)) publish();
            std::unique_lock<std::mutex> lk(g_mu);
            // Between songs the game gets the CPU; with nothing to do, until something changes.
            g_cv.wait_for(lk, std::chrono::milliseconds(worked ? 20 : idle_ms()), [&] { return g_quit || (!worked && g_change != seen); });
        }
        if (SUCCEEDED(com)) CoUninitialize();
    }

private:
    std::unordered_map<std::wstring, Entry> known_;
    std::deque<Job> look_, listen_;      // genres to look up; songs to listen to (and files whose tags to read)
    std::unordered_map<std::wstring, bool> failed_;   // couldn't be read: not again this time
    bool online_ = false, dirty_ = false, urgent_ = false;
    bool waiting_ = false;               // some songs aren't downloaded yet: look again now and then
    unsigned long long published_ = 0, next_ask_ = 0;
    int no_answer_ = 0;
    std::wstring first_;                 // the song playing
    std::unordered_map<std::string, std::string> artists_;   // genres of artists asked for by name

    std::wstring path() const { return g_set.dir + L"\\song-info.txt"; }

    static const char* field(char*& p)
    {
        char* start = p;
        while (*p && *p != '\t') ++p;
        if (*p) *p++ = 0;
        return start;
    }

    void load()
    {
        FILE* f = _wfopen(path().c_str(), L"rb");
        if (!f) return;
        std::vector<char> line(8192);
        while (fgets(line.data(), (int)line.size(), f)) {
            // S, bpm, where the genre is from, when asked, file size, file time, genre, song
            char* p = line.data();
            p[strcspn(p, "\r\n")] = 0;
            if (strcmp(field(p), "S") != 0) continue;
            Entry e;
            e.bpm = std::clamp(atoi(field(p)), -1, 400);
            e.from = *field(p);
            e.asked = strtoll(field(p), nullptr, 10);
            e.size = strtoull(field(p), nullptr, 10);
            e.mtime = strtoull(field(p), nullptr, 10);
            e.genre = field(p);
            if (!e.from || !strchr("?teon", e.from) || !*p) continue;
            known_[widen(p)] = e;   // a later line for the same song wins
        }
        fclose(f);
        dirty_ = true;
    }

    void save(const std::wstring& song, const Entry& e)
    {
        if (FILE* f = _wfopen(path().c_str(), L"ab")) {
            fprintf(f, "S\t%d\t%c\t%lld\t%llu\t%llu\t%s\t%s\n", e.bpm, e.from, e.asked, e.size, e.mtime, e.genre.c_str(), narrow(song).c_str());
            fclose(f);
        }
        dirty_ = true;
        if (song == first_) urgent_ = true;
    }

    void publish()
    {
        auto facts = std::make_shared<SongFacts>();
        for (const auto& [song, e] : known_)
            if (e.bpm > 0 || !e.genre.empty()) (*facts)[song] = {e.genre, std::max(0, e.bpm)};
        dirty_ = urgent_ = false;
        published_ = GetTickCount64();
        std::lock_guard<std::mutex> lk(g_mu);
        g_facts = std::move(facts);
    }

    bool wants_look(const Entry& e, bool file) const
    {
        if (!online_) return false;
        return e.from == (file ? 'e' : '?') || (e.from == 'n' && time(nullptr) - e.asked > kAskAgain);
    }

    // What there is still to do, in the order of the lists; the song playing first.
    void plan(const std::vector<SongList>& lists, const SongNow& now)
    {
        look_.clear();
        listen_.clear();
        first_ = now.song;
        waiting_ = false;
        std::unordered_map<std::wstring, bool> had;
        const auto add = [&](Job j, bool front) {
            if (j.song.empty() || had.count(j.song)) return;
            had[j.song] = true;
            Entry& e = known_[j.song];
            if (j.file) {
                Entry is;
                if (!file_stamp(j.song, is)) return;
                if (is.size != e.size || is.mtime != e.mtime) e = is;   // new, or changed since
            }
            if (wants_look(e, j.file)) front ? look_.push_front(j) : look_.push_back(j);
            const bool here = j.file || (e.bpm < 0 && g_set.downloaded(j.song));
            if (!here && e.bpm < 0) waiting_ = true;
            if (here && (e.bpm < 0 || (j.file && e.from == '?')) && !failed_.count(j.song))
                front ? listen_.push_front(std::move(j)) : listen_.push_back(std::move(j));
        };
        for (const SongList& l : lists) {   // the one playing, with what its list says about it
            if (l.tracks) for (const YtTrack& t : *l.tracks) if (widen(t.id) == now.song) add({now.song, false, t.title, t.artist, t.duration}, true);
            if (l.files) for (const auto& f : *l.files) if (f == now.song) add({f, true, now.title, now.artist, now.len_s}, true);
        }
        for (const SongList& l : lists) {
            if (g_quit) return;
            if (l.tracks) for (const YtTrack& t : *l.tracks) add({widen(t.id), false, t.title, t.artist, t.duration}, false);
            if (l.files) for (const auto& f : *l.files) add({f, true, {}, {}, 0}, false);
        }
    }

    unsigned idle_ms() const
    {
        const auto now = GetTickCount64();
        return look_.empty() ? kNewSongs : (unsigned)std::clamp<long long>((long long)(next_ask_ - now), 10, kNewSongs);
    }

    // One song. False: nothing to do right now.
    bool step()
    {
        if (!look_.empty() && GetTickCount64() >= next_ask_) {
            const Job j = std::move(look_.front());
            look_.pop_front();
            ask(j);
            return true;
        }
        if (listen_.empty()) return false;
        const Job j = std::move(listen_.front());
        listen_.pop_front();
        listen(j);
        return true;
    }

    void listen(const Job& j)
    {
        Entry& e = known_[j.song];
        if (j.file && e.from == '?') {
            TrackTags t;
            if (FILE* f = _wfopen(j.song.c_str(), L"rb")) { read_tags(f, t); fclose(f); }
            e.genre = t.genre;
            e.from = t.genre.empty() ? 'e' : 't';
            if (wants_look(e, true)) look_.push_back(j);
        }
        if (e.bpm < 0) {
            TempoFinder find;
            const bool ok = g_set.decode(j.song, j.file, [&](const int16_t* pcm, size_t frames, unsigned ch, unsigned rate) {
                return !g_quit && find.add(pcm, frames, ch, rate);
            });
            if (g_quit) return;
            if (ok) e.bpm = find.bpm();
            else failed_[j.song] = true;
        }
        save(j.song, e);
    }

    void ask(const Job& j)
    {
        Entry& e = known_[j.song];
        std::string title = j.title, artist = j.artist;
        double len = j.len;
        if (j.file) {   // only by its tags: a file name can be anything
            TrackTags t;
            if (FILE* f = _wfopen(j.song.c_str(), L"rb")) { read_tags(f, t); fclose(f); }
            title = t.title;
            artist = t.artist;
        }
        const SongName name = song_name(title, artist);
        std::string genre;
        // The song, then any songs of its artist. Arabic names are found best in Apple's Egyptian store.
        const char* country = has_arabic(name.title + name.artist) ? "EG" : "US";
        for (const bool song : {true, false}) {
            const SongName who = song ? name : SongName{{}, name.artist};
            if (!song) {
                if (const auto it = artists_.find(name.artist); it != artists_.end()) { genre = it->second; break; }
            }
            const std::string url = genre_url(who, country);
            if (url.empty()) break;
            {   // the second question waits its turn too
                std::unique_lock<std::mutex> lk(g_mu);
                const auto now = GetTickCount64();
                if (now < next_ask_) g_cv.wait_for(lk, std::chrono::milliseconds(next_ask_ - now), [] { return g_quit.load(); });
                if (g_quit || !g_on || !g_online) return;   // (asked again later: nothing was saved)
            }
            std::string body;
            const unsigned long status = g_set.get(url, body, g_quit);
            next_ask_ = GetTickCount64() + g_set.pace_ms;
            if (g_quit) return;
            if (status != 200 || !genre_answer(body, who, song ? len : 0, genre)) {
                const bool many = status == 403 || status == 429;
                no_answer_ = std::min(no_answer_ + 1, 6);
                const bool rest = many && no_answer_ >= 4;
                next_ask_ += rest ? g_set.rest_ms : (unsigned long long)g_set.pace_ms << no_answer_;
                if (g_set.log && (rest || no_answer_ == 1))
                    g_set.log("songs: no genre answer (%lu); asking again in %llu s", status, (next_ask_ - GetTickCount64()) / 1000);
                if (rest) no_answer_ = 0;   // rested: a few tries again
                look_.push_back(j);
                return;
            }
            no_answer_ = 0;
            if (!song) artists_[name.artist] = genre;
            if (!genre.empty()) break;
        }
        e.genre = genre;
        e.from = genre.empty() ? 'n' : 'o';
        e.asked = time(nullptr);
        save(j.song, e);
    }
};

} // namespace

// ---- tempo ---------------------------------------------------------------------------------

struct TempoFinder::In {
    BeatTracker beat;
    double at = 0;                 // place in the song, in its own frames, of the next 48 kHz frame
    unsigned long long fed = 0;    // 48 kHz frames so far
    float left = 0, right = 0;     // the frame before the piece
    double base = 0;               // frames before the piece
    std::vector<float> heard;      // the tempo, once a second
};
TempoFinder::TempoFinder() : in_(std::make_unique<In>()) {}
TempoFinder::~TempoFinder() = default;

bool TempoFinder::add(const int16_t* pcm, size_t frames, unsigned channels, unsigned rate)
{
    In& t = *in_;
    if (!frames || !channels || !rate) return true;
    const double step = rate / BeatTracker::kRate;
    const auto frame = [&](long long i, float& l, float& r) {
        if (i < 0) { l = t.left; r = t.right; return; }
        const int16_t* p = pcm + (size_t)i * channels;
        l = p[0] / 32768.f;
        r = p[channels > 1 ? 1 : 0] / 32768.f;
    };
    // Between frame i and i + 1 of the piece (-1 = the last one of the piece before).
    for (;; t.at += step) {
        const double x = t.at - t.base - 1.0;
        const long long i = (long long)std::floor(x);
        if (i + 1 >= (long long)frames) break;
        const float f = float(x - double(i));
        float l0, r0, l1, r1;
        frame(i, l0, r0);
        frame(i + 1, l1, r1);
        t.beat.sample(l0 + (l1 - l0) * f, r0 + (r1 - r0) * f);
        if (++t.fed % (unsigned)BeatTracker::kRate == 0) {
            const Beat b = t.beat.at((double)t.beat.frame());
            t.heard.push_back(b.ok && b.clear >= kClear ? b.bpm : 0.f);
        }
    }
    frame((long long)frames - 1, t.left, t.right);
    t.base += (double)frames;
    return t.fed < kListen * BeatTracker::kRate;
}

int TempoFinder::bpm() const
{
    // The first seconds are guesses. After them most of the song has to agree.
    const auto& h = in_->heard;
    if (h.size() < 20) return 0;
    std::vector<float> v(h.begin() + (h.size() >= 40 ? 20 : 10), h.end());
    std::sort(v.begin(), v.end());
    const float mid = v[v.size() / 2];
    if (mid <= 0) return 0;
    const auto same = std::count_if(v.begin(), v.end(), [&](float x) { return std::fabs(x - mid) < mid * 0.015f; });
    return same * 10 >= (long long)v.size() * 7 ? (int)std::lround(mid) : 0;
}

// ---- looking a song up ---------------------------------------------------------------------

SongName song_name(const std::string& title, const std::string& artist)
{
    SongName n{no_brackets(title), trim(artist)};
    for (const char* tail : {" - Topic", "VEVO"}) {
        const size_t k = strlen(tail);
        if (n.artist.size() > k && n.artist.compare(n.artist.size() - k, k, tail) == 0) n.artist = trim(n.artist.substr(0, n.artist.size() - k));
    }
    if (const size_t bar = n.title.find(" | "); bar != std::string::npos && bar) n.title = trim(n.title.substr(0, bar));
    if (const size_t dash = n.title.find(" - "); dash != std::string::npos && dash) {
        const std::string l = trim(n.title.substr(0, dash)), r = trim(n.title.substr(dash + 3));
        const std::wstring words = L" " + plain(r) + L" ";
        bool version = false;   // "Song - 2011 Remaster"
        for (const wchar_t* w : {L" remaster ", L" remastered ", L" live ", L" version ", L" edit ", L" mix ", L" remix ", L" mono ", L" stereo ", L" from "})
            version |= words.find(w) != std::wstring::npos;
        if (version && !holds(plain(l), plain(n.artist))) n.title = l;
        else if (!l.empty() && !r.empty()) { n.artist = l; n.title = r; }   // (the channel can be a label's)
    }
    n.title = no_guests(n.title);
    n.artist = no_guests(n.artist);
    if (const size_t more = n.artist.find(", "); more != std::string::npos && more) n.artist = n.artist.substr(0, more);
    return n;
}

std::string genre_url(const SongName& name, const char* country)
{
    const std::string term = name.artist.empty() || name.title.empty() ? name.artist + name.title : name.artist + " " + name.title;
    if (plain(name.title.empty() ? name.artist : name.title).empty()) return {};
    static const char hex[] = "0123456789ABCDEF";
    std::string q;
    for (unsigned char c : term) {
        if (c < 0x80 && isalnum(c)) q += (char)c;
        else if (c == ' ') q += '+';
        else { q += '%'; q += hex[c >> 4]; q += hex[c & 15]; }
    }
    return "https://itunes.apple.com/search?media=music&entity=song&limit=25&country=" + std::string(country) + "&term=" + q;
}

bool genre_answer(const std::string& text, const SongName& name, double len_s, std::string& genre)
{
    genre.clear();
    json::Json root;
    json::JsonParser ps{text.data(), text.data() + text.size()};
    if (!ps.value(root)) return false;
    const json::Json* list = root.get("results");
    if (!list || list->kind != json::Json::Arr) return false;
    const std::wstring title = plain(name.title), artist = plain(name.artist);
    const bool arabic = has_arabic(name.artist);
    int best = 0;
    std::map<std::string, int> by_artist;   // what the artist mostly makes, when the song itself isn't there
    for (const auto& r : list->arr) {
        std::string g = r.s("primaryGenreName");
        for (char& c : g) if ((unsigned char)c < 0x20) c = ' ';
        if (g.empty() || g == "Music" || g.size() > 64) continue;
        const std::string track = r.s("trackName");
        const std::wstring t = plain(song_name(track, {}).title), whole = plain(track), a = plain(r.s("artistName"));
        const double ms = r.n("trackTimeMillis"), off = len_s > 0 && ms > 0 ? std::fabs(ms / 1000 - len_s) : 1e9;
        const bool letters = !artist.empty() && has_arabic(r.s("artistName")) != arabic;   // written in other letters there
        const int sounds = letters ? sounds_same(a, artist) : 0;
        int same_title = title.empty() ? 0 : t == title || whole == title ? 2 : holds(t, title) ? 1 : 0;
        if (!same_title && has_arabic(track) != has_arabic(name.title)) same_title = sounds_same(t, title) == 2;
        const bool same_artist = holds(a, artist) || sounds == 2 || (sounds == 1 && (same_title || title.empty()));
        if (same_artist) ++by_artist[g];
        // Two of three: the artist, the title, the length. A video can be a bit longer than the song, so an artist that
        // is only written in other letters there gets more room than another artist.
        const bool is = same_artist ? same_title || off <= 2 : same_title == 2 && off <= (letters ? 8 : 3);
        const int score = !is ? 0 : same_title * 2 + same_artist * 3 + (off <= 3 ? 2 : off <= 15 ? 1 : 0);
        if (score > best) { best = score; genre = g; }
    }
    if (genre.empty())
        for (const auto& [g, n] : by_artist)
            if (genre.empty() || n > by_artist[genre]) genre = g;
    return true;
}

// ---- start and stop ------------------------------------------------------------------------

void song_info_start(SongInfoSetup setup)
{
    song_info_stop();
    g_set = std::move(setup);
    g_quit = false;
    g_thread = std::thread([] { Worker().run(); });
}

void song_info_stop()
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_quit = true;
    }
    g_cv.notify_all();
    if (g_thread.joinable()) g_thread.join();
    std::lock_guard<std::mutex> lk(g_mu);
    g_lists.clear();
    g_now = {};
    g_facts = std::make_shared<const SongFacts>();
}

void song_info_use(bool on, bool online)
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_on == on && g_online == online) return;
        g_on = on;
        g_online = online;
        ++g_change;
    }
    g_cv.notify_all();
}

void song_info_want(const std::vector<SongList>& lists, const SongNow& now)
{
    {
        std::lock_guard<std::mutex> lk(g_mu);
        const bool same = g_now.song == now.song && std::equal(lists.begin(), lists.end(), g_lists.begin(), g_lists.end(),
            [](const SongList& a, const SongList& b) { return a.tracks == b.tracks && a.files == b.files; });
        if (same) return;
        g_lists = lists;
        g_now = now;
        ++g_change;
    }
    g_cv.notify_all();
}

std::shared_ptr<const SongFacts> song_facts()
{
    std::lock_guard<std::mutex> lk(g_mu);
    return g_facts;
}

} // namespace fm
