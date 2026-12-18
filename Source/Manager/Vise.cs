// SPDX-License-Identifier: GPL-3.0-only
// Third-party files are inspected only. Never pass them to the install plan.
using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Security.Cryptography;


internal static class Vise
{
    static readonly StringComparer IgnoreCase = StringComparer.OrdinalIgnoreCase;
    static readonly string[] Core = { "xinput1_4.dll", "vise_core.dll", "vise-bundle.json",
        @"profiles\1.0.2.1.json", @"profiles\natives.1.0.2.1.json" };
    static readonly string[] Editor = { @"plugins\modmee.asi",
        @"plugins\modmee_core\modmee_core.dll", @"plugins\modmee_core\character.bin" };
    const string Menu = @"plugins\vise-menu.asi";
    const string Language = @"plugins\modmee_language.zh-CN.tsv";
    const string LanguageDigest = "CF4FDA3001FAFDF4DEFCFA05D8D6CEEA40CD6E2754E71E9F52F1282AB5E907C4";
    static bool LiveCopy(string path)
    {
        return System.Text.RegularExpressions.Regex.IsMatch(path,
            @"\Aplugins\\modmee_core\\live_[0-9]{1,20}\.dll\z",
            System.Text.RegularExpressions.RegexOptions.CultureInvariant |
            System.Text.RegularExpressions.RegexOptions.IgnoreCase);
    }
    static bool KnownPath(string path)
    {
        return IgnoreCase.Equals(path,Language) || LiveCopy(path) || Bundles.Values.Any(b => b.ContainsKey(path));
    }
    // Windows x64 Runner Bundles. Editor 0.35.2 goes with 0.5.2 and
    // 0.36.4 with 0.6.2. This describes file identity only.
    static readonly Dictionary<string,Dictionary<string,string>> Bundles =
        new Dictionary<string,Dictionary<string,string>> {
        {"0.5.2", new Dictionary<string,string>(IgnoreCase) {
            {@"profiles\1.0.2.1.json","4716AFF968E8541F5920D983673C901961A6A1DB96353110E928FF70D6BDFA22"},
            {@"profiles\natives.1.0.2.1.json","2AE5631F14F1C71BA3309EC6371226841128AF288C10C6068C3819B2E24E15FD"},
            {@"vise-bundle.json","98661FCC20F1F99F7DAB17C9B45949E983D02699B35024878B4A222F147E1A05"},
            {@"plugins\.disabled\hello.asi","021AFD05C98FABA4B10B2FF2F27BDA5B6DD8DE360AF79B3142A9F9B719F9953C"},
            {@"plugins\.disabled\vise-console.asi","B1261E532AC8A5BA646A796A3F4CB1B1007774B45464415A0031DB79998D5CF1"},
            {@"plugins\vise-luau.asi","6243547CF1F8199EAEA46003008D0475071605E1BBD22D3C8FE95040339AEB07"},
            {@"plugins\vise-menu.asi","9966031B21F46F0185B86F14637B361438B17579123E7126FE9952EF21753762"},
            {@"plugins\vise-mnk.asi","D36917CE8B570F3715AD653E79C2CA0F2DBFE055149428534EA536F26752B822"},
            {@"plugins\vise-vfs.asi","B22032315A00D9359250636C583C17869BDD65A1216D740541C37B4B35B27E84"},
            {@"ViceHook.dll","D33917A27CC66045B4EE81ECB7B555035841F853D0626E1CAFF3DAA40DE09D82"},
            {@"vise_core.dll","AFBE35E73FEC3BADB83279EA427A3F238A8B8123BE813F873D29D0E2810A3A68"},
            {@"xinput1_4.dll","90D377F525D0B66FB5006269F0745F90C5B578B306121F50FF13A250635D136F"},
            {@"plugins\modmee_core\character.bin","0958E40DC5D37A6B9FBC387641D3FCFAE07B5CBE65632A68B43306959DD6DA29"},
            {@"plugins\modmee.asi","4F523E1D6562AB2FDDD8D97CC2AAE30E6A116EED855CB861C1C2AEF4DEE6E294"},
            {@"plugins\modmee_core\modmee_core.dll","6464FD1D987E5F2869FB7C2565C20EE2260EA60CDCCBD213A45E9EB997632AFE"},
        }},
        {"0.6.2", new Dictionary<string,string>(IgnoreCase) {
            {@"profiles\1.0.2.1.json","4716AFF968E8541F5920D983673C901961A6A1DB96353110E928FF70D6BDFA22"},
            {@"profiles\natives.1.0.2.1.json","2AE5631F14F1C71BA3309EC6371226841128AF288C10C6068C3819B2E24E15FD"},
            {@"vise-bundle.json","31E65A9E44EFE0AC671C64609CC095FFE07704F6C11D55DA66F6BE814D6545DC"},
            {@"plugins\.disabled\hello.asi","A44D05E2391C26C66E646E6DEA9AA93BC1758DD789CDF31CBF7D8F35A60BCC4B"},
            {@"plugins\.disabled\vise-console.asi","4DA0D843215A73347B1D4196FA986B1D5B12911A9163543FB7B559EF4EB1BEFD"},
            {@"plugins\vise-luau.asi","D2B793D78DAA984E97F2DB5CFD36848939EA271586EAAA6A477A31A7C03CB09F"},
            {@"plugins\vise-menu.asi","64C1B230D76533964067DCF6E1134AD5F04F82FCB26E45ABD212DF2DFF7AF703"},
            {@"plugins\vise-mnk.asi","3DFE1457E1284865DADA5401237B2C61FC13A46F8CD37A1D7DFCEDD1DF536589"},
            {@"plugins\vise-vfs.asi","041129AD5E69BD0A73E234915C7D3C303DD3D7A790A4C2F2B682D3DA74533C32"},
            {@"ViceHook.dll","DF01DEC810AF53642543368B23FC035AC1A2AB74948698DFF0A85B4394F09350"},
            {@"vise_core.dll","F36BD31A1A3D88875C42A768246E923D0F4A663FC35E9AB6C8DF112E4B2A26A7"},
            {@"xinput1_4.dll","77C17016CB5F6B8A5471CB9AA0038CBC3BDDA3F45CFC88411EA751BA3D1BD28C"},
            {@"plugins\modmee.asi","55EE91DB75DCFB6CECEDE267CCBC432DBC2118AAB0A7FF7AC52FE037FE8CBF63"},
            {@"plugins\modmee_core\character.bin","92B842936EBB3338E0FF67AC7A76EC19256A778715F5F469FFCC8C469641508C"},
            {@"plugins\modmee_core\modmee_core.dll","2DE5C3208569A89F25479931EFA78E6273EAF94954C1DE414616292142A0793C"},
        }},
    };

    static IOException Conflict(string details)
    {
        return new IOException("[VISE] "+details+"。请核对原组件，不会自动更改外部文件。");
    }

    internal static string Identify(IDictionary<string,string> files)
    {
        if (files == null) throw Conflict("缺少核对结果");
        if (files.Count == 0) return "";
        var found = new Dictionary<string,string>(IgnoreCase);
        foreach (var f in files)
        {
            if (String.IsNullOrEmpty(f.Key) || found.ContainsKey(f.Key)) throw Conflict("组件路径重复或无效");
            found.Add(f.Key,f.Value);
        }
        foreach (string name in Core)
            if (!found.ContainsKey(name)) throw Conflict("VISE 缺少 "+name);
        var build = Bundles.SingleOrDefault(b => Core.All(p => found[p]==b.Value[p]));
        if (build.Value == null) throw Conflict("VISE 核心、版本清单与两份配置档不属于同一已核验构建");
        foreach (var f in found)
        {
            if (LiveCopy(f.Key) || IgnoreCase.Equals(f.Key,Language))
            {
                if (!Editor.All(found.ContainsKey) || !found.ContainsKey(Menu))
                    throw Conflict("Modmee 配套文件缺少完整原件");
                if (LiveCopy(f.Key)) {
                    if (build.Key!="0.6.2" || f.Value!=build.Value[Editor[1]] || f.Value!=found[Editor[1]])
                        throw Conflict("Modmee 运行副本与已验证的原件不符 "+f.Key);
                } else if (f.Value!=LanguageDigest) throw Conflict("Modmee 语言表与原版不符");
                continue;
            }
            string expected;
            if (!build.Value.TryGetValue(f.Key,out expected) || f.Value!=expected)
                throw Conflict("未知、混版或已更改的组件 "+f.Key);
        }
        if (Editor.Any(found.ContainsKey) && (!Editor.All(found.ContainsKey) || !found.ContainsKey(Menu)))
            throw Conflict("Modmee 需要同版 VISE 菜单和完整的三个程序文件");
        return build.Key;
    }

    // Text, settings and images are not external programs. Unknown extensions
    // in the plugin tree are treated as code and must have a pinned identity.
    static readonly HashSet<string> Data = new HashSet<string>(new[] {
        ".txt",".tsv",".csv",".ini",".json",".toml",".cfg",".log",".md",
        ".png",".jpg",".jpeg",".webp",".dds",".bmp",".xml",".yaml",".yml",
        ".nnface",".dat",".tmp",".part",".ttpf",".zdd",".off"
    },IgnoreCase);
    internal static bool IsProgram(string relativePath)
    {
        if (IgnoreCase.Equals(relativePath,@"plugins\modmee_thumbs\stock.msc")) return false;
        return !Data.Contains(Path.GetExtension(relativePath));
    }

    static string[] Inventory(string root)
    {
        var names = new HashSet<string>(IgnoreCase);
        foreach (var name in new[]{"xinput1_4.dll","vise_core.dll","vise-bundle.json","ViceHook.dll"})
        {
            string file = Install.CheckPath(Path.Combine(root,name));
            if (Directory.Exists(file)) throw Conflict("组件名称被目录占用 "+name);
            if (File.Exists(file)) names.Add(name);
        }
        foreach (string folder in new[]{"plugins","profiles"})
        {
            string dir = Install.CheckPath(Path.Combine(root,folder));
            if (File.Exists(dir)) throw Conflict("目录名被文件占用 "+folder);
            if (!Directory.Exists(dir)) continue;
            var pending = new Stack<string>();
            pending.Push(dir);
            while (pending.Count!=0)
            {
                string parent = Install.CheckPath(pending.Pop());
                foreach (string entry in Directory.EnumerateFileSystemEntries(parent))
                {
                    string path = Install.CheckPath(entry);
                    string rel = path.Substring(root.Length+1);
                    if (Directory.Exists(path))
                    {
                        if (KnownPath(rel)) throw Conflict("文件名被目录占用 "+rel);
                        pending.Push(path);
                    }
                    else if (IgnoreCase.Equals(rel,Language) || IsProgram(rel) || (folder=="profiles" && IgnoreCase.Equals(Path.GetExtension(rel),".json")))
                    {
                        if (!KnownPath(rel)) throw Conflict("未知程序或配置档 "+rel);
                        if (!names.Add(rel)) throw Conflict("重复组件 "+rel);
                    }
                }
            }
        }
        return names.OrderBy(x=>x,IgnoreCase).ToArray();
    }

    internal enum Access { Check, Open, Write }

    // Read handles pin the checked bytes through process creation. Write
    // operations additionally require executable files not to be mapped.
    // Exclusive handles are never used to modify, create or truncate files.
    internal sealed class Snapshot : IDisposable
    {
        readonly List<FileStream> held = new List<FileStream>();
        readonly string[] names;
        readonly string root;
        internal readonly string Stamp, Report;
        internal readonly bool Busy;
        internal Snapshot(string directory, Access access)
        {
            root = Install.CheckPath(directory);
            var files = new Dictionary<string,string>(IgnoreCase);
            names = Inventory(root);
            try
            {
                foreach (var rel in names)
                {
                    string path = Install.CheckPath(Path.Combine(root,rel));
                    if (Install.IsHardLinked(path)) throw Conflict("组件为共享硬链接 "+rel);
                    FileStream stream = null;
                    if (access!=Access.Open && IsProgram(rel))
                    {
                        try { stream = File.Open(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None); }
                        catch (IOException e)
                        {
                            int code = e.HResult & 0xffff;
                            if (code!=32 && code!=33 && code!=1224) throw;
                            if (access==Access.Write) throw new IOException("[BUSY] VISE 组件正在使用，已停止变更："+rel,e);
                            Busy=true;
                        }
                    }
                    if (stream==null) stream = File.OpenRead(path);
                    held.Add(stream);
                    using (var sha = SHA256.Create())
                        files.Add(rel,BitConverter.ToString(sha.ComputeHash(stream)).Replace("-",""));
                }
                string version = Identify(files);
                Stamp = String.Join("\n",names.Select(n=>n.ToUpperInvariant()+"|"+files[n]));
                Report = version=="" ? "" : "[VISE] 已核对文件 "+version+
                    (files.ContainsKey(Editor[0]) ? " + Modmee "+(version=="0.5.2"?"0.35.2":"0.36.4") : "")+
                    "。未验证游戏内加载或效果。\r\n";
                Recheck();
            }
            catch { Dispose(); throw; }
        }
        internal void Recheck()
        {
            if (!names.SequenceEqual(Inventory(root),IgnoreCase)) throw Conflict("核验后组件目录已变更，请重新检查");
        }
        public void Dispose()
        {
            foreach (var f in held) f.Dispose();
            held.Clear();
        }
    }
}
