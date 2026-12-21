// Stand-in for a ParseOctane.dll that the game loads before the mod (a module of the
// process): its address slot between the neighbouring strings, in read-only data, read
// through an export. Used by the harness's --loaded run (see mod-music.yml).
extern "C" __declspec(dllexport) const char* ServerAddress();

// "system\0\0", the 32-byte slot, "User\0" (as in the game's file, see src/parse_octane.cpp).
__attribute__((used)) static const char kData[] = "system\0\0"
                                                  "https://parseapi.back4app.com\0\0\0"
                                                  "User";

const char* ServerAddress() { return kData + 8; }
