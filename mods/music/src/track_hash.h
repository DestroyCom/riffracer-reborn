// SHA-256 of the audio file on the game's tracks (portable part, unit-tested natively).
// Every track the game creates carries "AudioSha256". Lookups of untagged songs (no artist)
// only keep the tracks of the same file, so two different untagged songs with the same file
// name no longer share a leaderboard (ReRiff's rule). Tracks without a hash (created before,
// or without the mod) still match, so their leaderboards stay reachable. The lookup itself is
// sent unchanged: the results are filtered, which works with any server.
// Riff Racer itself always sends an artist in its Track lookups (seen in game), so the filter
// only serves other clients that look tracks up without one.
#pragma once

#include <functional>
#include <string>

namespace mod::trackhash {

// Create body of a Track with "AudioSha256" added (an existing value is kept).
std::string addAudioHash(const std::string& createBody, const std::string& sha);

// Lookup results ({"results":[...]}) of an untagged song: the tracks whose "AudioSha256" is
// another file's dropped, those of this file first, then those without a hash. Anything that is
// not such a body is returned unchanged.
std::string filterLookup(const std::string& responseBody, const std::string& sha);

// Applies the rules to a request of the game to /classes/Track (GET with "where" in the query
// string, POST with "_method":"GET", POST create): a create gains the hash; for a lookup of an
// untagged song, returns the hash to pass to filterLookup with the response. `sha` is called at
// most once, only when the request needs it; an empty result leaves everything unchanged.
std::string applyToRequest(const std::string& method, const std::string& path, const std::string& query,
                           std::string& body, const std::function<std::string()>& sha);

}  // namespace mod::trackhash
