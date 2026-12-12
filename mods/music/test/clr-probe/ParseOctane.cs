// Stand-in for the game's ParseOctane.dll (a .NET assembly): the address slot, between its
// neighbouring strings, stored verbatim in the image as array initializer data.
// Compiled on the Windows CI with .NET Framework's csc.exe (see mod-music.yml).
namespace ParseOctane {
public static class Slot {
  public static readonly byte[] Bytes = { 115, 121, 115, 116, 101, 109, 0, 0, 104, 116, 116, 112, 115, 58, 47, 47, 112, 97, 114, 115, 101, 97, 112, 105, 46, 98, 97, 99, 107, 52, 97, 112, 112, 46, 99, 111, 109, 0, 0, 0, 85, 115, 101, 114, 0 };
}
}
