// SPDX-License-Identifier: GPL-3.0-only
// Runs in its own process without a host, title, profile or native mod loader.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Threading;

static class ColdLoad
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
    [DllImport("kernel32.dll", ExactSpelling = true)]
    static extern IntPtr GetProcAddress(IntPtr module, string name);
    delegate uint Marker();

    static int Main()
    {
        string root = AppDomain.CurrentDomain.BaseDirectory;
        Directory.SetCurrentDirectory(root);
        string path = Path.Combine(root, @"mods\NuanNuanRuntime.dll");
        var module = LoadLibraryExW(path, IntPtr.Zero, 0x800); // SYSTEM32 for dependencies
        if (module == IntPtr.Zero) throw new System.ComponentModel.Win32Exception();
        var marker = (Marker)Marshal.GetDelegateForFunctionPointer(GetProcAddress(module, "NuanNuanStudioCoreV1"), typeof(Marker));
        if (marker() != 1) return 1;
        string log = Path.Combine(root, @"mods\nuannuan-face.log");
        string report = "";
        for (int retry = 0; retry < 60; ++retry) {
            Thread.Sleep(50);
            if (!File.Exists(log)) continue;
            using (var file = new FileStream(log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            using (var text = new StreamReader(file)) report = text.ReadToEnd();
            if (report.Contains("[StudioCore/wait]")) break;
        }
        if (!report.Contains("[StudioCore/wait]") || report.Contains("loader.ready")) return 2;
        using (var process = Process.GetCurrentProcess()) {
            string test = typeof(ColdLoad).Assembly.Location;
            string windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows) + "\\";
            foreach (ProcessModule m in process.Modules) {
                string file = Path.GetFullPath(m.FileName);
                if (String.Equals(file, test, StringComparison.OrdinalIgnoreCase) ||
                    String.Equals(file, path, StringComparison.OrdinalIgnoreCase)) continue;
                if (!file.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) ||
                    !file.StartsWith(windows, StringComparison.OrdinalIgnoreCase)) {
                    Console.Error.WriteLine("Unexpected external library: " + m.ModuleName);
                    return 4;
                }
            }
            try {
                using (MemoryMappedFile.OpenExisting(@"Local\NuanNuanLiveMakeupV2_" + process.Id)) return 5;
            } catch (FileNotFoundException) {}
        }
        if (Directory.Exists(Path.Combine(root, "NuanNuanNpcReader")) ||
            Directory.GetFiles(Path.Combine(root, "mods")).Length != 2) return 6;
        Console.WriteLine("PASS isolated release DLL loaded, marker 1, system dependencies only, waiting for title, no reader data or live session.");
        return 0;
    }
}
