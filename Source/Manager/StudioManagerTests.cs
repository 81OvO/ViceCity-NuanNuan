// SPDX-License-Identifier: GPL-3.0-only
// Compiled alongside the unmodified manager sources. Never enters Mirror.Main.
using System;
using System.IO;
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
        InstallTests.Migration(scope, head, oldHead, oldLegacy, Legacy("livecore-1", Old070, Game, H, G, oldPayload));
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
    }
    public static int Main()
    {
        try { Run(); Console.WriteLine("PASS total=" + count + " pure manager policy checks"); return 0; }
        catch (Exception e) { Console.Error.WriteLine(e); return 1; }
    }
}
