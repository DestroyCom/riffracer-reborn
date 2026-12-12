// SHA-256 of the audio file on the game's tracks (portable part, unit-tested natively).
// Every track the game creates carries "AudioSha256". Lookups of untagged songs (no artist)
// also ask for it, so two different untagged songs with the same file name no longer share
// a leaderboard (ReRiff's rule).
#pragma once

#include <functional>
#include <string>

namespace mod::trackhash {

// Create body of a Track with "AudioSha256" added (an existing value is kept).
std::string addAudioHash(const std::string& createBody, const std::string& sha);

// Track lookup ("where" JSON) with "AudioSha256" added when it looks a song up by its title
// (TitleStripped or Title) and has no artist or an empty one. Anything else is unchanged.
std::string lookupWithHash(const std::string& whereJson, const std::string& sha);

// Applies both rules to a request of the game to /classes/Track (GET with "where" in the
// query string, POST with "_method":"GET", POST create). `sha` is called at most once, only
// when the request needs it; an empty result leaves the request unchanged.
void applyToRequest(const std::string& method, const std::string& path, std::string& query, std::string& body,
                    const std::function<std::string()>& sha);

}  // namespace mod::trackhash
