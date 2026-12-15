#if SESSION_TEST
// SPDX-License-Identifier: GPL-3.0-only
// Headless, self-contained test. The named module is an empty C# fixture.
using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
using NuanNuanShape;

internal static class StudioSessionTests
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr LoadLibraryW(string path);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandleW(string path);
    [DllImport("kernel32.dll")]
    private static extern bool GetFileInformationByHandle(SafeFileHandle handle, [Out] uint[] data);
    [DllImport("kernel32.dll")]
    private static extern bool GetProcessTimes(IntPtr process, out ulong created, out ulong exited, out ulong kernel, out ulong user);
    [DllImport("kernel32.dll")]
    private static extern uint GetCurrentProcessId();

    private static void Check(bool ok, string name)
    {
        if (!ok) throw new Exception("FAIL " + name);
        Console.WriteLine("PASS " + name);
    }

    private static void Reject(string root, string name)
    {
        try { using (GameProcess p = GameProcess.FindUnique(root)) { } }
        catch (IOException) { Check(true, name); return; }
        throw new Exception("Unexpected connection " + name);
    }

    private static int Main(string[] args)
    {
        try {
            string root = Path.GetFullPath(args[0]);
            string path = Path.Combine(root, "mods", "NuanNuanRuntime.dll");
            string other = Path.Combine(root, "other");
            Directory.CreateDirectory(Path.Combine(other, "mods"));
            File.Copy(path, Path.Combine(other, "mods", "NuanNuanRuntime.dll"));
            var info = new uint[13];
            using (FileStream f = File.OpenRead(path))
                Check(GetFileInformationByHandle(f.SafeFileHandle, info), "marker file identity");
            ulong created, exited, kernel, user;
            Check(GetProcessTimes(new IntPtr(-1), out created, out exited, out kernel, out user), "own creation time");
            uint pid = GetCurrentProcessId();
            Reject(root, "no section");
            using (var map = MemoryMappedFile.CreateNew(GameProcess.SessionName(info[7], info[11], info[12]), 40))
            using (var view = map.CreateViewAccessor()) {
                uint[] words = { 0x31534e4e, 1, pid, (uint)created, (uint)(created >> 32), info[7], info[11], info[12], 1, 1 };
                view.WriteArray(0, words, 0, words.Length);
                Reject(root, "forged section with unloaded module");
                view.Write(36, (uint)(GetModuleHandleW(null).ToInt64() >> 16));
                Reject(root, "main module excluded");
                IntPtr marker = LoadLibraryW(path);
                Check(marker != IntPtr.Zero, "empty offline marker loaded by test");
                words[9] = (uint)(marker.ToInt64() >> 16);
                view.Write(36, words[9]);
                using (var verified = GameProcess.FindUnique(root))
                    Check(verified.Id == pid && verified.CreationFileTime == created && !verified.HasExited, "current module and PID");
                Reject(other, "different deployment");
                string[] fields = { "magic", "version", "PID", "time low (PID reuse)", "time high", "volume", "index high", "index low", "not ready", "module" };
                for (int i = 0; i < words.Length; ++i) {
                    view.Write(4L * i, i == 2 ? 0u : words[i] ^ 1u);
                    Reject(root, fields[i]);
                    view.Write(4L * i, words[i]);
                }
                using (var current = GameProcess.FindUnique(root)) {
                    view.Write(32, 0u);
                    Check(current.HasExited, "revoke active session");
                    view.Write(32, 1u);
                    view.Write(12, words[3] ^ 1u);
                    Check(current.HasExited, "same PID, changed binding");
                }
            }
            return 0;
        } catch (Exception e) { Console.Error.WriteLine(e); return 1; }
    }
}
#endif
