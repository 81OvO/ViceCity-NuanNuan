// SPDX-License-Identifier: GPL-3.0-only
using System;

using System.Linq;

// Exercise the real journal parser and file policy, with no transaction or I/O.
internal static class InstallTests
{
    static string Seal(string body)
    {
        return body + StudioManagerTests.Sha(body);
    }

    static void Check(string text, Install.Scope scope)
    {
        var plan = Install.Plan.Parse(text, scope);
        Install.CheckPlan(plan, Mirror.Validate);
    }

    internal static void Migration(Install.Scope scope, string head, System.Collections.Generic.Dictionary<string,string> manifest, params string[] previous)
    {
        var old = manifest.OrderBy(p => p.Key, StringComparer.Ordinal).ToArray();
        var rows = old.Select(k => k.Key.Substring(7) + "|-|" + k.Value + "\n").ToArray();
        string current = String.Concat(Manifest.Files.Select(k => k.Key.Substring(7) + "|-|" + k.Value + "\n"));
        string prior = String.Concat(rows);
        StudioManagerTests.Assert(Install.Plan.ParseRetained(Seal(head+"\n"+current),scope).Files.Count==9,
                                  "current retained metadata");
        foreach (string h in previous)
        {
            string text = Seal(h+"\n"+prior);
            var p = Install.Plan.ParseRetained(text,scope);
            StudioManagerTests.Assert(p.Id==1 && !p.Undo && p.Files.Count==9, "verified prior retained "+h.Substring(0,3));
            StudioManagerTests.Reject(delegate { Install.Plan.Parse(text,scope); }, "old layer cannot become active");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(text,Versions.Scope(StudioManagerTests.H+"2",StudioManagerTests.G)); }, "retained host mismatch");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(text,Versions.Scope(StudioManagerTests.H,StudioManagerTests.G+"2")); }, "retained title mismatch");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h+"\n"+current),scope); }, "old header with current rows");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(head+"\n"+prior),scope); }, "current header with old rows");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h.Replace("+","-")+"\n"+prior),scope); }, "undo is not retained");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h.Replace("00000001","00000002")+"\n"+prior),scope); }, "repair is not retained");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h+"\n"+prior.Substring(rows[0].Length)),scope); }, "partial retained plan");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h+"\n"+prior.Replace("|-|","|"+StudioManagerTests.Sha("unexpected")+"|")),scope); }, "retained overwrite");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(text+"0",scope); }, "damaged retained checksum");
            StudioManagerTests.Reject(delegate { Install.Plan.ParseRetained(Seal(h+"\n"+prior.Replace(old[0].Value,StudioManagerTests.Sha("changed"))),scope); }, "resealed prior payload change");
        }
    }

    internal static void Run(Install.Scope scope, string head, string legacy)
    {
        var files = Manifest.Files.OrderBy(p => p.Key, StringComparer.Ordinal).ToArray();
        string[] rows = files.Select(k => k.Key.Substring(7) + "|-|" + k.Value + "\n").ToArray();
        string body = head + "\n" + String.Concat(rows);
        string step = files[0].Key.Substring(7), hash = files[0].Value;
        string bad = StudioManagerTests.Sha("unrelated bytes");

        foreach (var f in files)
        {
            Mirror.Validate(f.Key.Substring(7), "", f.Value);
            Mirror.Validate(f.Key.Substring(7), f.Value, f.Value);
        }
        Check(Seal(body), scope);
        Check(Seal(legacy + "\n" + String.Concat(rows)), scope);
        StudioManagerTests.Assert(true, "new install, unchanged files, NN3 and historical NN2 nine-file plans");
        Check(Seal(head.Replace("00000001", "00000002") + "\n" + rows[0]), scope);
        StudioManagerTests.Assert(true, "single missing file repair record");
        Check(Seal(head.Replace("NN3+", "NN3-") + "\n" + step + "|" + hash + "|-\n"), scope);
        Check(Seal(legacy.Replace("NN2+", "NN2-") + "\n" + step + "|" + hash + "|-\n"), scope);
        StudioManagerTests.Assert(true, "undo validates the original file in reverse for both journal versions");

        StudioManagerTests.Reject(delegate { Mirror.Validate(step, bad, hash); }, "existing modified file protected");
        StudioManagerTests.Reject(delegate { Mirror.Validate(step, "", bad); }, "wrong source digest");
        StudioManagerTests.Reject(delegate { Check(Seal(body.Replace(hash, bad)), scope); }, "resealed journal with altered payload");
        StudioManagerTests.Reject(delegate { Check(Seal(body).Replace(hash, bad), scope); }, "journal checksum failure");
        StudioManagerTests.Reject(delegate { Check(Seal(body+"D|..\\outside\n"), scope); }, "unrelated rollback directory");
        StudioManagerTests.Reject(delegate { Check(Seal(head+"\n"+step+"|"+hash+"|"+hash+"\n"), scope); }, "identical before and after values");
        StudioManagerTests.Reject(delegate { Check(Seal(head+"\n"+step+"|"+hash+"|-\n"), scope); }, "install record cannot delete files");
        StudioManagerTests.Reject(delegate { Check(Seal(head+"\n"+step+"|-|00\n"), scope); }, "malformed digest in sealed record");
        StudioManagerTests.Reject(delegate { Check(Seal(body + rows[0]), scope); }, "duplicate file entry");
        StudioManagerTests.Reject(delegate { Check(Seal(body.Replace("NN3+", "NN1+")), scope); }, "unsupported journal generation");
        StudioManagerTests.Reject(delegate { Check(Seal(legacy+"\n"+String.Concat(rows)), Versions.Scope(StudioManagerTests.H+"2",StudioManagerTests.G)); }, "NN2 record copied to another directory");
        StudioManagerTests.Reject(delegate { Check(Seal(head.Replace("NN3+", "NN3-")+"\n"+step+"|"+bad+"|-\n"), scope); }, "false undo source");
        StudioManagerTests.Reject(delegate { Check(Seal(head+"\n"+step+"|"+bad+"|"+hash+"\n"), scope); }, "unknown preexisting file in journal");
        foreach (string path in new[]{@"..\outside.dll", @"game-input\game_scarlett_master.exe",
                @"mods\nuannuan-scale.cfg", @"人物工作台\face-undo.json", @"NuanNuanNpcReader\history.jsonl"})
        {
            string row = head + "\n" + path + "|-|" + hash + "\n";
            StudioManagerTests.Reject(delegate { Check(Seal(row), scope); }, "unmanaged path " + path);
        }
    }
}
