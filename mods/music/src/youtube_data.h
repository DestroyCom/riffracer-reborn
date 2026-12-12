// YouTube source: platform-independent data (yt-dlp output, names, stored files, command
// lines). Builds natively for the unit tests; the Windows plumbing is in youtube_source.cpp.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mod::youtube {

struct Video {
  std::string id;       // YouTube video id (may start with "-")
  std::string title;    // UTF-8
  std::string channel;  // UTF-8, may be empty
  double duration = 0;  // seconds
};

struct Listing {
  std::string title;  // playlist or video title, empty for a search
  std::vector<Video> videos;
};

// A YouTube video id: 1 to 64 characters among A-Z a-z 0-9 _ - (it names a file).
bool validId(const std::string& id);

// Reads the output of `yt-dlp --flat-playlist -J` (search, playlist or single video). Live
// streams, upcoming streams, entries without a duration and invalid ids are dropped.
bool parseListing(const std::string& ytdlpJson, Listing& out, std::string& error);

// Id of the video a YouTube address points to (youtube.com/watch?v=, /shorts/, /live/,
// /embed/, youtu.be/, m. and music. hosts, with or without https://), else "".
std::string videoIdFromUrl(const std::string& text);
// True when `text` is a YouTube address with a playlist (a list= parameter).
bool isPlaylistUrl(const std::string& text);
// Address yt-dlp is given for a video: https://www.youtube.com/watch?v=<id>.
std::string videoUrl(const std::string& id);

// "<Channel> - <Title>.mp3" (no channel: "<Title>.mp3"), valid on Windows.
std::wstring fileName(const Video& v);
// "NN - <Channel> - <Title>.mp3": position from 0, 2 digits, 3 when `count` is above 99.
std::wstring playlistFileName(const Video& v, size_t position, size_t count);
// Size announced to the game before the download: duration × 24,000 bytes (192 kbit/s MP3).
uint64_t estimatedSize(const Video& v);

// Stored search or playlist results: "#<storedAtUnix>\t<title>" then one indexLine per video.
std::string serializeVideos(int64_t storedAtUnix, const std::string& title, const std::vector<Video>& videos);
bool parseStoredVideos(const std::string& text, int64_t& storedAtUnix, std::string& title,
                       std::vector<Video>& videos);

// Line of index.tsv (fetched songs): "id\tchannel\ttitle\tduration\n"; tabs and line
// breaks inside the fields become spaces.
std::string indexLine(const Video& v);
// Reads index.tsv: malformed lines are skipped, the last line of an id wins.
std::vector<Video> parseIndex(const std::string& text);

// Hash of `fileName` in a checksum list ("<hash>  <name>" or "<hash> *<name>"), lowercase;
// empty when absent.
std::string sha256For(const std::string& sumsFile, const std::string& fileName);

// Quotes one argument for a Windows command line (the rules of CommandLineToArgvW).
std::wstring quoteArg(const std::wstring& arg);

// Watch URL of a video: ids starting with "-" are never passed as bare arguments.
std::string watchUrl(const std::string& id);

// Command line that fetches a video as a 192 kbit/s MP3 named after `outputTemplate`, with
// its ID3 tags: artist and title (from "Artist - Title" video titles, else from YouTube's
// music data or the channel), without "(Official Video)" and the like, nor the description.
// The game identifies a song by its tags.
std::wstring fetchCommand(const std::wstring& ytdlp, const std::wstring& toolsDir, const std::wstring& outputTemplate,
                          const std::string& id);

// Start of an MP3 file (its first 64 KB) holds an ID3v2 tag with an artist (TPE1 frame).
// Songs fetched before the tags were written have none: they are fetched again.
bool hasArtistTag(const std::string& head);

// Placeholder folders shown in a search or playlist while its results are fetched in the
// background, or after a failure (details in the log). French when `french`.
inline std::wstring pendingFolderName(bool french) {
  return french ? L"Recherche en cours - revenez dans un instant" : L"Searching - come back in a moment";
}
// Only entry of YouTube\Search\New search: the search is typed in the settings page.
inline std::wstring browserFolderName(bool french) {
  return french ? L"Saisir la recherche dans le navigateur" : L"Type the search in the web browser";
}
inline std::wstring failedFolderName(bool french) {
  return french ? L"Echec de la recherche - voir riffracer-reborn.log" : L"Search failed - see riffracer-reborn.log";
}

}  // namespace mod::youtube
