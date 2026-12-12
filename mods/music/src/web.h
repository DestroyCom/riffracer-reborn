// Settings page of the music mod, served by the mod itself on this PC only
// (http://127.0.0.1:<port>/, [web] port in the ini) while the game runs. It replaces
// in-game windows: the game waits for every window it opens, a web page never makes it wait.
#pragma once

namespace mod::web {

// Starts listening, on a thread of its own (the port is logged).
void start();

enum class Page { Settings, Search };

// Opens the page in the default web browser ([web] browser=1), without waiting. Not opened
// again within 15 seconds: the game lists a folder several times in a row.
void openPage(Page page);

}  // namespace mod::web
