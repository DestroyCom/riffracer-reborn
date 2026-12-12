// Portable parts of the relay (no Windows calls): unit-tested natively.
#pragma once

#include <string>

namespace mod::network {

// Rewrites the Parse file URLs of a JSON answer ({"__type":"File","url":...} anywhere, and the
// {"name","url"} answer of an upload) to http://127.0.0.1:<port>/_file?u=<encoded URL>, so that
// the game fetches files through the relay. Anything else, and non-JSON bodies, are unchanged.
std::string rewriteFileUrls(const std::string& body, unsigned port);

std::string percentEncode(const std::string& s);

}  // namespace mod::network
