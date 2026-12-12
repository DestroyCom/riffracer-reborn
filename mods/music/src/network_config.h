// Portable parts of the relay (no Windows calls): unit-tested natively.
#pragma once

#include <string>
#include <vector>

namespace mod::network {

// [network] in riffracer-reborn.ini.
struct NetworkSettings {
  bool enabled = true;
  unsigned port = 5146;
  std::vector<std::wstring> servers;  // in order of preference
  bool offline = true;                // offline server when no server answers
  bool offlineOnly = false;           // offline server even if a server answers
};

// Answer of GET <server>/classes/Version at launch.
struct ProbeResult {
  bool sent = false;  // a response was received
  unsigned status = 0;
  std::string body;
};

// True when the answer comes from a Parse server (200 with a JSON "results" array).
bool answered(const ProbeResult& probe);

// Server used for the session: index in `settings.servers`, -1 for the offline server,
// -2 when the game keeps its own server (none answers and the offline server is off).
// `probes` has one entry per server, in the same order.
int chooseServer(const NetworkSettings& settings, const std::vector<ProbeResult>& probes);

// Rewrites the Parse file URLs of a JSON answer ({"__type":"File","url":...} anywhere, and the
// {"name","url"} answer of an upload) to http://127.0.0.1:<port>/_file?u=<encoded URL>, so that
// the game fetches files through the relay. Anything else, and non-JSON bodies, are unchanged.
std::string rewriteFileUrls(const std::string& body, unsigned port);

std::string percentEncode(const std::string& s);
// Percent-decoding of a URL part; `plus` turns "+" into a space (query strings).
std::string percentDecode(const std::string& s, bool plus);

}  // namespace mod::network
