// SPDX-License-Identifier: GPL-3.0-only
// Compiled alongside the unmodified manager sources. Never enters Mirror.Main.
using System;
using System.IO;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;

internal static class StudioManagerTests
{
    // Synthetic Windows paths for hashing only. No filesystem calls are made.
    internal static readonly string H = "Q" + Path.VolumeSeparatorChar + @"\Policy Fixture\运行环境";
    internal static readonly string G = H + @"\game-input";
    const string Game = "E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993";
    const string Old070 = "F2B06D8BCC588EC130666E1B19244B726EBD2D172A4820AAA7F4288450E1C41D";
    const string Old073 = "B5D150E3F97633A6B64A05BA97E9824BAB82CC91BC17BD7743F9A9AC42DFCDCB";
    static int count;

    internal static string Sha(string value)
    {
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(value))).Replace("-", "");
    }
    internal static void Assert(bool ok, string result)
    {
        if (!ok) throw new Exception("FAIL " + result);
        Console.WriteLine("PASS " + (++count) + " " + result);
    }
    internal static void Reject(Action check, string result)
    {
        try { check(); }
        catch (IOException) { Assert(true, result); return; }
        throw new Exception("FAIL accepted " + result);
    }
    static string Payload()
    {
        return String.Join("\n", Manifest.Files.OrderBy(k => k.Key, StringComparer.Ordinal)
            .Select(k => k.Key + "|" + k.Value));
    }
    static string Legacy(string id, string host, string game, string h, string g, string payload)
    {
        return "NN2+|00000001|" + id + "|" + Sha(String.Join("\n", id, host, game,
            h.ToUpperInvariant(), g.ToUpperInvariant(), payload));
    }
    static void ViseTests()
    {
        var table=(Dictionary<string,Dictionary<string,string>>)typeof(Vise)
            .GetField("Bundles",BindingFlags.NonPublic|BindingFlags.Static).GetValue(null);
        string[] five={"xinput1_4.dll","vise_core.dll","vise-bundle.json",
            @"profiles\1.0.2.1.json",@"profiles\natives.1.0.2.1.json"};
        var programs=new[]{@"plugins\modmee.asi",@"plugins\modmee_core\character.bin",
            @"plugins\modmee_core\modmee_core.dll"};
        Assert(Vise.Identify(new Dictionary<string,string>())=="","no external program required");
        foreach(string v in new[]{"0.5.2","0.6.2"})
        {
            var all=table[v];
            var other=table[v=="0.5.2"?"0.6.2":"0.5.2"];
            var core=five.ToDictionary(k=>k,k=>all[k]);
            Assert(all.Count==15 && Vise.Identify(core)==v && Vise.Identify(all)==v,"complete and minimal "+v);
            const string live=@"plugins\modmee_core\live_8306046.dll";
            var copies=new Dictionary<string,string>(all);
            copies[live]=all[programs[2]];
            if(v=="0.6.2") Assert(Vise.Identify(copies)==v,"verified runtime copy");
            else Reject(()=>Vise.Identify(copies),"unapproved runtime version");
            foreach(string missing in programs.Concat(new[]{@"plugins\vise-menu.asi"})){
                var partialCopy=new Dictionary<string,string>(copies);
                partialCopy.Remove(missing);
                Reject(()=>Vise.Identify(partialCopy),"runtime copy missing "+missing);
            }
            copies[live]=Sha("changed");
            Reject(()=>Vise.Identify(copies),"changed runtime copy");
            foreach(string bad in new[]{@"plugins\live_8306046.dll",@"plugins\modmee_core\live_extra.dll"}){
                var wrong=new Dictionary<string,string>(all);
                wrong[bad]=all[programs[2]];
                Reject(()=>Vise.Identify(wrong),"invalid runtime path "+bad);
            }
            copies.Remove(live);
            copies[@"plugins\modmee_language.zh-CN.tsv"]=Sha("changed");
            Reject(()=>Vise.Identify(copies),"changed language");
            foreach(string k in five){
                var incomplete=new Dictionary<string,string>(core);
                incomplete.Remove(k);
                Reject(()=>Vise.Identify(incomplete),"missing "+k+" "+v);
            }
            foreach(string k in all.Keys){
                var changed=new Dictionary<string,string>(all);
                changed[k]=other[k]!=all[k]?other[k]:Sha("modified");
                Reject(()=>Vise.Identify(changed),"mixed or altered "+k+" "+v);
            }
            foreach(string k in programs.Concat(new[]{@"plugins\vise-menu.asi"})){
                var partial=new Dictionary<string,string>(all);
                partial.Remove(k);
                Reject(()=>Vise.Identify(partial),"incomplete editor "+k+" "+v);
            }
            foreach(string k in all.Keys.Except(five).Except(programs)){
                var optional=new Dictionary<string,string>(core);
                optional.Add(k,all[k]);
                Assert(Vise.Identify(optional)==v,"same-release optional "+k+" "+v);
            }
            foreach(string k in new[]{@"plugins\unexpected.ASI",@"plugins\sub\other.dll",
                @"plugins\modmee_core\other.bin",@"plugins\.disabled\other.exe",@"plugins\other.luau"}){
                var stray=new Dictionary<string,string>(core);
                stray.Add(k,all["vise_core.dll"]);
                Assert(Vise.IsProgram(k),"executable candidate "+k);
                Reject(()=>Vise.Identify(stray),"unknown plugin "+k);
            }
            var alias=new Dictionary<string,string>(core);
            alias.Add("XINPUT1_4.DLL",all["xinput1_4.dll"]);
            Reject(()=>Vise.Identify(alias),"duplicate alias "+v);
        }
        foreach(var data in new[]{@"plugins\nn-face.nnface",@"plugins\modmee_thumbs\stock.msc",
            @"plugins\modmee.ini",@"plugins\locales\README.txt",@"plugins\modmee_language.zh-CN.tsv"})
            Assert(!Vise.IsProgram(data),"preserved data "+data);
    }
    static void Run()
    {
        foreach (string command in new[]{"/check", "/install", "/open", "/undo"})
        {
            Assert(Mirror.ValidCommand(new[]{command, H, G}) &&
                   !Mirror.ValidCommand(new[]{command}) && !Mirror.ValidCommand(new[]{command, H}) &&
                   !Mirror.ValidCommand(new[]{command, H, "-"}) &&
                   !Mirror.ValidCommand(new[]{command, "-", G}) &&
                   !Mirror.ValidCommand(new[]{command, H, "  "}) &&
                   !Mirror.ValidCommand(new[]{command, "", G}) &&
                   !Mirror.ValidCommand(new[]{command, H, G, G}),
                   command + " requires two explicit paths");
        }
        foreach (string invalid in new[]{@"relative\file", @"D:relative", @"\rooted", @"\\example\share"})
        {
            Assert(!Mirror.ValidCommand(new[]{"/check",invalid,G}) &&
                   !Mirror.ValidCommand(new[]{"/install",H,invalid}) &&
                   !Mirror.ValidCommand(new[]{"/open",invalid,G}) &&
                   !Mirror.ValidCommand(new[]{"/undo",H,invalid}),
                   "both arguments reject non-local or incomplete paths: " + invalid);
        }
        Assert(!Mirror.ValidCommand(new[]{"/unexpected", H, G}), "unknown command rejected");
        Assert(Versions.GameHash == Game && Versions.Classify(Game) == "SUPPORTED", "exact game compatibility");
        Assert(Versions.Classify("") == "MISSING" && Versions.Classify(null) == "MISSING",
               "missing game");
        Assert(Versions.Classify(Sha("different game")) == "UNKNOWN", "game change is blocked");
        Assert(Manifest.Files.Count == 9 &&
               Manifest.Files[@"Studio\mods\NuanNuanRuntime.dll"] ==
               Manifest.Files[@"Studio\人物版本\Studio\NuanNuanRuntime.dll"], "nine files and identical runtime copies");
        // The expected NN3 record is computed independently. Changing a runtime
        // build in place supplies no input to either product decision.
        var methods = typeof(Versions).GetMethods(BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
        Assert(methods.Single(m => m.Name=="Classify").GetParameters().Length == 1 &&
               methods.Single(m => m.Name=="Scope").GetParameters().Length == 2,
               "compatibility takes only game digest and scope takes only selected paths");
        string identity = String.Join("\n", H.ToUpperInvariant(), G.ToUpperInvariant(), Payload());
        string head = "NN3+|00000001|" + Sha(identity);
        var scope = Versions.Scope(H, G);
        Assert(scope.Current == Sha(identity), "NN3 contains only both canonical paths and nine-file manifest");
        Assert(scope.Accepts(head) && scope.Accepts(head.Replace("NN3+", "NN3-")),
               "same path and payload accept NN3 install and undo across in-place updates");
        Assert(Versions.Scope(H.ToLowerInvariant(), G.ToUpperInvariant()).Accepts(head),
               "case-insensitive canonical paths");
        Assert(!Versions.Scope(H + "2", G).Accepts(head) && !Versions.Scope(H, G + "2").Accepts(head),
               "copy to a different runtime or game path rejected");
        Assert(!scope.Accepts("NN3+|00000001|" + Sha(identity + "changed")),
               "another payload fingerprint rejected");
        string a = Legacy("livecore-1", Old070, Game, H, G, Payload());
        string b = Legacy("livecore-1-073", Old073, Game, H, G, Payload());
        Assert(scope.Accepts(a) && scope.Accepts(b) && scope.Accepts(b.Replace("NN2+", "NN2-")),
               "both historical NN2 scopes and pending undo supported");
        string oldPayload = String.Join("\n", Versions.PreviousFiles.OrderBy(k => k.Key, StringComparer.Ordinal)
            .Select(k => k.Key + "|" + k.Value));
        string oldLegacy = Legacy("livecore-1-073", Old073, Game, H, G, oldPayload);
        Assert(Sha(oldPayload)=="83E37FD02BCAA4284C0A686AA7E97D38BD6536F51F67CBC36F6421E0F83F989E" &&
               oldLegacy.EndsWith("|3D9BE1277DE356B18029CFD6A12AB71845A5FFAF4301D023CE0F874EA6A90A54",
               StringComparison.Ordinal), "independent pinned NN-006 payload and legacy NN2 digest");
        string oldHead = "NN3+|00000001|" + Sha(String.Join("\n", H.ToUpperInvariant(), G.ToUpperInvariant(), oldPayload));
        string releasePayload = String.Join("\n", Versions.Release100.OrderBy(k => k.Key, StringComparer.Ordinal)
            .Select(k => k.Key + "|" + k.Value));
        Assert(Sha(releasePayload)=="9FE996158558F0FAC54641FBC7BFCA118C652C63666DB47BFA9CE2CE17FB48BA", "pinned v1.0.0 nine-file payload");
        string releaseHead = "NN3+|00000001|" + Sha(String.Join("\n", H.ToUpperInvariant(), G.ToUpperInvariant(), releasePayload));
        InstallTests.Migration(scope, head, Versions.Release100, releaseHead);
        string payload101 = String.Join("\n", Versions.Release101.OrderBy(k => k.Key, StringComparer.Ordinal)
            .Select(k => k.Key + "|" + k.Value));
        Assert(Sha(payload101)=="CC78CFFF1F6F9CAF109C39595E5B78B9D34F838CEE02A7EC5220C3BD3FC3F09C", "pinned v1.0.1 nine-file payload");
        string head101 = "NN3+|00000001|" + Sha(String.Join("\n", H.ToUpperInvariant(), G.ToUpperInvariant(), payload101));
        InstallTests.Migration(scope, head, Versions.Release101, head101);
        InstallTests.Migration(scope, head, Versions.PreviousFiles, oldHead, oldLegacy, Legacy("livecore-1", Old070, Game, H, G, oldPayload));
        Assert(!scope.Accepts(Legacy("livecore-1-073", Old070, Game, H, G, Payload())) &&
               !scope.Accepts(Legacy("other", Old073, Game, H, G, Payload())) &&
               !scope.Accepts(Legacy("livecore-1-073", Old073, Sha("new game"), H, G, Payload())),
               "wrong legacy host, unknown id and other game rejected");
        Assert(!Versions.Scope(H+"2", G).Accepts(b) && !Versions.Scope(H, G+"2").Accepts(b) &&
               !scope.Accepts(Legacy("livecore-1-073", Old073, Game, H, G, Payload()+"changed")),
               "legacy history cannot cross paths or packages");
        foreach (var invalid in new[]{head.Replace("NN3","NN1"),head.Replace("+","!"),
                                     head.Replace("00000001","00000000"),head+"X",head.Substring(1)})
            if (scope.Accepts(invalid)) throw new Exception("invalid record header accepted");
        Assert(true, "old, malformed, zero and suffixed headers rejected");
        InstallTests.Run(scope, head, b);
        ViseTests();
    }
    public static int Main()
    {
        try { Run(); Console.WriteLine("PASS total=" + count + " pure manager policy checks"); return 0; }
        catch (Exception e) { Console.Error.WriteLine(e); return 1; }
    }
}
