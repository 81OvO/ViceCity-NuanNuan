// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Security.Cryptography;

internal static class Versions
{
    internal const string GameHash = "E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993";
    internal const string GameName = "Xbox 1.0.2.1 (1794606036)";
    internal const string Support = "手动选择工作台安装位置与游戏目录。支持的游戏为 " + GameName + "。";
    internal const string Advice = "撤销请使用原工作台包、原运行目录和原游戏目录。升级前请用原管理器完成恢复并逐层撤销。";

    internal static string Classify(string gameHash)
    {
        if (String.IsNullOrEmpty(gameHash)) return "MISSING";
        return gameHash == GameHash ? "SUPPORTED" : "UNKNOWN";
    }

    static string Digest(Stream input)
    {
        using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(input)).Replace("-", "");
    }

    static string TextDigest(string text)
    {
        using (var input = new MemoryStream(Encoding.UTF8.GetBytes(text))) return Digest(input);
    }

    // Only invoked while reading an NN2 record. Reconstruct the original record
    // preimage from the stored identifier. These historical constants cannot
    // qualify any executable, change the game check, or enter new NN3 records.
    static bool ReadNN2(string stored, string suffix)
    {
        string id = stored.Split('|')[0];
        string historical;
        switch (id)
        {
            case "livecore-1":
                historical = "F2B06D8BCC588EC130666E1B19244B726EBD2D172A4820AAA7F4288450E1C41D";
                break;
            case "livecore-1-073":
                historical = "B5D150E3F97633A6B64A05BA97E9824BAB82CC91BC17BD7743F9A9AC42DFCDCB";
                break;
            default: return false;
        }
        const string originalGame = "E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993";
        return stored == id + "|" + TextDigest(String.Join("\n",id,historical,originalGame,suffix));
    }

    // v1.0.1 retained metadata only.
    internal static readonly Dictionary<string,string> Release101 = new Dictionary<string,string>{
{@"Studio\人物版本\roles.json","334B1FC5C79382A98F0B3FF1E47BDDF256496E7559CF2D132D39A4629899606C"},
{@"Studio\人物版本\Studio\NuanNuanRuntime.dll","2B02F8243A7E76B415EDDCE9111BD5AEF3DE49C03CF145B44343B00E0BC73C5E"},
{@"Studio\人物版本\NuanNuan038Palette.ps1","776A87928A3B057D572DCD42901B1D7820A583F0AFCC643B80EC441069EE81E1"},
{@"Studio\人物版本\NuanNuanRole.Common.ps1","A341CAA8BBCB335DDA2E6A7D19A603A48C8895C765D510DD841B3BE4F35231F2"},
{@"Studio\人物工作台\Apply.ps1","9743520107AFE7E2C49CFACA74695582AF85A45698D06E46FFEEA48119934B75"},
{@"Studio\人物工作台\Palette.ps1","D499EF96A62890620AF6EAAE69120B57586C59019302E0084184A4079535890D"},
{@"Studio\人物工作台\Studio.Common.ps1","70A60373A5AD96AC3352671714B2548CF0BE7653F291CCB7BF151F80635595E9"},
{@"Studio\人物工作台\NuanNuanStudio.exe","B53B420B21227638E99CDCFAB5886BEA5C8627254A53BB449CD0AC1D6DEE9BF3"},
{@"Studio\mods\NuanNuanRuntime.dll","2B02F8243A7E76B415EDDCE9111BD5AEF3DE49C03CF145B44343B00E0BC73C5E"},
};

    // v1.0.0 retained metadata only.
    internal static readonly Dictionary<string,string> Release100 = new Dictionary<string,string>{
{@"Studio\人物版本\roles.json","06B68FA4B3A4D8FC216CF424125DA6A31ADB453EB2CD0461A044F0066A3C3F1A"},
{@"Studio\人物版本\Studio\NuanNuanRuntime.dll","CC5CC06279289D434F8EE266C0E73BA100581B711883AAA62C5E7B4387F597B7"},
{@"Studio\人物版本\NuanNuan038Palette.ps1","776A87928A3B057D572DCD42901B1D7820A583F0AFCC643B80EC441069EE81E1"},
{@"Studio\人物版本\NuanNuanRole.Common.ps1","A341CAA8BBCB335DDA2E6A7D19A603A48C8895C765D510DD841B3BE4F35231F2"},
{@"Studio\人物工作台\Apply.ps1","D2834BB5FCBEFD6D77519D1231AF9EB399EBDC483895E0CE94D5C9DBD70F23F5"},
{@"Studio\人物工作台\Palette.ps1","CC676F1862EC1CF13FFA57EADF034364C72078002EB3A2CE32CF7872C540D903"},
{@"Studio\人物工作台\Studio.Common.ps1","70A60373A5AD96AC3352671714B2548CF0BE7653F291CCB7BF151F80635595E9"},
{@"Studio\人物工作台\NuanNuanStudio.exe","3253494BBFF6C05348309EE76E5EECE04581D3F8718231C4E489AD28DB3A0C63"},
{@"Studio\mods\NuanNuanRuntime.dll","CC5CC06279289D434F8EE266C0E73BA100581B711883AAA62C5E7B4387F597B7"},
};

    // NN-006. Only use the old nine-file digest to verify retained metadata.
    // Active history, pending operations and payload writes use Manifest.Files.
    internal static readonly Dictionary<string,string> PreviousFiles = new Dictionary<string,string> {
        {@"Studio\人物版本\roles.json", "3AA934C94170B07D13989FA1C3193516CF4ECFB34A51D9F02E3F5EC7B9823296"},
        {@"Studio\人物版本\Studio\NuanNuanRuntime.dll", "1FFB694534589B21384D4243EFF5D55CDBAED9D695FC64695587A705708CCA64"},
        {@"Studio\人物版本\NuanNuan038Palette.ps1", "776A87928A3B057D572DCD42901B1D7820A583F0AFCC643B80EC441069EE81E1"},
        {@"Studio\人物版本\NuanNuanRole.Common.ps1", "A341CAA8BBCB335DDA2E6A7D19A603A48C8895C765D510DD841B3BE4F35231F2"},
        {@"Studio\人物工作台\Apply.ps1", "51D1B0C4086C632F690381C2F288CA2582454994B3136DE0E7ED438D859A1932"},
        {@"Studio\人物工作台\Palette.ps1", "2826537B053E13F2958DED728F6648B59D1D01F7D8ADA81153F74EB87AE3F4D8"},
        {@"Studio\人物工作台\Studio.Common.ps1", "70A60373A5AD96AC3352671714B2548CF0BE7653F291CCB7BF151F80635595E9"},
        {@"Studio\人物工作台\NuanNuanStudio.exe", "DF79260CECF665E216878491013E755467797D67F950A5573AA8B2E1815D9889"},
        {@"Studio\mods\NuanNuanRuntime.dll", "1FFB694534589B21384D4243EFF5D55CDBAED9D695FC64695587A705708CCA64"},
    };

    // The caller passes canonical, checked directories. No path is persisted.
    internal static Install.Scope Scope(string h, string g)
    {
        if (String.IsNullOrWhiteSpace(h) || String.IsNullOrWhiteSpace(g) || Manifest.Files.Count != 9)
            throw new InvalidDataException("缺少工作台目录、游戏目录或九项组件清单。");
        return ForManifest(h, g, Manifest.Files, ForManifest(h, g, Release101, ForManifest(h, g, Release100, ForManifest(h, g, PreviousFiles, null))));
    }

    static Install.Scope ForManifest(string h, string g, Dictionary<string,string> files, Install.Scope previous)
    {
        string payload = String.Join("\n", files.OrderBy(k => k.Key, StringComparer.Ordinal)
            .Select(k => k.Key + "|" + k.Value));
        string suffix = String.Join("\n", h.ToUpperInvariant(),g.ToUpperInvariant(),payload);
        return new Install.Scope(TextDigest(suffix), stored => ReadNN2(stored,suffix), previous, files);
    }

    internal sealed class Probe : IDisposable
    {
        FileStream game;
        internal readonly Install.Scope Binding;
        internal readonly string Code, Report, Approval;

        internal Probe(string h, string g)
        {
            try
            {
                string gameLine = "游戏目录缺少 " + Install.Game, digest = "";
                if (!String.IsNullOrEmpty(g))
                {
                    string source = Install.CheckPath(Path.Combine(g,Install.Game));
                    if (File.Exists(source))
                    {
                        game = File.OpenRead(source);
                        digest = Digest(game);
                        gameLine = "游戏 SHA-256  " + digest;
                    }
                }
                Code = String.IsNullOrEmpty(h) || !Directory.Exists(Install.CheckPath(h)) ? "MISSING" : Classify(digest);
                string title = Code == "SUPPORTED" ? "游戏已核验  " + GameName :
                    Code == "MISSING" ? "文件缺失，请选择运行目录和游戏主程序所在目录。" :
                    "游戏构建不受支持，请核对游戏主程序。";
                Report = "[" + Code + "] " + title + "\r\n" + gameLine + "\r\n";
                if (Code == "SUPPORTED")
                {
                    Binding = Scope(Install.CheckPath(h),Install.CheckPath(g));
                    Approval = Binding.Current + "|" + digest;
                }
                else Report += Support + "\r\n";
            }
            catch { Dispose(); throw; }
        }

        public void Dispose()
        {
            if (game != null) { game.Dispose(); game = null; }
        }
    }
}
