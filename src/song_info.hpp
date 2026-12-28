// song_info.hpp  --  the genre and the tempo (beats per minute) of your songs, for the phone page.
//
// Tempo: worked out on this PC from the first 100 s of a song (the beat finder of the club lights, beat_track.hpp).
// YouTube and server songs get theirs once they are downloaded.
// Genre: the file's own tag. Songs without one are looked up in Apple's iTunes Search by title and artist, only with
// song_genres=1: YouTube itself only says "Music".
//
// Everything is found once, on one low-priority thread, and kept in song-info.txt in the data folder. The thread rests
// while the phone page is off: nothing else shows these.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "youtube.hpp"

namespace fm {

using LogFn = void (*)(const char* fmt, ...);

struct SongFact { std::string genre; int bpm = 0; };                 // "" / 0 = not known
using SongFacts = std::unordered_map<std::wstring, SongFact>;        // by file, or YouTube / server id

// Takes a song's sound piece by piece; false = enough.
using SongSink = std::function<bool(const int16_t* pcm, size_t frames, unsigned channels, unsigned rate)>;

struct SongInfoSetup {
    LogFn log = nullptr;
    std::wstring dir;
    // Whether this YouTube / server song is downloaded.
    std::function<bool(const std::wstring& id)> downloaded;
    // Decodes a song from its start until the sink has enough. False if it can't be read.
    std::function<bool(const std::wstring& song, bool file, const SongSink& sink)> decode;
    // GET: the HTTP status, 0 = no answer. Gives up when quit is set.
    std::function<unsigned long(const std::string& url, std::string& body, const std::atomic<bool>& quit)> get;
    int pace_ms = 4000;      // between two look-ups: Apple allows about 20 a minute
    int rest_ms = 600000;    // after "too many" four times in a row (a single one means little)
};

struct SongNow { std::wstring song; std::string title, artist; double len_s = 0; };

void song_info_start(SongInfoSetup setup);
void song_info_stop();
// on: work at all (the phone page is on). online: genres may be looked up.
void song_info_use(bool on, bool online);
// The songs to find out about, the first list first, and before them the one playing. Cheap when nothing changed.
void song_info_want(const std::vector<SongList>& lists, const SongNow& now);
// What is known. The same pointer until something is added.
std::shared_ptr<const SongFacts> song_facts();

// ---- the parts, for the tests ----

// The tempo of a song's sound: whole beats per minute (70-146: faster songs count as half), 0 = no steady beat.
class TempoFinder {
public:
    TempoFinder();
    ~TempoFinder();
    bool add(const int16_t* pcm, size_t frames, unsigned channels, unsigned rate);   // false = enough
    int bpm() const;
private:
    struct In;
    std::unique_ptr<In> in_;
};

struct SongName { std::string title, artist; };
// What to look a song up as: "Artist - Song (Official Video)" from "ArtistVEVO" is Song by Artist.
SongName song_name(const std::string& title, const std::string& artist);
// The address to ask (without a title: for the artist's songs); empty = nothing to ask with.
std::string genre_url(const SongName& name, const char* country);
// The genre in iTunes Search's answer, "" = the song isn't in it. False: not an answer.
bool genre_answer(const std::string& json, const SongName& name, double len_s, std::string& genre);

} // namespace fm
