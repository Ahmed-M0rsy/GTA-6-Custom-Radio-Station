// jellyfin.hpp  --  music from a Jellyfin server on the Custom station (no game code here).
//
// The server's music playlists (or all its music) become music sources on Custom. Their songs are downloaded
// from the server as they come up (the playing one and the next) into cache\jellyfin and play like local
// files: same decoders, same loudness evening-out, same sound through the game. Songs in a format the mod
// can't decode are converted to MP3 by the server.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "server_music.hpp"

namespace fm {

struct JellyfinConfig {
    std::wstring dir;       // plugins\gta6-custom-radio (songs are kept in cache\jellyfin)
    std::string server;     // e.g. http://192.168.1.20:8096
    std::string username;   // whose music and playlists (with api_key: optional, the first user otherwise)
    std::string password;   // to log in as username; none of these three is ever written to the log
    std::string api_key;    // instead of the password: a key made in Dashboard > API Keys
    int cache_mb = 2048;    // song cache size limit
    int retry_s = 30;       // between tries when the server doesn't answer (not in jellyfin.txt)
    bool on() const { return !server.empty() && (!api_key.empty() || !username.empty()); }
};

extern const char kDefaultJellyfin[];
// The text of jellyfin.txt: the settings, and the sources asked for (playlist names, "library", "*"; "*" when
// none is given).
JellyfinConfig jellyfin_parse(const std::string& text, std::vector<std::string>* sources = nullptr);

// wanted: the sources asked for in jellyfin.txt: a playlist's name, "library" (all the music), "*" (every music
// playlist). on_list(index, name, tracks, playlist id) runs on Jellyfin's thread: index = the entry of `wanted`
// it answers, or -1 for a playlist found through "*" (a new source to add). An empty list = it couldn't be read.
void jellyfin_start(LogFn log, const JellyfinConfig& cfg, std::vector<std::string> wanted,
                    std::function<void(int, std::string, std::vector<YtTrack>, std::string)> on_list);
void jellyfin_stop();

// Jellyfin songs share YouTube's track list type; their ids start with "jellyfin-".
SongCache& jellyfin_songs();

// What the mod's own decoders play, by Jellyfin's container (can be a list: "mov,mp4,m4a") and codec names;
// empty = have the server convert it to MP3.
std::string jellyfin_extension(const std::string& container, const std::string& codec);

} // namespace fm
