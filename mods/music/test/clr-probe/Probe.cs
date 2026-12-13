// Proof that the .NET runtime loads the mod's copy of ParseOctane.dll: the mod is loaded
// first (as the game loads it), then the first use of ParseOctane makes the CLR open the
// assembly. Prints the address read from the assembly; exit code 0 when it is the relay's.
using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;

static class Probe {
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern IntPtr LoadLibraryW(string name);

  [MethodImpl(MethodImplOptions.NoInlining)]
  static string Address() {
    byte[] slot = ParseOctane.Slot.Bytes;
    int start = 8, end = start;
    while (end < start + 32 && slot[end] != 0) end++;
    return Encoding.ASCII.GetString(slot, start, end - start);
  }

  // In a method of its own: Main would otherwise load the assembly when it is compiled.
  [MethodImpl(MethodImplOptions.NoInlining)]
  static string LoadFirst() {
    return typeof(ParseOctane.Slot).Assembly.GetName().Name;
  }

  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
  static extern IntPtr GetModuleHandleW(string name);

  static int Main(string[] args) {
    // --loaded: ParseOctane.dll is loaded before the mod, as in some setups of the game (the
    // assembly is loaded, its data not read yet): the mod then patches it in memory.
    bool loaded = args.Length > 0 && args[0] == "--loaded";
    if (loaded) {
      Console.WriteLine("ParseOctane loaded first: " + LoadFirst() +
                        (GetModuleHandleW("ParseOctane.dll") != IntPtr.Zero ? " (mapped as a module)" : " (not a module)"));
    }
    if (LoadLibraryW("xinput1_3.dll") == IntPtr.Zero) {
      Console.WriteLine("FAIL - mod DLL not loaded (" + Marshal.GetLastWin32Error() + ")");
      return 2;
    }
    string address = Address();
    string expected = "http://127.0.0.1:5146";
    bool ok = address == expected;
    Console.WriteLine((ok ? "ok   - " : "FAIL - ") + "the CLR reads ParseOctane.dll's address: " + address);
    return ok ? 0 : 1;
  }
}
