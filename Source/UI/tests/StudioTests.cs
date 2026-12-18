using System.Collections.Generic;
using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using NuanNuanShape;

internal static class StudioTests
{
    private const string LegacyFirst = "model=8050969BEB47098F\nstate=44E21C90\npreset=E6B50A84\nhead=A392AAD2\neyes=9489247F\n" +
        "brows=A6506F23\nlashes=DA4D2C04\nhair=9B192BF8\nbrowColor=534012C7\nhairColor=308D35FE\nlashColor=72C83830\n" +
        "skinKit=C132B33B\nteeth=9A20772D\neyeMask=ADB206B7\n";
    private const string LegacyStylist = "model=A91C77914AB32D95\nstate=44E21C90\npreset=13B56228\nhead=EDD4EE2E\neyes=0247D7BB\n" +
        "brows=ED030E9A\nlashes=B5D23A86\nhair=64478C1F\nbrowColor=00000000\nhairColor=B5256ED9\nlashColor=72C83830\n" +
        "skinKit=00000000\nteeth=9A20772D\neyeMask=ADB206B7\n";
    private const string Follow = "00000000:0000000000000000:00000000";
    private const string DefaultMakeup = "blush=" + Follow + "\neyeShadow=" + Follow + "\nlipstick=" + Follow + "\n";
    private const string First = LegacyFirst + DefaultMakeup;
    private const string Stylist = LegacyStylist + DefaultMakeup;

    [STAThread]
    private static int Main(string[] args)
    {
        Console.OutputEncoding = Encoding.UTF8;
        try {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string fixtures = Path.Combine(Path.GetFullPath(args[0]), "run-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(fixtures);
            string first = SyntheticCapture(LegacyFirst);
            string stylist = SyntheticCapture(LegacyStylist);
            VerifyImports(first, stylist);
            VerifyFaceSharing(fixtures, first);
            VerifyMakeup(fixtures);
            VerifyScales(DataDir(fixtures, "scales"), first, stylist);
            VerifyScaleSelector(DataDir(fixtures, "scale-selector"), first);
            VerifyReader(DataDir(fixtures, "reader"));
            VerifyLookCapture(fixtures);
            VerifySnapshotMakeupRecovery(fixtures);
            VerifyLiveMakeup();
            VerifyPreselection(fixtures);
            VerifyTrialGate();
            VerifyNativeQueue();
            DraftProtectionTests.Run(fixtures);
            VerifyMakeupGuard();
            VerifyCommand(fixtures);
            VerifyPaletteCommand(fixtures);
            VerifyTemplates(fixtures);
            VerifyAuthorShape(fixtures);
            VerifyNuanNuanNames(fixtures);
            VerifyIndependentStudio(fixtures);
            if (args.Contains("--render")) Render(fixtures, first, stylist);
            Console.WriteLine("Studio offline tests passed.");
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine(error);
            return 1;
        }
    }

    private static string DataDir(string root, string name)
    {
        return Directory.CreateDirectory(Path.Combine(root, name)).FullName;
    }

    // Build a minimal record from public template fields and artificial identifiers.
    // No game, recorded history, screenshots or local user profile is required.
    private static string SyntheticCapture(string template, int row = -1)
    {
        var fields = template.Trim().Split('\n').Select(s => s.Split('=')[1]).ToArray();
        var categories = new[] { "378AD10C", "EA24B45E", "7C50AD43", "83A664E7", "864B03AE",
            "BC5D1108", "83BC550A", "BB5A1E47", "2B7F9BC8", "96EDAE5C", "F87BA513" };
        var parts = new System.Collections.Generic.List<object>();
        for (int i = 0; i < categories.Length; ++i)
            if (fields[i+3] != "00000000")
                parts.Add(new { kit = "0x" + fields[i+3], state = "0x" + fields[1], category = "0x" + categories[i] });
        parts.Add(new { kit = "0x12345678", state = "0x87654321", category = "0x12345670" });
        if (row >= 0) {
            fields[0] = (1000 + (row == 1 ? 0 : row == 5 ? 4 : row)).ToString("X16");
            fields[2] = (2000 + (row == 5 ? 4 : row)).ToString("X8");
            if (row < 4) parts.Add(new { kit = "0x3C8FC909", state = "0x44E21C90", category = "0x83973CBA" });
            if (row < 8) parts.Add(new { kit = "0x6572BFD8", state = "0x44E21C90", category = "0x8CBFFD53" });
            parts.Add(new { kit = "0xABBCFE26", state = "0x44E21C90", category = "0x9F7CE58F" });
        }
        return new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(new {
            schema_version = 1, session_id = "2000-01-01T00:00:00.000Z", npc_id = row < 3 ? "NPC-000009" : "NPC-" + (100 + row).ToString("D6"),
            captured_at = "2000-01-01T00:00:01.000Z", model_key = "0x" + fields[0], model_name = "fixture",
            outfit_id = "0x" + fields[2], appearance_status = "captured", appearance_source = "metaped_live",
            appearance_items = parts.ToArray()
        });
    }

    private static void VerifyImports(string first, string stylist)
    {
        string firstReport = MainWindow.Describe(Snapshots.Capture(first));
        string stylistReport = MainWindow.Describe(Snapshots.Capture(stylist));
        Require(FaceImport.Parse(first).Config() == First, "038 captured JSON");
        Require(FaceImport.Parse(stylist).Config() == Stylist, "stylist captured JSON with unrelated non-default states");
        Require(FaceImport.Parse(firstReport).Config() == First, "038 Chinese report");
        const string item = "\n散件  部件 0x12345678  状态 未知";
        const string hint = "\n    目录提示  主表·示例";
        Require(FaceImport.Parse(firstReport + item + hint).Config() == First, "ignore display hint after item only");
        Reject(hint + "\n" + firstReport, "orphan hint");
        Reject(firstReport + item + hint + hint, "duplicate hint");
        Reject(firstReport + item + "\n    目录提示  head=12345678", "unknown hint format");
        Require(FaceImport.Parse(stylistReport).Config() == Stylist, "stylist Chinese report");
        Require(FaceImport.FromPerson(Snapshots.Capture(stylist)).Config() == Stylist, "selected capture route");
        Require(FaceImport.Parse("\uFEFF\n" + First.ToLowerInvariant()).Config() == First, "canonical normalization");
        Require(FaceImport.Parse(LegacyFirst).Config() == First, "legacy 14-line face config");
        Require(FaceImport.Parse(First.Replace("eyes=9489247F", "eyes=0247D7BB").Replace("hair=9B192BF8", "hair=64478C1F"))
            .Config().Contains("head=A392AAD2\neyes=0247D7BB"), "same head with distinct eyes and hair");
        Require(FaceImport.Parse("model=8050969BEB47098F\r\nstate=44E21C90\r\npreset=E6B50A84\r\nhead=A392AAD2\r\neyes=9489247F").Config()
            .Contains("brows=00000000\nlashes=00000000\nhair=00000000\n"), "optional field defaults");
        Require(FaceImport.Parse(Stylist).Overview().Contains("眉色、肤色 Kit"), "optional field status");

        Reject("0x8050969BEB47098F", "model only");
        Reject(First + Stylist, "mixed compact records");
        Reject(first + stylist, "mixed JSON captures");
        Reject(firstReport + stylistReport, "mixed Chinese reports");
        Reject(First.Replace("state=44E21C90", "state=1234ABCD"), "wrong state");
        Reject(First.Replace("eyes=9489247F", "eyes="), "empty field");
        Reject(First.Replace("head=A392AAD2", "head=A392A"), "truncated head");
        Reject(first.Substring(0, first.Length / 2), "truncated JSON");
        Reject(First.Replace("eyes=9489247F", "eyes=00000000"), "zero required field");
        Reject(First.Replace("8050969BEB47098F", "FFFFFFFFFFFFFFFF"), "reserved model ID");
        Reject(First.Replace("eyes=9489247F", "eyes=A392AAD2"), "same kit in two categories");
        Reject(First + "$(Start-Process powershell)\n", "script injection");
        Reject(firstReport + " powershell -exec bypass", "script injection with Chinese report");
        Reject(first.Replace("{\"schema_version\":1,", "{\"model_key\":\"0xA91C77914AB32D95\",\"schema_version\":1,"), "duplicate JSON name");
        Reject(firstReport + "头部套件  Kit 0xEDD4EE2E  状态 0x44E21C90  类别 0x378AD10C\n", "same category conflict");
        Reject(Regex.Replace(firstReport, "^头部套件 .*?$", "散件  部件 0xA392AAD2  状态 未知  类别 0x378AD10C", RegexOptions.Multiline), "unverified part as head");
        Reject(Regex.Replace(firstReport, "(^头部套件 .*?)0x44E21C90", "${1}0x1234ABCD", RegexOptions.Multiline), "wrong kit state");
        Reject(new string('x', FaceImport.TextLimit + 1), "input size bound");
    }

    private static System.Collections.Generic.IEnumerable<Control> Descendants(Control parent)
    {
        foreach (Control child in parent.Controls) {
            yield return child;
            foreach (Control nested in Descendants(child)) yield return nested;
        }
    }

    private static void VerifyFaceSharing(string fixtures, string capture)
    {
        string folder = Directory.CreateDirectory(Path.Combine(fixtures, "玩家分享 中文路径")).FullName;
        string library = Path.Combine(folder, "个人模板.json");
        string file = Path.Combine(folder, "另存为 我的脸模.TXT");
        string other = Path.Combine(folder, "接收方.json");
        var store = new FaceTemplateStore(library);
        const string blush = "7B8D470F:E9648A99E2870F62:95E919D7";
        const string shadow = "6572BFD8:D61ED6080CA0D512:A5C20F81";
        string personal = Stylist.Replace("blush=" + Follow, "blush=" + blush);
        string mixed = personal.Replace("eyeShadow=" + Follow, "eyeShadow=" + shadow)
            .Replace("lipstick=" + Follow, "lipstick=ABBCFE26:0000000000000000:00000000");
        store.Add("../私有名称", FaceImport.Parse(personal));
        byte[] originalLibrary = File.ReadAllBytes(library);
        using (var sender = new FacePage(folder, store))
        using (var receiver = new FacePage(folder, new FaceTemplateStore(other))) {
            var buttons = Descendants(sender).OfType<Button>().ToArray();
            var export = buttons.Single(button => button.Text == "导出另存为…");
            Require(!export.Enabled && buttons.Single(button => button.Text == "导入文件…").Enabled &&
                !sender.ExportFile(file, false) && !File.Exists(file), "empty draft cannot export");
            int index = 0;
            foreach (FaceTemplate template in BuiltInFaceTemplates.All.Concat(store.Read())) {
                sender.ChooseTemplateFixture(++index);
                string expected = template.BuiltIn ? template.Config + DefaultMakeup : personal;
                Require(export.Enabled && sender.ExportFile(file, false) &&
                    File.ReadAllBytes(file).SequenceEqual(Encoding.UTF8.GetBytes(expected)),
                    "export exact normalized fields, no metadata or BOM: " + template.Name);
                receiver.ChooseTemplateFixture(1);
                Require(receiver.ImportFile(file) && receiver.Draft.Config() == expected && receiver.Imported.Config() == expected &&
                    receiver.ShowsFixture(sender.Draft.Model, false), "import as unselected draft: " + template.Name);
                File.Delete(file);
            }
            sender.ChangeMakeup(MakeupPart.All[1], MakeupChoice.Parse(MakeupPart.All[1], shadow));
            sender.ChangeMakeup(MakeupPart.All[2], MakeupChoice.Parse(MakeupPart.All[2], "ABBCFE26"));
            Require(sender.Imported.Config() == personal && sender.Draft.Config() == mixed, "mixed draft differs from personal source");
            File.WriteAllText(file, "其他玩家文档");
            Require(!sender.ExportFile(file, true) && File.ReadAllText(file) == "其他玩家文档", "preserve unrelated text files");
            File.WriteAllText(file, First);
            Require(!sender.ExportFile(file, false) && File.ReadAllText(file) == First, "no unconfirmed overwrite");
            // Allow in-place writes but deny replacement. Failure must leave all original bytes intact.
            using (File.Open(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                Require(!sender.ExportFile(file, true) && File.ReadAllText(file) == First, "locked replacement preserves destination");
            using (var old = new StreamReader(File.Open(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)))
                Require(sender.ExportFile(file, true) && old.ReadToEnd() == First &&
                    File.ReadAllBytes(file).SequenceEqual(Encoding.UTF8.GetBytes(mixed)), "atomic replacement publishes latest draft");
            Require(receiver.ImportFile(file) && receiver.Draft.Config() == mixed && receiver.Imported.Config() == mixed,
                "donor and local makeup survive sharing without sender library");
            string wrong = file + ".exe";
            Require(!receiver.ExportFile(wrong, false) && !File.Exists(wrong), "reject double-extension export");
            File.Copy(file, wrong);
            Require(!receiver.ImportFile(wrong) && !receiver.ImportFile(file + ".missing.txt"), "reject disguised or missing file");
            File.Delete(wrong);
            string[] fields = First.TrimEnd().Split('\n');
            Require(fields.Length == 17, "share fixture has all fields");
            foreach (string field in fields)
                RejectShare(receiver, file, Encoding.UTF8.GetBytes(First.Replace(field + "\n", "")), "missing " + field.Split('=')[0]);
            foreach (string invalid in new[] { "", LegacyFirst, capture, MainWindow.Describe(Snapshots.Capture(capture)),
                    First + Stylist, First.Replace("hair=", "eyes="), First.Replace("state=44E21C90", "state=1234ABCD"),
                    First.Replace("eyes=9489247F", "eyes=00000000"), mixed.Replace(shadow, "6572BFD8:D61ED6080CA0D512:00000000"),
                    First + "path=../secret\n", First + "$(Write-Output unsafe)\n", First + "\0", First + "\t" })
                RejectShare(receiver, file, Encoding.UTF8.GetBytes(invalid), "invalid shared input");
            RejectShare(receiver, file, Encoding.UTF8.GetBytes(First).Concat(new byte[] { 0xC0, 0xAF }).ToArray(), "invalid UTF-8");
            RejectShare(receiver, file, Encoding.Unicode.GetPreamble().Concat(Encoding.Unicode.GetBytes(First)).ToArray(), "UTF-16");
            RejectShare(receiver, file, Encoding.UTF8.GetBytes(First.PadRight(FaceShareFile.MaxBytes + 1)), "oversized");
            Require(receiver.Draft.Config() == mixed && receiver.Imported.Config() == mixed, "failed imports preserve previous draft");
            File.WriteAllText(file, First.Replace("\n", "\r\n"), new UTF8Encoding(true));
            Require(receiver.ImportFile(file) && receiver.Draft.Config() == First, "UTF-8 BOM and Windows newlines");
            sender.LoadSelection(Snapshots.Capture(capture));
            Require(sender.ExportFile(file, true) && File.ReadAllBytes(file).SequenceEqual(Encoding.UTF8.GetBytes(First)),
                "capture export excludes NPC, session, timestamp, paths and unrelated kits");
        }
        Require(!File.Exists(other) && originalLibrary.SequenceEqual(File.ReadAllBytes(library)) &&
            Directory.GetFileSystemEntries(folder).Length == 2, "no implicit save, apply, backup or temporary residue");
        File.Delete(file);
        File.Delete(library);
        Directory.Delete(folder);
        Console.WriteLine("PASS face sharing: built-ins, personal, mixed draft, privacy, atomic save, strict import and recovery");
    }

    private static void RejectShare(FacePage page, string file, byte[] bytes, string test)
    {
        File.WriteAllBytes(file, bytes);
        string before = page.Draft.Config();
        Require(!page.ImportFile(file) && page.Draft.Config() == before && File.ReadAllBytes(file).SequenceEqual(bytes),
            "reject without modifying source or draft: " + test);
    }

    private static void VerifyMakeup(string fixtures)
    {
        string history = Path.Combine(fixtures, "makeup-history.jsonl");
        string[] rows = Enumerable.Range(0, 15).Select(i => SyntheticCapture(LegacyFirst, i)).ToArray();
        File.WriteAllLines(history, rows, new UTF8Encoding(false));
        var people = Snapshots.History(history);
        Require(people.Count == 15, "15 synthetic records with makeup read from history");
        foreach (string row in rows) {
            Person capture = Snapshots.Capture(row);
            FaceImport fromJson = FaceImport.Parse(row);
            Require(FaceImport.FromPerson(capture).Config() == fromJson.Config(), "captured makeup direct import for " + capture.Id);
            Require(FaceImport.Parse(MainWindow.Describe(capture)).Config() == fromJson.Config(), "capture report retains makeup for " + capture.Id);
            Require(MakeupPart.All.Any(part => !fromJson.MakeupFor(part).FollowsPreset), "captured makeup present for " + capture.Id);
        }

        var blush = MakeupPart.All[0];
        var shadow = MakeupPart.All[1];
        var lipstick = MakeupPart.All[2];
        string firstMakeup = rows[0];
        FaceImport captured = FaceImport.Parse(firstMakeup);
        Require(captured.MakeupFor(blush).ToString() == "3C8FC909:0000000000000000:00000000", "same preset captured blush");
        Require(captured.MakeupFor(shadow).Kit == "6572BFD8" && captured.MakeupFor(lipstick).Kit == "ABBCFE26", "same preset shadow and lipstick");
        Require(FaceImport.Parse(LegacyFirst + "eyeShadow=0x6572bfd8\n").MakeupFor(shadow).Kit == "6572BFD8", "single Kit compact shorthand");
        Require(FaceImport.Parse(LegacyFirst + "眼影=6572BFD8:D61ED6080CA0D512:A5C20F81\n").MakeupFor(shadow).HasDonor, "donor compact format");
        Require(FaceImport.Parse(LegacyFirst + "眼影=6572BFD8:8050969BEB47098F:E6B50A84\n").MakeupFor(shadow).HasDonor == false, "same face donor is local");
        foreach (MakeupPart part in MakeupPart.All) {
            MakeupHistoryOption[] repeated = MakeupHistoryOption.ForPart(people, part).Where(option => option.ToString().Contains("NPC-000009")).ToArray();
            Require(repeated.Length == 3 && repeated.Select(option => option.Choice.Model + option.Choice.Preset).Distinct().Count() == 3,
                "history makeup displays distinct captures sharing NPC-000009");
            Require(repeated.All(option => option.ToString().Contains("Kit 0x" + option.Choice.Kit)), "history option displays Kit ID");
        }
        Require(MakeupHistoryOption.ForPart(people, blush).Count() == 4 && MakeupHistoryOption.ForPart(people, shadow).Count() == 8 &&
            MakeupHistoryOption.ForPart(people, lipstick).Count() == 15, "actual per-part history counts");
        FaceImport staged = captured.WithMakeup(shadow, MakeupHistoryOption.ForPart(people, shadow).First(option => option.Choice.Model != captured.Model).Choice);
        Require(staged.Model == captured.Model && staged.Preset == captured.Preset && staged.MakeupFor(shadow).HasDonor &&
            staged.MakeupFor(blush).Kit == captured.MakeupFor(blush).Kit, "history makeup preserves face and sibling slot");
        Require(staged.WithMakeup(shadow, MakeupChoice.Follow).MakeupFor(shadow).FollowsPreset,
            "follow preset ignores missing capture and resets chosen slot");
        Require(staged.WithMakeup(shadow, captured.MakeupFor(shadow)).Config() == captured.Config(), "restore originally captured slot");
        Require(FaceImport.Parse(staged.Config()).Config() == staged.Config(), "17-line round trip");
        var sets = MakeupHistorySet.FromHistory(people);
        Require(sets.All(set => MakeupPart.All.Count(part => !set.For(part).FollowsPreset) >= 2), "sets require two identified makeup slots");
        Require(sets.Count(set => set.Source.Key == "0x00000000000003E8") == 2, "same model and kits with different presets remain selectable");
        Require(sets.Count(set => set.Source.Key == "0x00000000000003EC" && set.Source.Outfit == "0x000007D4") == 1,
            "identical model, preset and ordered kits are deduplicated");
        Require(sets.All(set => set.Source.Key != "0x00000000000003F0"), "lipstick alone does not produce a set");
        MakeupHistorySet partial = sets.First(set => set.Source.Key == "0x00000000000003EE");
        FaceImport setDraft = staged.WithMakeupSet(partial);
        Require(setDraft.Model == captured.Model && setDraft.Preset == captured.Preset && setDraft.MakeupFor(blush).FollowsPreset &&
            setDraft.MakeupFor(shadow).Kit == partial.For(shadow).Kit, "set replaces all makeup slots atomically and preserves the face");
        MakeupHistorySet samePreset = sets.First(set => set.Source.Key == "0x" + captured.Model && set.Source.Outfit == "0x" + captured.Preset);
        Require(captured.WithMakeupSet(samePreset).Config() == captured.Config(), "same source combination stays local to the selected face");

        string report = MainWindow.Describe(Snapshots.Capture(firstMakeup));
        Reject(report.Replace("类别 0x83973CBA", "类别 0x8CBFFD53"), "blush label category mismatch");
        Reject(Regex.Replace(report, "(^腮红 .*?)0x44E21C90", "${1}0x1234ABCD", RegexOptions.Multiline), "invalid captured makeup state");
        Reject(LegacyFirst + "blush=00000000:D61ED6080CA0D512:A5C20F81\n", "donor with no kit");
        Reject(LegacyFirst + "blush=3C8FC909:D61ED6080CA0D512:00000000\n", "donor preset missing");
        Reject(LegacyFirst + "blush=3C8FC909:6B13B6B43F959856:A5C20F81\n", "reserved donor model");
        Reject(LegacyFirst + "blush=A392AAD2\n", "duplicate Kit across makeup and face");
        Reject(LegacyFirst + "blush=3C8FC909\neyeshadow=3C8FC909\n", "duplicate Kit across makeup slots");
        Reject(LegacyFirst + "blush=\n", "empty makeup not considered unpainted");
        Reject(LegacyFirst + "blush=3C8FC909\n腮红=3C8FC909\n", "duplicate makeup input tag");
    }

    private static void VerifyCommand(string fixtures)
    {
        string target = Path.Combine(fixtures, "PowerShell 接口");
        Directory.CreateDirectory(target);
        string file = Path.Combine(target, "Apply.ps1");
        File.WriteAllText(file,
            "param([string]$Action, [string]$Data)\n[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)\n" +
            "$null = Get-Command Get-FileHash -ErrorAction Stop\n" +
            "if ($Action -eq 'Apply') {\n  [IO.File]::WriteAllBytes((Join-Path $PSScriptRoot 'received.cfg'), [Convert]::FromBase64String($Data))\n" +
            "  [Console]::Out.WriteLine('已应用。'); exit 0\n}\n" +
            "if ($Action -eq 'Undo') { [Console]::Error.WriteLine('无可撤销记录。'); exit 4 }\n" +
            "exit 2\n", new UTF8Encoding(true));
        string payload = Convert.ToBase64String(Encoding.ASCII.GetBytes(First));
        string inheritedModulePath = Environment.GetEnvironmentVariable("PSModulePath");
        try {
            Environment.SetEnvironmentVariable("PSModulePath", Path.Combine(target, "nonexistent-modules"));
            Require(StudioCommand.Run(target, payload) == "已应用。", "PowerShell UTF-8 output and standard modules with unrelated inherited module path");
        } finally { Environment.SetEnvironmentVariable("PSModulePath", inheritedModulePath); }
        Require(File.ReadAllBytes(Path.Combine(target, "received.cfg")).SequenceEqual(Encoding.ASCII.GetBytes(First)), "ASCII base64 transport");
        Require(StudioCommand.Run(target, null) == "操作失败（4）。\r\n无可撤销记录。", "PowerShell undo failure and UTF-8 error");
    }


    private static void VerifyScales(string directory, string first, string stylist)
    {
        Func<string, string, string> record = (model, instance) =>
            first.Insert(1, "\"model_scale\":" + model + ",\"instance_scale\":" + instance + ",");
        string scaled = record("0.94231", "1.05");
        Person sample = Snapshots.Capture(scaled);
        string report = MainWindow.Describe(sample);
        Require(sample.ModelScale == 0.94231 && sample.InstanceScale == 1.05 &&
            report.Contains("模型尺度  0.942×    实例尺度  1.050×"), "independent unitless scales");
        Require(FaceImport.Parse(report).Config() == First && FaceImport.Parse(scaled).Config() == First &&
            FaceImport.Parse(Regex.Replace(report, @"模型尺度[^\r\n]+", "")).Config() == First, "scales stay out of face import");
        Reject(report.Replace("1.050×", "1.050× extra"), "invalid scale metadata");
        Person min = Snapshots.Capture(record("0.8", "0.7")), max = Snapshots.Capture(record("1.25", "1.3"));
        Require(min.ModelScale == 0.8 && min.InstanceScale == 0.7 && max.ModelScale == 1.25 && max.InstanceScale == 1.3,
            "inclusive scale bounds");
        foreach (string value in new[] { "null", "\"1\"", "true", "{}", "[]", "-1", "0.69999", "1.30001" }) {
            Person invalid = Snapshots.Capture(record(value, value));
            Require(invalid.ModelScale == null && invalid.InstanceScale == null && invalid.Identity == sample.Identity &&
                invalid.Kits.Count == sample.Kits.Count, "ignore invalid scales only: " + value);
        }
        Person low = Snapshots.Capture(record("0.79999", "1")), high = Snapshots.Capture(record("1.25001", "1.27"));
        Require(low.ModelScale == null && low.InstanceScale == 1 && high.ModelScale == null && high.InstanceScale == 1.27 &&
            Snapshots.Capture(record("1", "null")).ModelScale == 1, "separate model and instance limits");

        string history = Path.Combine(directory, "history.jsonl");
        File.WriteAllText(history, stylist + "\n" + scaled + "\n");
        File.WriteAllText(Path.Combine(directory, "latest.json"), scaled);
        var people = Snapshots.History(history);
        Require(people.Count == 2 && people[0].ModelScale == sample.ModelScale &&
            MainWindow.Describe(people[1]).Contains("模型尺度  未知    实例尺度  未知"), "mixed history");
        using (var reader = new MainWindow(directory, p => { }, look => { }) { ShowInTaskbar = false, Opacity = 0 }) {
            reader.Show();
            reader.SetPageVisible(true);
            var labels = Descendants(reader).OfType<Label>().ToList();
            Require(labels.Any(l => l.Text.Contains("模型尺度  0.942×    实例尺度  1.050×")), "latest scales");
            reader.ChooseHistoryFixture(people[1].Key);
            var grid = Descendants(reader).OfType<DataGridView>().Single(g => g.Columns.Contains("parts"));
            Require((string)grid.Rows[0].Cells["model_scale"].Value == "0.942×" &&
                (string)grid.Rows[1].Cells["instance_scale"].Value == "未知" &&
                labels.Any(l => l.Text.Contains("模型尺度  未知    实例尺度  未知")), "history selects its own scales");
            reader.SelectNearbyFixture(1);
            string scan = Path.Combine(directory, "nearby.json");
            File.WriteAllText(scan, File.ReadAllText(scan).Replace("\"instance_scale\":null", "\"instance_scale\":1.21"));
            reader.SetPageVisible(true);
            grid = Descendants(reader).OfType<DataGridView>().Single(g => g.Columns.Contains("key"));
            Require((string)grid.Rows[1].Cells["instance_scale"].Value == "1.210×" &&
                labels.Any(l => l.Text.Contains("模型尺度  1.000×    实例尺度  1.210×")), "scale-only nearby update");
        }
        Console.WriteLine("PASS NPC scales: bounds, invalid fields, nearby refresh, latest, history, report and face import.");
    }

    private static void VerifyReader(string directory)
    {
        const string session = "2026-12-14T00:00:00.000Z", id = "NPC-000009", model = "0xE9648A99E2870F62";
        var json = new System.Web.Script.Serialization.JavaScriptSerializer();
        Func<int, string> stamp = offset => DateTimeOffset.UtcNow.AddSeconds(offset).ToString("o");
        string latest = Path.Combine(directory, "latest.json"), nearby = Path.Combine(directory, "nearby.json");
        string request = Path.Combine(directory, "request.txt"), makeup = Path.Combine(directory, "makeup-request.txt");
        File.WriteAllText(latest, json.Serialize(new {
            schema_version = 1, session_id = session, npc_id = id, model_key = model, target_source = "aim_lock",
            live = true, captured_at = stamp(0), observed_at = stamp(0)
        }));
        Func<int, int, string> lockScan = (age, held) => json.Serialize(new {
            schema_version = 1, session_id = session, status = "unavailable", observed_at = stamp(age),
            makeup_lock = new { npc_id = id, model_key = model, observed_at = stamp(held) }
        });
        using (var reader = new MainWindow(directory, p => { }, look => { throw new Exception("Foreign receipt accepted"); })
                { ShowInTaskbar = false, Opacity = 0 }) {
            reader.Show();
            var buttons = Descendants(reader).OfType<Button>().ToList();
            Button grab = buttons.Single(b => b.Text == "只抓妆容"), capture = buttons.Single(b => b.Text == "采集所选外观");
            foreach (string bad in new[] { "", "{", lockScan(-6, 0), lockScan(0, -6), lockScan(60, 0),
                    lockScan(0, 0).Replace(id, "NPC-000008"), lockScan(0, 0).Replace(session, "other"),
                    lockScan(0, 0).Replace("unavailable", "inactive") }) {
                File.WriteAllText(nearby, bad);
                reader.SetPageVisible(true);
                Require(!grab.Enabled && !capture.Enabled && !File.Exists(makeup), "no actionable stale, absent, or foreign lock");
            }
            File.WriteAllText(nearby, lockScan(0, 0));
            reader.SetPageVisible(true);
            Require(grab.Enabled && !capture.Enabled, "confirmed lock works even without enumeration");
            File.WriteAllText(nearby, lockScan(0, -6));
            grab.PerformClick();
            Require(!File.Exists(makeup), "lock checked again on click");
            File.WriteAllText(nearby, lockScan(0, 0));
            reader.SetPageVisible(true);
            grab.PerformClick();
            string[] fields = File.ReadAllLines(makeup);
            Require(fields.Length == 5 && fields[4] == "lock" && fields[1] == id && !File.Exists(request),
                "lock button only requests makeup");
            File.WriteAllText(Path.Combine(directory, "makeup-result.json"), json.Serialize(new {
                schema_version = 1, kind = "makeup", session_id = session, npc_id = id, model_key = model,
                mode = "lock", request_id = fields[3], observed_at = stamp(0), captured_at = stamp(0),
                appearance_status = "captured", appearance_source = "metaped_live",
                appearance_items = new[] { new { kind = "kit", kit = "0x7B8D470F", item_id = "0x7B8D470F",
                    state = "0x44E21C90", state_status = "known", category = "0x83973CBA" } }
            }));
            File.WriteAllText(nearby, lockScan(0, 0).Replace(session, "other"));
            reader.SetPageVisible(true);
            reader.SelectNearbyFixture(0);
            string valid = File.ReadAllText(nearby);
            var freeze = buttons.Single(b => b.Text == "冻结列表");
            var grid = Descendants(reader).OfType<DataGridView>().Single(g => g.Columns.Contains("key"));
            freeze.PerformClick();
            File.WriteAllText(nearby, valid.Replace(Snapshots.Text(Snapshots.Object(valid), "observed_at"), stamp(-6)));
            reader.SetPageVisible(true);
            Require((string)grid.Rows[0].Cells[0].Value == "已冻结" && !capture.Enabled && !grab.Enabled,
                "frozen rows must not appear live after expiry");
            freeze.PerformClick();
            Require(grid.Rows.Count == 0, "expired rows cannot appear nearby after unfreezing");
            reader.SelectNearbyFixture(0);
            File.WriteAllText(nearby, valid.Replace("NPC-000002", id));
            capture.PerformClick();
            Require(!File.Exists(request) && !capture.Enabled && !grab.Enabled, "ambiguous nearby IDs rejected at click");
            reader.SelectNearbyFixture(0);
            capture.PerformClick();
            fields = File.ReadAllLines(request);
            Require(fields.Length == 4 && fields[0] == session && fields[1] == id && fields[2] == model &&
                fields[3].Length == 32 && !capture.Enabled && !grab.Enabled, "exclusive four-field nearby capture request");
        }
        Console.WriteLine("PASS reader: lock without enumeration, stale/ambiguous data, switched session and exclusive requests.");
    }

    private static void VerifySnapshotMakeupRecovery(string fixtures)
    {
        var now = new DateTimeOffset(2026, 12, 16, 12, 0, 0, TimeSpan.Zero);
        const string sid = "2026-12-16T11:59:40.000Z";
        const string id = "NPC-000015", model = "0x88A5307E98ED8A22";
        var lip = new Dictionary<string,object> { {"kind","kit"}, {"kit","0xAABB0001"}, {"item_id","0xAABB0001"},
            {"category","0x9F7CE58F"}, {"state","0x44E21C90"}, {"state_status","known"} };
        var loose = new Dictionary<string,object> { {"kind","part"}, {"item_id","0xAB673625"} };
        var eye = new Dictionary<string,object>(lip);
        eye["category"] = "0xF87BA513";
        var row = new Dictionary<string,object> { {"schema_version",1},{"live",false},{"target_source","nearby_request"},{"appearance_source","metaped_live"},
            {"appearance_status","captured"},{"appearance_parts_complete",true},{"session_id",sid},{"npc_id",id},
            {"model_key",model},{"request_id","full-snapshot-synthetic"},{"captured_at",now.AddSeconds(-3).ToString("o")},
            {"observed_at",now.AddSeconds(-3).ToString("o")},{"appearance_items",new object[] {lip,loose,eye}} };
        Func<NpcLook> read = () => LookRequest.ReadSnapshotOverlay(row,sid,id,model,now,now.AddSeconds(1));
        var look = read();
        Require(look != null && look.Overlay && look.Layers.Length == 1 && look.Layers[0].Category == "0x9F7CE58F",
            "fresh same-target snapshot recovers only an independently typed lipstick layer");
        row["npc_id"] = "NPC-000016"; Require(read() == null, "snapshot different donor refused"); row["npc_id"] = id;
        row["session_id"] = "2026-12-16T11:59:41Z"; Require(read() == null, "snapshot different session refused"); row["session_id"] = sid;
        row["model_key"] = "0x88A5307E98ED8A23"; Require(read() == null, "snapshot different model refused"); row["model_key"] = model;
        row["appearance_parts_complete"] = false; Require(read() == null, "incomplete snapshot refused"); row["appearance_parts_complete"] = true;
        row["captured_at"] = now.AddSeconds(-11).ToString("o"); Require(read() == null, "stale snapshot refused"); row["captured_at"] = now.AddSeconds(-3).ToString("o");
        row["observed_at"] = now.AddSeconds(1).ToString("o"); Require(read() == null, "newer observation refused"); row["observed_at"] = now.AddSeconds(-3).ToString("o");
        lip["state"] = "0x13627DC6"; Require(read() == null, "non-base styling never downgraded"); lip["state"] = "0x44E21C90";
        row["appearance_items"] = new object[] {lip,lip}; Require(read() == null, "duplicate category refused");
        row["appearance_items"] = new object[] {loose,eye}; Require(read() == null, "loose IDs and eye caps are not makeup");
        string directory = Path.Combine(fixtures, "makeup-overlay-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        var json = new System.Web.Script.Serialization.JavaScriptSerializer();
        var source = new Person { Id = id, Session = sid, Key = model };
        var stampBefore = DateTimeOffset.UtcNow.AddSeconds(-1).ToString("o");
        row["captured_at"] = stampBefore;
        row["observed_at"] = stampBefore;
        row["appearance_items"] = new object[] {lip,loose,eye};
        File.WriteAllText(Path.Combine(directory, "latest.json"), json.Serialize(row), new UTF8Encoding(false));
        var request = new LookRequest(directory, source, "nearby");
        var token = File.ReadAllLines(Path.Combine(directory, "makeup-request.txt"))[3];
        var after = DateTimeOffset.UtcNow.ToString("o");
        File.WriteAllText(Path.Combine(directory, "makeup-result.json"), json.Serialize(new {
            schema_version = 1, kind = "makeup", appearance_source = "metaped_live", appearance_status = "none",
            session_id = sid, npc_id = id, model_key = model, mode = "nearby", request_id = token,
            captured_at = after, observed_at = after, appearance_items = new object[0]
        }), new UTF8Encoding(false));
        NpcLook recovered;
        string message;
        Require(request.Poll(directory, DateTimeOffset.UtcNow, out recovered, out message) &&
            recovered != null && recovered.Overlay && recovered.Layers.Length == 1,
            "a matched dedicated zero-layer reply tries the fresh full snapshot without modifying the game");
        Console.WriteLine("PASS snapshot makeup recovery: 11 checks");
    }



    private static void VerifyLookCapture(string fixtures)
    {
        var scanTime = DateTimeOffset.UtcNow;
        const string sameSession = "2026-12-14T00:00:00.000Z";
        var scanJson = new System.Web.Script.Serialization.JavaScriptSerializer();
        Func<DateTimeOffset, string, Nearby> scanAt = (time, session) => Snapshots.Scan(
            scanJson.Serialize(new { schema_version = 1, session_id = session, observed_at = time.ToString("o"),
                status = "ready", radius_m = 30, npcs = new object[0] }));
        Require(MainWindow.LookScanFailure(scanAt(scanTime.AddSeconds(-5), sameSession), scanTime, sameSession) == null,
            "a same-session scan exactly five seconds old remains accepted");
        Require(MainWindow.LookScanFailure(scanAt(scanTime.AddMilliseconds(-5001), sameSession), scanTime, sameSession).Contains("已过期"),
            "an old scan in the same session is blocked as stale rather than session changed");
        Require(MainWindow.LookScanFailure(scanAt(scanTime, "2026-12-14T01:00:00.000Z"), scanTime, sameSession).Contains("会话已变化"),
            "a fresh scan in a different session is blocked as changed");
        string path = Path.Combine(fixtures, "look-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(path);
        string result = Path.Combine(path, "makeup-result.json");
        var person = new Person { Id = "NPC-000013", Key = "0xA91C77914AB32D95", Session = "2026-12-14T00:00:00.000Z" };
        string requestFile = Path.Combine(path, "makeup-request.txt");
        string library = Path.Combine(path, "收藏");
        try {
            var request = new LookRequest(path, person, "lock");
            string[] fields = File.ReadAllLines(requestFile);
            Require(fields.Length == 5 && fields[4] == "lock" && fields[0] == person.Session && fields[1] == person.Id &&
                fields[2] == person.Key && fields[3].Length == 32 && !File.Exists(Path.Combine(path, "request.txt")), "independent target lock request");
            string stamp = DateTimeOffset.UtcNow.ToString("o");
            string json = new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(new {
                schema_version = 1, kind = "makeup", mode = "lock", npc_id = person.Id, model_key = person.Key, session_id = person.Session,
                request_id = fields[3], observed_at = stamp, captured_at = stamp, appearance_status = "captured",
                appearance_source = "metaped_live", unverified_layers = false,
                appearance_items = LookLayer.Categories.Select((x,i) => new {
                    category = x, kind = "kit", kit = "0xAABB000" + i, item_id = "0xAABB000" + i, state_status = "known", state = "0x44E21C90"
                }).ToArray()
            });
            NpcLook look;
            string info;
            File.WriteAllText(result, json.Replace(fields[3], "old"));
            Require(!request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look == null, "unrelated nonce cannot complete capture");
            foreach (string bad in new[] { json.Replace("NPC-000013", "NPC-000028"), json.Replace(person.Key, "0x1234567812345678"),
                    json.Replace(person.Session, "other"), json.Replace("lock","nearby"), json.Replace(stamp, "2026-01-01T00:00:00Z"),
                    json.Replace("0x83973CBA", "0x378AD10C"), json.Replace("0x83973CBA","0x8CBFFD53"), json.Replace("0xAABB0005","0xAABB0000"),
                    json.Replace("0x44E21C90","0x00000000"), json.Replace("metaped_live","historical"), json.Replace("\"known\"","\"unverified\""),
                    json.Replace("captured\"","none\""), json.Replace("captured\"","target_lost\""), json.Replace("captured\"","unavailable\"") }) {
                File.WriteAllText(result, bad);
                Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look == null, "invalid capture or failure does not import");
            }
            File.WriteAllText(result, json.Replace("captured\"", "partial\""));
            Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look != null && !look.Overlay, "partial status with verified absences preserves whole-look semantics");
            File.WriteAllText(result, json.Replace("false", "true").Replace("captured\"", "partial\""));
            Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look.Choices().All(x => x.Overlay),
                "unverified parts cannot trigger removal of missing layers");
            File.WriteAllText(result, json);
            Require(request.Poll(path, DateTimeOffset.UtcNow.AddSeconds(16), out look, out info) && look == null, "late matching response cannot be consumed");
            Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look != null && !look.Overlay && look.Layers.Length == 6 &&
                look.Summary().Contains("眼线、眉妆、睫毛妆"), "six known layer types in full capture");
            var part = look.Choices().Single(x => x.Scope == "仅唇妆");
            VerifyCapturedButtons(fixtures, look);
            VerifyCanceledCapture(fixtures, look);
            var store = new LookLibrary(library);
            store.Save(look, "我的整套");
            store.Save(part, "我的唇妆");
            RejectGameOperation(() => store.Save(part, "我的整套"), "duplicate name overwriting another preset");
            int rejected;
            var reopened = new LookLibrary(library).Load(out rejected);
            Require(rejected == 0 && reopened.Count == 2 && reopened.Single(x => x.Name == "我的整套").Identity == look.Identity &&
                reopened.Single(x => x.Name == "我的唇妆").Choices().Single().Identity == part.Identity, "scope-safe exact preset roundtrip");
            string damaged = Directory.GetFiles(library).First();
            File.WriteAllText(damaged, File.ReadAllText(damaged).Replace("0xAABB0002", "0xCCDDEEFF"));
            Require(store.Load(out rejected).Count == 1 && rejected == 1, "invalid preset ignored without affecting others");

            const ulong now = 300000;
            using (MemoryMappedFile map = MemoryMappedFile.CreateNew(null, 320))
            using (MemoryMappedViewAccessor engine = map.CreateViewAccessor())
            using (var client = CreateLiveFixture(FixtureId(), now, map, engine)) {
                var ready = client.ReadStatus(now);
                foreach (var selected in new[] { look, part, look }) {
                    client.SendLook(ready, selected, now);
                    byte[] bytes = new byte[96];
                    engine.ReadArray(128, bytes, 0, 96);
                    Require(engine.ReadInt32(52) == (selected.Overlay ? 4 : 3) && engine.ReadUInt32(88) == selected.Layers.Length &&
                        bytes.SequenceEqual(selected.Payload()), "wire preserves selected layers and clears unused entries");
                    if (selected.Overlay) Require(engine.ReadUInt32(128) == 0xAABB0002 && engine.ReadUInt32(132) == 0x9F7CE58F &&
                        engine.ReadUInt64(136) == 0xA91C77914AB32D95UL && bytes.Skip(16).All(x => x == 0), "exact single lip layer");
                    engine.WriteArray(224, bytes, 0, 96);
                    ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
                    Require(client.Poll(now) == LiveMakeupResult.Applied, "accept exact layer response");
                }
                client.SendLook(ready, part, now);
                ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
                RejectGameOperation(() => client.Poll(now), "matching nonce with stale payload");
            }
            Console.WriteLine("PASS makeup-only request isolation, timeout, bad response rejection, six layers, saved scope, IPC payload and echo");
        } finally {
            foreach (string file in new[] { requestFile, result }) if (File.Exists(file)) File.Delete(file);
            if (Directory.Exists(library)) {
                foreach (string file in Directory.GetFiles(library, "*.json")) File.Delete(file);
                Directory.Delete(library);
            }
            Directory.Delete(path);
        }
    }

    private static void VerifyCanceledCapture(string fixtures, NpcLook captured)
    {
        foreach (string scenario in new[] { "clean", "accepted", "foreign", "stale", "changed", "checkpoint", "canceled" }) {
            ulong now = 620000;
            using (var map = MemoryMappedFile.CreateNew(null, 320))
            using (var engine = map.CreateViewAccessor())
            using (var panel = new LiveMakeupPanel(fixtures, Path.Combine(fixtures, "cancel"), () => now)) {
                panel.ShowConnectionFixture(CreateLiveFixture(FixtureId(), now, map, engine));
                panel.AcceptLook(captured);
                var submit = Descendants(panel).OfType<Button>().Single(x => x.Text == "预览抓取整妆");
                submit.PerformClick();
                ulong nonce = engine.ReadUInt64(56);
                Require(engine.ReadInt32(48) == 1 && nonce != 0, "actual captured request outstanding");
                now += 25001;
                engine.Write(24, scenario == "stale" ? now - 3000 : now);
                if (scenario == "accepted") engine.Write(48, 2);
                if (scenario == "canceled") engine.Write(48, 4);
                if (scenario == "foreign") engine.Write(64, 102UL);
                if (scenario == "changed") engine.Write(32, 303UL);
                if (scenario == "checkpoint") engine.Write(40, 1);
                string message = panel.RefreshFixture();
                if (scenario == "clean") {
                    Require(message.Contains("未收到游戏回执") && submit.Enabled && engine.ReadInt32(48) == 4,
                        "successful local CAS with fresh unchanged target permits manual retry");
                    panel.RefreshFixture();
                    Require(engine.ReadInt32(48) == 4 && engine.ReadUInt64(56) == nonce, "local cancellation never resends");
                    submit.PerformClick();
                    Require(engine.ReadInt32(48) == 1 && engine.ReadUInt64(56) != nonce, "manual retry sends a distinct request");
                    Require(panel.CanClose(), "cancel manual retry fixture");
                } else {
                    Require(!submit.Enabled, "no retry on ambiguous cancellation: " + scenario);
                    if (scenario == "accepted") Require(engine.ReadInt32(48) == 2, "never withdraw accepted request");
                    if (scenario == "foreign") Require(engine.ReadInt32(48) == 1, "foreign request not canceled");
                }
            }
        }
        Console.WriteLine("PASS local CAS clean manual retry only; accepted/foreign/stale/changed/checkpoint/external cancellation blocked");
    }

    private static void VerifyCapturedButtons(string fixtures, NpcLook captured)
    {
        const ulong now = 420000;
        foreach (int count in new[] { 1, 3, 6 }) {
            using (var map = MemoryMappedFile.CreateNew(null, 320))
            using (var engine = map.CreateViewAccessor())
            using (var panel = new LiveMakeupPanel(fixtures, Path.Combine(fixtures, "wire"), () => now)) {
                panel.ShowConnectionFixture(CreateLiveFixture(FixtureId(), now, map, engine));
                panel.AcceptLook(captured);
                var controls = Descendants(panel).ToArray();
                var selected = count == 1 ? new[] { 2 } : count == 3 ? new[] { 0, 3, 5 } : Enumerable.Range(0, 6).ToArray();
                if (count < 6)
                    foreach (int index in selected)
                        controls.OfType<CheckBox>().Single(x => (string)x.Tag == LookLayer.Categories[index]).Checked = true;
                var submit = controls.OfType<Button>().Single(x => x.Text == (count == 6 ? "预览抓取整妆" : "预览勾选部位"));
                Require(submit.Enabled && engine.ReadInt32(48) == 0, "capture and selection alone never submit");
                engine.Write(56, 123UL);
                submit.PerformClick();
                Require(engine.ReadInt32(48) == 0 && panel.RefreshFixture().Contains("未提交"), "new request between display and click");
                foreach (int code in new[] { 14, 15, 9, 4, 6, 8, 0 }) {
                    submit.PerformClick();
                    Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == (count == 6 ? 3 : 4) &&
                        engine.ReadUInt64(64) == 101 && engine.ReadUInt64(72) == 202 &&
                        engine.ReadUInt64(80) == now + 15000 && engine.ReadUInt32(88) == count, "V2 button operation, identity, expiry and count");
                    uint[] categories = { 0x83973CBA, 0x8CBFFD53, 0x9F7CE58F, 0x424F80A0, 0x0242A48F, 0x637BC818 };
                    for (int i = 0; i < count; ++i) {
                        int at = 128 + 16 * i;
                        Require(engine.ReadUInt32(at) == 0xAABB0000U + selected[i] &&
                            engine.ReadUInt32(at + 4) == categories[selected[i]] && engine.ReadUInt64(at + 8) == 0xA91C77914AB32D95UL,
                            "captured layer key, category, donor model at native offsets");
                    }
                    var payload = new byte[96];
                    engine.ReadArray(128, payload, 0, 96);
                    Require(payload.Skip(16 * count).All(x => x == 0), "unused layer bytes cleared");
                    engine.WriteArray(224, payload, 0, 96);
                    ReplyLiveFixture(engine, code, engine.ReadUInt64(56));
                    if (code == 0) {
                        if (count == 1) engine.Write(32, 303UL);
                        if (count == 3) engine.Write(0, 0);
                        // For six layers, a contradictory success lacks the mandatory restore point.
                    }
                    string message = panel.RefreshFixture();
                    Require(!message.Contains("已应用") && engine.ReadInt32(48) == 3, "no false success or automatic retry");
                    if (code != 0) {
                        Require(submit.Enabled, "verified refusal allows a fresh manual click");
                        engine.Write(44, 10);
                        Require(panel.RefreshFixture().Contains(message), "pause retains the refusal reason");
                        engine.Write(44, 0);
                        Require(panel.RefreshFixture().Contains(message) && engine.ReadInt32(48) == 3,
                            "recovery preserves the refusal, never resubmits");
                    }
                    else Require(message.Contains("无法确认"), "ambiguous success remains unconfirmed");
                }
            }
        }
        Console.WriteLine("PASS capture JSON -> actual buttons -> V2 1/3/6 layers, refusals 14/15/9/4/6/8, stale or contradictory receipts");
    }

    private static void VerifyLiveMakeup()
    {
        MakeupCatalogChoice[] choices = MakeupCatalogChoice.Load();
        Require(choices.Length == 69 && choices[0].Hash == 0xD7286217 && choices[1].Hash == 0x747A2E80 &&
            choices[65].Hash == 0x1B3FCBDD && choices[68].Hash == 0x9F50F269, "catalogue number is independent of source row order");
        int pid = FixtureId();
        const ulong now = 50000;
        using (MemoryMappedFile map = MemoryMappedFile.CreateNew(null, 320))
        using (MemoryMappedViewAccessor engine = map.CreateViewAccessor())
        using (var client = CreateLiveFixture(pid, now, map, engine)) {
            LiveMakeupStatus known = client.ReadStatus(now);
            Require(known.Ready && known.HeartbeatFresh && !known.CanRestore, "live readiness before the first preview");
            RejectGameOperation(() => client.ReadStatus(now + 2501), "an unverified paused game stream");
            Require(!client.ReadStatus(now + 3000, known).HeartbeatFresh, "known target can pause briefly after switching windows");
            RejectGameOperation(() => client.ReadStatus(now + 15001, known), "expired paused live status");

            engine.Write(32, 303UL);
            RejectGameOperation(() => client.Send(known, LiveMakeupOperation.Apply, choices[1].Hash, now), "new target after the UI observation");
            Require(engine.ReadInt32(48) == 0, "target rejection leaves transport idle");
            engine.Write(32, known.Target);
            RejectGameOperation(() => client.Send(known, LiveMakeupOperation.Apply, choices[1].Hash, now + 5001), "over five seconds without a story update");
            Require(engine.ReadInt32(48) == 0, "stopped heartbeat cannot publish");
            client.Send(known, LiveMakeupOperation.Apply, choices[1].Hash, now + 4000);
            ulong nonce = engine.ReadUInt64(56);
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 1 && nonce != 0 && engine.ReadUInt64(64) == known.Session &&
                engine.ReadUInt64(72) == known.Target && engine.ReadUInt64(80) == now + 19000 && engine.ReadUInt32(88) == choices[1].Hash,
                "apply publishes an exact session, target, deadline, nonce, operation and numbered hash even across a brief pause");
            RejectGameOperation(() => client.Send(known, LiveMakeupOperation.Apply, choices[0].Hash, now), "another request while pending");
            engine.Write(48, 2);
            Require(!client.CancelBeforeClose() && client.Poll(now + 23000) == null, "executing request remains pending through its safe verification grace period");
            ReplyLiveFixture(engine, 0, nonce + 1);
            RejectGameOperation(() => client.Poll(now + 23001), "response from a different request");
            Require(!client.Waiting, "foreign response releases local ownership");

            engine.Write(24, now + 23002);
            client.Send(known, LiveMakeupOperation.Apply, choices[1].Hash, now + 23002);
            Require(engine.ReadUInt64(56) != nonce, "new request gets a new nonce");
            ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
            engine.Write(40, 1);
            Require(client.Poll(now + 23003) == LiveMakeupResult.Applied && client.ReadStatus(now + 23003).CanRestore,
                "exact apply response exposes restore point");
            LiveMakeupStatus beforeManual = client.ReadStatus(now + 23003);
            engine.Write(40, 0);
            RejectGameOperation(() => client.Send(beforeManual, LiveMakeupOperation.Restore, 0, now + 23004), "manual game change invalidates restore point");
            Require(engine.ReadInt32(48) == 3, "manual makeup is left in control");

            engine.Write(40, 1);
            client.Send(client.ReadStatus(now + 23005), LiveMakeupOperation.Restore, 0, now + 23005);
            Require(engine.ReadInt32(52) == 2 && engine.ReadUInt32(88) == 0, "restore carries no makeup hash");
            Require(client.Poll(now + 38005) == LiveMakeupResult.LocalTimeout && engine.ReadInt32(48) == 4, "unaccepted request expires and is canceled atomically");
            engine.Write(24, now + 38006);
            client.Send(client.ReadStatus(now + 38006), LiveMakeupOperation.Restore, 0, now + 38006);
            Require(client.CancelBeforeClose() && engine.ReadInt32(48) == 4, "closing cancels only an unaccepted request");
            client.Send(client.ReadStatus(now + 38006), LiveMakeupOperation.Restore, 0, now + 38006);
            ReplyLiveFixture(engine, 1, engine.ReadUInt64(56));
            engine.Write(40, 0);
            Require(client.Poll(now + 38007) == LiveMakeupResult.Restored && !client.ReadStatus(now + 38007).CanRestore,
                "matching restore response consumes the restore point");
        }
    }

    private static void VerifyTrialGate()
    {
        Func<ulong, ulong, bool, ulong, LiveMakeupStatus> seen = (s, t, r, m) =>
            new LiveMakeupStatus(1, s, t, r, true, 0, m);
        var gate = new MakeupTrialGate();
        var existing = seen(1, 2, true, 4);
        gate.Observe(existing);
        Require(gate.CanRestore(existing) && !gate.CanPreview(MakeupTrialMode.Pieces, existing) &&
            !gate.CanPreview(MakeupTrialMode.Whole, existing), "shared restore point of unknown origin fails closed");
        gate.Submitted(MakeupTrialMode.Whole, 5, true);
        gate.Observe(seen(1, 3, false, 5));
        var different = seen(1, 3, false, 5);
        gate.Observe(different, LiveMakeupResult.Restored);
        Require(!gate.CanPreview(MakeupTrialMode.Pieces, different) &&
            !gate.CanPreview(MakeupTrialMode.Whole, different), "a changed target cannot authorize a restore receipt");
        var clean = seen(2, 4, false, 0);
        gate.Observe(clean);
        Require(gate.CanPreview(MakeupTrialMode.Pieces, clean) && gate.CanPreview(MakeupTrialMode.Whole, clean),
            "a new verified host session starts with the preexisting makeup untouched");
        gate.Submitted(MakeupTrialMode.Pieces, 6);
        gate.Lost();
        var uncertain = seen(2, 4, false, 6);
        gate.Observe(uncertain);
        Require(!gate.CanPreview(MakeupTrialMode.Pieces, uncertain) && !gate.CanPreview(MakeupTrialMode.Whole, uncertain),
            "disconnected in-flight trial does not unlock another trial");
        var retry = new MakeupTrialGate();
        retry.Observe(clean);
        retry.Submitted(MakeupTrialMode.Whole, 11);
        retry.Observe(new LiveMakeupStatus(1, 2, 4, false, true, 10, 11), LiveMakeupResult.NotReady);
        Require(retry.CanPreview(MakeupTrialMode.Whole, seen(2, 4, false, 11)),
            "same target and marker: NotReady without a restore point leaves clean native trial retryable");
        retry.Submitted(MakeupTrialMode.Whole, 12);
        retry.Observe(seen(2, 4, true, 12), LiveMakeupResult.NotReady);
        Require(!retry.CanPreview(MakeupTrialMode.Pieces, seen(2, 4, true, 12)) &&
                !retry.CanPreview(MakeupTrialMode.Whole, seen(2, 4, true, 12)),
            "NotReady with conflicting restore evidence stays closed");
        var wrong = new MakeupTrialGate();
        wrong.Observe(clean);
        wrong.Submitted(MakeupTrialMode.Whole, 13);
        wrong.Observe(seen(2, 4, false, 14), LiveMakeupResult.NotReady);
        Require(!wrong.CanPreview(MakeupTrialMode.Pieces, seen(2, 4, false, 14)),
            "NotReady from another request cannot clear the guard");
        var already = new MakeupTrialGate();
        already.Observe(clean);
        already.Submitted(MakeupTrialMode.Pieces, 15);
        var sameLook = seen(2, 4, true, 15);
        already.Observe(sameLook, LiveMakeupResult.AlreadySelected);
        Require(already.Confirmed && already.CanRestore(sameLook) && already.CanPreview(MakeupTrialMode.Pieces, sameLook) &&
            !already.CanPreview(MakeupTrialMode.Whole, sameLook), "identical layers with a new display restore point preserve trial mode");
        foreach (var failure in new[] { LiveMakeupResult.Unconfirmed,
                 LiveMakeupResult.TargetChanged, LiveMakeupResult.WardrobeChanged, LiveMakeupResult.Duplicate }) {
            var guarded = new MakeupTrialGate();
            guarded.Observe(clean);
            guarded.Submitted(MakeupTrialMode.Pieces, 16);
            var after = seen(2, 4, false, 16);
            guarded.Observe(after, failure);
            Require(!guarded.Confirmed && !guarded.CanPreview(MakeupTrialMode.Pieces, after),
                "ambiguous errors do not unlock manual retries");
        }
        Console.WriteLine("PASS trial gate unknown startup, restore identity, verified clean refusal retry, local timeout, Already + restore and lost acknowledgement");
    }

    private static void VerifyNativeQueue()
    {
        var choice = MakeupCatalogChoice.Load()[0];
        Func<ulong, ulong, bool, int, bool, ulong, LiveMakeupStatus> status =
            (session, target, restore, reason, fresh, marker) =>
                new LiveMakeupStatus(1, session, target, restore, fresh, reason, marker, 10000);
        Func<ulong, LiveMakeupStatus> sample = at => new LiveMakeupStatus(1, 1, 2, false, true, 0, 0, at);
        var ready = sample(10000);
        var paused = status(1, 2, false, 10, true, 0);
        var stale = status(1, 2, false, 0, false, 0);
        var unavailable = status(1, 2, false, 5, true, 0);
        var q = new NativeMakeupQueue();
        MakeupCatalogChoice submit;
        Require(q.Start(choice, paused, 10000) && !q.Start(choice, paused, 10001), "one local request at a time");
        foreach (ulong at in new ulong[] {10000, 10400, 10800})
            Require(q.Advance(sample(at), true, false, at, out submit) == NativeWait.Pending && submit == null, "not yet stable");
        Require(q.Advance(new LiveMakeupStatus(1, 1, 2, false, true, 10, 0, 10825), true, false, 10825, out submit) == NativeWait.Blocked && !q.Waiting, "second pause cancels stability");
        Require(q.Start(choice, paused, 10850), "explicit wait for game");
        Require(q.Advance(stale, true, false, 10900, out submit) == NativeWait.Pending, "stale heartbeat cannot count");
        Require(q.Advance(unavailable, false, false, 10950, out submit) == NativeWait.Blocked && !q.Waiting, "switching character invalidates queue even before target changes");
        Require(q.Advance(sample(10985), true, false, 10985, out submit) == NativeWait.Pending && !q.Waiting && submit == null, "recovery never restarts a canceled queue");
        Require(q.Start(choice, ready, 11000), "new explicit click after recovery");
        foreach (ulong at in new ulong[] {11000, 11400, 11800, 12099})
            Require(q.Advance(sample(at), true, false, at, out submit) == NativeWait.Pending && submit == null, "new continuous window");
        Require(q.Advance(sample(12100), true, false, 12100, out submit) == NativeWait.Send && submit == choice && !q.Waiting,
            "stable same-target request submits at 1100 ms");
        Require(q.Advance(ready, true, false, 12350, out submit) == NativeWait.Pending && submit == null, "never resend");
        Require(q.Start(choice, ready, 10000), "test repeated heartbeat");
        foreach (ulong at in new ulong[] {10000, 10400})
            Require(q.Advance(ready, true, false, at, out submit) == NativeWait.Pending && submit == null, "frozen heartbeat cannot advance readiness");
        Require(q.Advance(sample(11800), true, false, 11800, out submit) == NativeWait.Blocked && submit == null, "single new sample cannot bridge a freeze");
        Require(!q.Waiting, "frozen request was canceled");
        foreach (var bad in new[] { sample(10100), new LiveMakeupStatus(1, 1, 2, false, false, 0, 0, 10450), unavailable }) {
            Require(q.Start(choice, ready, 10000), "fresh click");
            q.Advance(sample(10200), true, false, 10200, out submit);
            Require(q.Advance(bad, true, false, 10450, out submit) == NativeWait.Blocked && !q.Waiting, "bad status cancels queue");
        }
        Require(q.Start(choice, ready, 20000), "test expiry");
        Require(q.Advance(ready, true, false, 34999, out submit) == NativeWait.Pending &&
            q.Advance(ready, true, false, 35000, out submit) == NativeWait.Expired && submit == null, "hard 15-second deadline");
        Require(q.Start(choice, ready, 40000), "test changed target");
        Require(q.Advance(status(1, 3, false, 0, true, 0), true, false, 40100, out submit) == NativeWait.TargetChanged && !q.Waiting, "target change cancels");
        Require(q.Start(choice, ready, 42000), "test changed session");
        Require(q.Advance(status(2, 2, false, 0, true, 0), true, false, 42100, out submit) == NativeWait.TargetChanged && !q.Waiting, "session change cancels");
        Require(q.Start(choice, ready, 44000), "test changed restore status");
        Require(q.Advance(status(1, 2, true, 0, true, 0), true, false, 44100, out submit) == NativeWait.Blocked && !q.Waiting, "restore-state change cancels");
        Require(q.Start(choice, ready, 45000), "test gate change");
        Require(q.Advance(ready, false, false, 45100, out submit) == NativeWait.Blocked && !q.Waiting, "mode gate refusal cancels");
        Require(q.Start(choice, ready, 46000), "test disconnect");
        Require(q.Advance(null, false, false, 46100, out submit) == NativeWait.TargetChanged && !q.Waiting, "unavailable connection cancels");
        Require(q.Start(choice, ready, 48000), "test poll gap");
        Require(q.Advance(sample(48000), true, false, 48000, out submit) == NativeWait.Pending &&
            q.Advance(sample(49100), true, false, 49100, out submit) == NativeWait.Blocked && !q.Waiting, "unobserved timer gap cannot count");
        Require(q.Start(choice, ready, 49200) && q.Cancel() && q.Advance(ready, true, false, 49350, out submit) == NativeWait.Pending && submit == null, "manual cancellation is final");
        Console.WriteLine("PASS native local queue: fake clock, ready dips, pause, heartbeat, timeout, target/session, gate, disconnect and one attempt");
    }

    private static void VerifyPreselection(string fixtures)
    {
        ulong fakeNow = LiveMakeupConnection.GetTickCount64();
        using (MemoryMappedFile map = MemoryMappedFile.CreateNew(null, 320))
        using (MemoryMappedViewAccessor engine = map.CreateViewAccessor())
        using (var panel = new LiveMakeupPanel(Path.Combine(fixtures, "offline"), Path.Combine(fixtures, "favorites"), () => fakeNow)) {
            var controls = Descendants(panel).ToArray();
            Func<string, ComboBox> field = name => controls.OfType<ComboBox>().Single(c => c.AccessibleName == name);
            Func<string, Button> button = text => controls.OfType<Button>().Single(c => c.Text == text);
            ComboBox native = field("原生套妆"), looks = field("妆容候选与收藏");
            Button apply = button("试用原生套妆"), preview = button("预览勾选部位"),
                whole = button("预览抓取整妆"), restore = button("恢复试妆前妆容");
            Button next = button("下一条候选"), previous = button("上一条候选");
            CheckBox lip = controls.OfType<CheckBox>().Single(c => c.AccessibleName == "选择妆层：唇妆");
            CheckBox eye = controls.OfType<CheckBox>().Single(c => c.AccessibleName == "选择妆层：眼影");
            TextBox search = controls.OfType<TextBox>().Single(c => c.AccessibleName == "搜索原生套妆");
            Button clear = button("清空搜索");
            Label liveStatus = controls.OfType<Label>().Single(c => c.AccessibleName == "实时试妆状态");
            int statusHeight = liveStatus.Height;
            liveStatus.Text = "游戏暂无法换妆。可在角色可操控时重试。可先选妆。提交后请在 15 秒内切回游戏并恢复操控。无法确认当前试妆，已暂停新的试妆。若恢复可用，请先恢复并等待确认。";
            panel.PerformLayout();
            Require(!liveStatus.AutoSize && liveStatus.Height == statusHeight && liveStatus.Height >= StudioTheme.Px(64),
                "status area uses fixed height while long and short messages alternate");
            search.Text = "Sunset Blush";
            Require(native.Items.OfType<MakeupCatalogChoice>().Single().Number == 63 && !apply.Enabled,
                "native search can find an English name with no game write");
            search.Text = "未命名";
            Require(native.Items.OfType<MakeupCatalogChoice>().Select(x => x.Number).SequenceEqual(new[] {66, 67, 68, 69}),
                "all four hash-only catalog entries stay explicitly unnamed");
            search.Text = "not-a-catalog-preset";
            Require(native.Items.OfType<MakeupCatalogChoice>().Count() == 0 && !apply.Enabled, "no match does not select stale preset");
            clear.PerformClick();
            Require(search.Text.Length == 0 && native.Items.OfType<MakeupCatalogChoice>().Count() == 69,
                "clear search restores all 69 choices in one picker");
            native.SelectedIndex = 69;
            Require(native.Enabled && native.Items.Count == 70 && !apply.Enabled && !restore.Enabled,
                "all 69 native looks are selectable without a game; no write actions");
            var client = CreateLiveFixture(FixtureId(), fakeNow, map, engine);
            panel.ShowConnectionFixture(client);
            engine.Write(32, 0UL);
            engine.Write(40, 1);
            Require(panel.RefreshFixture().Contains("可先选妆") && native.Enabled && !apply.Enabled && !restore.Enabled,
                "legacy V2 publishes no target; deny restore even with orphaned restore flag");
            // File-based grab reply -> normal parser -> real selector button -> test host.
            string grabPath = Path.Combine(fixtures, "candidate-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(grabPath);
            Func<string, bool, NpcLook> capture = (id, readable) => {
                var donor = new Person { Id = id == "A" ? "NPC-000014" : "NPC-000016",
                    Session = "2026-12-14T00:00:00.000Z", Key = "0x88A5307E98ED8A22" };
                var grab = new LookRequest(grabPath, donor, "nearby");
                string token = File.ReadAllLines(Path.Combine(grabPath, "makeup-request.txt"))[3];
                string stamp = DateTimeOffset.UtcNow.ToString("o");
                string kit = readable ? id == "A" ? "0xAABB0002" : "0xAABB0003" : "0xF87BA513";
                var wire = new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(new {
                    schema_version = 1, kind = "makeup", mode = "nearby", npc_id = donor.Id,
                    model_key = donor.Key, session_id = donor.Session, request_id = token,
                    observed_at = stamp, captured_at = stamp, appearance_status = "partial",
                    appearance_source = "metaped_live", unverified_layers = true,
                    appearance_items = new[] { new { category = readable ? "0x9F7CE58F" : "0x378AD10C",
                        kind = "kit", kit = kit, item_id = kit, state_status = "known", state = "0x44E21C90" } }
                });
                string reply = Path.Combine(grabPath, "makeup-result.json");
                File.WriteAllText(reply, wire);
                NpcLook found;
                string info;
                Require(grab.Poll(grabPath, DateTimeOffset.UtcNow, out found, out info), "matching grab receipt");
                if (!readable) {
                    Require(found == null, "unknown/eye mask kit cannot become a candidate");
                    File.WriteAllText(reply, wire.Replace("partial", "none"));
                    Require(grab.Poll(grabPath, DateTimeOffset.UtcNow, out found, out info) && found == null &&
                        info.Contains("未识别到可单独应用的妆层"), "empty recognized-layer report is explicit");
                    foreach (var reason in new[] {
                        new[] { "妆容套件未通过实时校验，请稍后再试。", "读取到了妆容套件" },
                        new[] { "无法确认目标距离，请稍后再试。", "无法确认目标距离" },
                        new[] { "arbitrary host text must not escape", "未能读取可信妆层" }
                    }) {
                        string failed = wire.Replace("partial", "unavailable").Insert(1, "\"appearance_message\":\"" + reason[0] + "\",");
                        File.WriteAllText(reply, failed);
                        Require(grab.Poll(grabPath, DateTimeOffset.UtcNow, out found, out info) && found == null &&
                            info.Contains(reason[1]) && (reason[0] != "arbitrary host text must not escape" ||
                                !info.Contains(reason[0])), "capture failures are distinguished but never imported");
                    }
                    return null;
                }
                Require(found != null && found.Overlay && found.Choices().Single().Scope == "仅唇妆",
                    "unverified grabs are overlay-only");
                return new NpcLook(id, found.Layers, found.Overlay, false);
            };
            capture("A", false);
            capture("B", false);
            Require(looks.Items.OfType<NpcLook>().Count() == 0 && !preview.Enabled && engine.ReadInt32(48) == 0,
                "rejected grabs do not select, add or submit a candidate");
            Func<string, NpcLook> look = id => capture(id, true);
            panel.AcceptLook(look("A"));
            panel.AcceptLook(look("B"));
            previous.PerformClick();
            Require(looks.Enabled && lip.Enabled && lip.Checked && !eye.Enabled && next.Enabled && !preview.Enabled &&
                !whole.Enabled && ((NpcLook)looks.SelectedItem).Name == "A",
                "candidate navigation and supported checkboxes available with no target");
            native.SelectedIndex = 69;
            engine.Write(44, 10);
            Require(panel.RefreshFixture().Contains("暂不可控") && !preview.Enabled && !apply.Enabled,
                "paused without verified target never allows queueing");
            engine.Write(32, 202UL);
            engine.Write(40, 0);
            Require(panel.RefreshFixture().Contains("15 秒") && preview.Text == "排队预览勾选部位" && apply.Enabled && preview.Enabled && !restore.Enabled,
                "verified pause enables an explicit request");
            var paused = client.ReadStatus(LiveMakeupConnection.GetTickCount64());
            next.PerformClick();
            Require(((NpcLook)looks.SelectedItem).Name == "B" && engine.ReadInt32(48) == 0, "paused navigation selects only");
            foreach (int reason in Enumerable.Range(1, 18).Concat(new[] { 123 }).Where(r => r != 10)) {
                engine.Write(44, reason);
                string why = panel.RefreshFixture();
                Require(native.Enabled && looks.Enabled && !apply.Enabled && !preview.Enabled && !restore.Enabled &&
                    !String.IsNullOrEmpty(why) && why.Contains("未识别的角色状态") == (reason == 123),
                    "block non-ready reason " + reason + " even with nonzero target");
                RejectGameOperation(() => client.Send(paused, LiveMakeupOperation.Apply, 0x9F50F269, LiveMakeupConnection.GetTickCount64()),
                    "reason changes at submission " + reason);
            }
            engine.Write(44, 0);
            panel.RefreshFixture();
            Require(native.SelectedIndex == 69 && apply.Enabled && engine.ReadInt32(48) == 0,
                "reconnection preserves selection without submitting");
            native.SelectedIndex = 1;
            looks.SelectedIndex = 1;
            lip.Checked = false;
            Require(!preview.Enabled && engine.ReadInt32(48) == 0, "no selected layer cannot send");
            lip.Checked = true;
            Require(engine.ReadInt32(48) == 0, "online selection or checking does not submit");
            engine.Write(44, 10);
            next.PerformClick();
            Require(engine.ReadInt32(48) == 0, "pause between update and step never silently queues");
            panel.RefreshFixture();
            apply.PerformClick();
            Require(engine.ReadInt32(48) == 0 && panel.RefreshFixture().Contains("尚未发给游戏") &&
                button("取消排队").Enabled && !apply.Enabled && !preview.Enabled, "native click waits locally with no game request");
            panel.SetPageVisible(false);
            Require(!button("取消排队").Enabled && engine.ReadInt32(48) == 0, "page change cancels local queue");
            panel.SetPageVisible(true);
            Require(panel.RefreshFixture().Contains("排队已取消") && engine.ReadInt32(48) == 0, "return to page cannot restart queue");
            apply.PerformClick();
            panel.AcceptLook(look("A"));
            Require(!button("取消排队").Enabled && engine.ReadInt32(48) == 0, "accepting a captured look cancels native trial");
            apply.PerformClick();
            Require(panel.CanClose() && engine.ReadInt32(48) == 0, "local queue does not block close or send");
            apply.PerformClick();
            Require(engine.ReadInt32(48) == 0, "a fresh explicit click starts a new local queue");
            engine.Write(44, 0);
            panel.RefreshFixture();
            Action advance = () => {
                fakeNow += 250; engine.Write(24, fakeNow); panel.RefreshFixture();
            };
            for (int i = 0; i < 4; i++) {
                advance();
                Require(engine.ReadInt32(48) == 0, "do not send before stable readiness");
            }
            advance();
            Require(engine.ReadInt32(48) == 1 && engine.ReadUInt32(88) == 0xD7286217 && engine.ReadUInt64(72) == 202 &&
                !apply.Enabled && !preview.Enabled && panel.RefreshFixture().Contains("等待确认"), "one normal request after stable readiness");
            panel.SetPageVisible(false);
            Require(engine.ReadInt32(48) == 1, "page change preserves submitted request until reply");
            engine.Write(40, 1);
            ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
            Require(panel.RefreshFixture().Contains("游戏返回已应用") && apply.Enabled && !preview.Enabled && restore.Enabled,
                "native Apply activates Whole and blocks captured parts");
            previous.PerformClick();
            Require(engine.ReadInt32(48) != 1, "active candidate navigation does not implicitly apply");
            preview.PerformClick();
            Require(engine.ReadInt32(48) != 1, "cannot overlay a part on top of a deliberate active whole look");
            apply.PerformClick();
            Require(engine.ReadInt32(48) != 1 && button("取消排队").Enabled, "a same-mode trial can be queued locally");
            restore.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 2 && !button("取消排队").Enabled &&
                !apply.Enabled && !preview.Enabled && !restore.Enabled,
                "restore cancels the local queue, submits only Restore and blocks new trials");
            engine.Write(40, 0);
            ReplyLiveFixture(engine, 1, engine.ReadUInt64(56));
            Require(panel.RefreshFixture().Contains("游戏返回已恢复试妆前妆容") && apply.Enabled && preview.Enabled,
                "confirmed same-target restore opens the gate for other mode");
            // The fixture owns the simulated state; these are not rendering assertions.
            uint original = 0xAABB0001, simulated = original;
            foreach (string id in new[] { "A", "B" }) {
                looks.SelectedItem = looks.Items.OfType<NpcLook>().Single(x => x.Name == id);
                lip.Checked = true;
                Require(!whole.Enabled, "unverified partial captures cannot apply the whole look");
                preview.PerformClick();
                uint expected = id == "A" ? 0xAABB0002U : 0xAABB0003U;
                Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 4 &&
                    engine.ReadUInt32(88) == 1 && engine.ReadUInt32(128) == expected &&
                    engine.ReadUInt32(132) == 0x9F7CE58F && engine.ReadUInt64(136) == 0x88A5307E98ED8A22UL && !preview.Enabled,
                    "explicit candidate button sends selected overlay, not native preset");
                byte[] entered = new byte[96];
                engine.ReadArray(128, entered, 0, 96);
                Require(entered.Skip(16).All(x => x == 0), "no other layer submitted");
                engine.WriteArray(224, entered, 0, 96);
                simulated = engine.ReadUInt32(128);
                engine.Write(40, 1);
                ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
                string applied = panel.RefreshFixture();
                Require(simulated == expected && applied.Contains("游戏返回已应用「" + id) &&
                    applied.Contains("请在画面中核对") && restore.Enabled && preview.Enabled && !apply.Enabled && !whole.Enabled,
                    "candidate receipt is not a visual result; overlay blocks all whole entry points");
            }
            restore.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 2 &&
                engine.ReadUInt32(88) == 0 && simulated == 0xAABB0003U,
                "restore does not submit either candidate");
            simulated = original;
            engine.Write(40, 0);
            ReplyLiveFixture(engine, 1, engine.ReadUInt64(56));
            Require(panel.RefreshFixture().Contains("游戏返回已恢复试妆前妆容") &&
                !restore.Enabled && simulated == 0xAABB0001U, "original-state restore receipt");
            panel.AcceptLook(new NpcLook("Two verified parts", new[] {
                new LookLayer("0x9F7CE58F", "0xAABB0011", "0x88A5307E98ED8A22"),
                new LookLayer("0x8CBFFD53", "0xAABB0012", "0x88A5307E98ED8A22")
            }, false, false));
            Require(whole.Enabled && !preview.Enabled && eye.Enabled && lip.Enabled && !eye.Checked && !lip.Checked,
                "verified whole and explicit layer selection are separate actions");
            eye.Checked = true;
            lip.Checked = true;
            preview.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 4 && engine.ReadUInt32(88) == 2 &&
                engine.ReadUInt32(132) == 0x8CBFFD53 && engine.ReadUInt32(148) == 0x9F7CE58F,
                "checking every available part still sends Overlay, not Set or a native catalog ID");
            byte[] multiPayload = new byte[96];
            engine.ReadArray(128, multiPayload, 0, 96);
            engine.WriteArray(224, multiPayload, 0, 96);
            engine.Write(40, 1);
            ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
            panel.RefreshFixture();
            Require(preview.Enabled && !whole.Enabled && !apply.Enabled && restore.Enabled,
                "same-mode multiple parts remain selectable; both whole routes blocked");
            whole.PerformClick();
            apply.PerformClick();
            Require(engine.ReadInt32(48) != 1, "cannot cover active parts with any complete look");
            restore.PerformClick();
            ReplyLiveFixture(engine, (int)LiveMakeupResult.LoadFailed, engine.ReadUInt64(56));
            Require(panel.RefreshFixture().Contains("无法确认当前试妆") && !whole.Enabled && !preview.Enabled && !apply.Enabled &&
                restore.Enabled, "failed restore blocks every new trial but can be retried");
            restore.PerformClick();
            engine.Write(40, 0);
            ReplyLiveFixture(engine, 1, engine.ReadUInt64(56));
            panel.RefreshFixture();
            lip.Checked = false;
            whole.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 3 && engine.ReadUInt32(88) == 2,
                "whole NPC look deliberately sends Set independent of the layer checkboxes");
            engine.ReadArray(128, multiPayload, 0, 96);
            engine.WriteArray(224, multiPayload, 0, 96);
            engine.Write(40, 1);
            ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
            panel.RefreshFixture();
            Require(!preview.Enabled && whole.Enabled && apply.Enabled && restore.Enabled,
                "captured whole Set and native Whole share the same interlock against pieces");
            engine.Write(56, engine.ReadUInt64(56) ^ 1UL);
            Require(panel.RefreshFixture().Contains("无法确认当前试妆") && !whole.Enabled && !preview.Enabled &&
                !apply.Enabled && restore.Enabled, "an unknown shared request marker fails closed");
            Console.WriteLine("PASS dedicated capture/unknown-mask rejection/candidate A/B and restore, isolated UI + simulated host");
            Console.WriteLine("PASS native search/clear, 65 named plus four unnamed, one/multi/all-layer Overlay, deliberate whole Set");
            Console.WriteLine("PASS offline selection, legacy and extended V2 reasons, verified pause, no implicit queue, resume, confirmation and navigation");
        }
    }

    private static LiveMakeupConnection CreateLiveFixture(int pid, ulong now, MemoryMappedFile map, MemoryMappedViewAccessor engine)
    {
        engine.Write(0, 0x314D4C56);
        engine.Write(4, 2);
        engine.Write(8, pid);
        engine.Write(12, 1);
        engine.Write(16, 101UL);
        engine.Write(24, now);
        engine.Write(32, 202UL);
        return new LiveMakeupConnection(pid, map);
    }

    private static void ReplyLiveFixture(MemoryMappedViewAccessor engine, int result, ulong nonce)
    {
        engine.Write(92, result);
        engine.Write(96, nonce);
        engine.Write(104, engine.ReadUInt64(72));
        engine.Write(112, engine.ReadUInt64(64));
        engine.Write(120, engine.ReadUInt32(88));
        engine.Write(124, engine.ReadInt32(52));
        engine.Write(48, 3);
    }

    private static void VerifyMakeupGuard()
    {
        int pid = FixtureId();
        const ulong created = 0x1234567887654321UL;
        Require(MakeupGuardConnection.MapName(pid, created) != MakeupGuardConnection.MapName(pid, created + 1), "PID reuse isolation");
        using (MemoryMappedFile map = MemoryMappedFile.CreateNew(null, 64))
        using (MemoryMappedViewAccessor engine = map.CreateViewAccessor())
        using (var client = CreateGuardFixture(pid, created, map, engine)) {
            RejectGameOperation(() => client.SetRequested(false), "unobserved connection");
            Require(client.ReadStatus().Active, "default on");
            client.SetRequested(false);
            Require(!client.ReadStatus().Active && engine.ReadInt32(20) == 6, "direct disable");
            engine.Write(24, 4U);
            Require(client.ReadStatus().BlockedCount == 4, "native interception count");
            client.SetRequested(true);
            Require(client.ReadStatus().Active && engine.ReadInt32(20) == 7, "direct enable");
            engine.Write(20, 4);
            RejectGameOperation(() => client.SetRequested(false), "revocation");
            engine.Write(20, 11);
            RejectGameOperation(() => client.SetRequested(false), "reloaded generation");
            Require(client.ReadStatus().Active, "reload on");
            engine.Write(16, 0U);
            RejectGameOperation(() => client.SetRequested(false), "mismatched process creation");
            engine.Write(16, (uint)(created >> 32));
            engine.Write(4, 1);
            RejectGameOperation(() => client.ReadStatus(), "V1 guard");
            engine.Write(4, 2);
            engine.Write(8, pid + 1);
            RejectGameOperation(() => client.ReadStatus(), "wrong pid");
            engine.Write(8, pid);
            engine.Write(20, 3);
            RejectGameOperation(() => client.ReadStatus(), "zero generation");
            Require(engine.ReadUInt32(24) == 4U, "client never writes interception count");
        }
        Console.WriteLine("PASS V2 guard direct toggle, counter, stale generation, revoke, process identity, invalid connection");
    }

    private static MakeupGuardConnection CreateGuardFixture(int pid, ulong created, MemoryMappedFile map, MemoryMappedViewAccessor engine)
    {
        engine.Write(0, 0x32474D56);
        engine.Write(4, 2);
        engine.Write(8, pid);
        engine.Write(12, (uint)created);
        engine.Write(16, (uint)(created >> 32));
        engine.Write(20, 7);
        engine.Write(24, 0);
        return new MakeupGuardConnection(pid, created, map);
    }

    private static int FixtureId() { return 0x40000000 | (Guid.NewGuid().GetHashCode() & 0x3FFFFFFF); }

    private static void RejectGameOperation(Action operation, string test)
    {
        try { operation(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Accepted invalid operation: " + test);
    }

    private static void VerifyTemplates(string fixtures)
    {
        string file = Path.Combine(fixtures, "template-test-" + Guid.NewGuid().ToString("N") + ".json");
        var store = new FaceTemplateStore(file);
        try {
            Require(FaceImport.Parse(BuiltInFaceTemplates.All[0].Config).Config() == First, "read-only 038 template");
            Require(FaceImport.Parse(BuiltInFaceTemplates.All[1].Config).Config() == Stylist, "read-only stylist template");
            Require(BuiltInFaceTemplates.All.Length == 3 && BuiltInFaceTemplates.All.All(item => item.BuiltIn), "three built-ins");
            FaceTemplate pricilla = BuiltInFaceTemplates.All.Single(item => item.Name == "Pricilla");
            string source = "model=60C2ED33168CA0AB\nstate=44E21C90\npreset=FBC7C9A2\nhead=E4BD82D4\neyes=E56F0FF0\n" +
                "brows=00000000\nlashes=00000000\nhair=9E2DD625\nbrowColor=00000000\nhairColor=00000000\n" +
                "lashColor=00000000\nskinKit=00000000\nteeth=00000000\neyeMask=00000000\n";
            Require(pricilla.Config == source && FaceImport.Parse(pricilla.Config).Config() == source + DefaultMakeup,
                    "Pricilla kit fingerprint, optional slots and default makeup");
            Require(store.Read().Count == 0, "no personal templates initially");
            string withMakeup = LegacyStylist + "blush=7B8D470F:E9648A99E2870F62:95E919D7\n";
            FaceImport configured = FaceImport.Parse(withMakeup);
            store.Add("../我的常用", configured);
            Require(File.Exists(file) && store.Read().Single().Name == "../我的常用", "template name is data and saved to fixed file");
            Require(new FaceTemplateStore(file).Read().Single().Config == configured.Config(), "template preserves makeup across instances");
            try { store.Add("038", FaceImport.Parse(First)); throw new Exception("Built-in template overwrite accepted"); }
            catch (InvalidDataException) { }
            store.Remove("../我的常用");
            Require(store.Read().Count == 0, "personal template removed");
            string oldFile = new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(
                new[] { new FaceTemplate { Name = "旧版模板", Config = LegacyStylist } });
            File.WriteAllText(file, oldFile, new UTF8Encoding(false));
            Require(store.Read().Single().Name == "旧版模板" && store.Read().Single().Config == Stylist, "legacy personal template file retained");
            File.WriteAllText(file, oldFile.Replace("旧版模板", "Pricilla"), new UTF8Encoding(false));
            Require(store.Read().Single().Name == "Pricilla" && !store.Read().Single().BuiltIn &&
                    store.Read().Single().Config == Stylist, "pre-existing personal Pricilla retained");
            store.Remove("Pricilla");
            Require(!store.Read().Any() && pricilla.BuiltIn, "only the personal namesake is removed");
        } finally { if (File.Exists(file)) File.Delete(file); }
    }

    private static void VerifyPaletteCommand(string fixtures)
    {
        string sandbox = Path.Combine(fixtures, "肤色 PowerShell 接口");
        Directory.CreateDirectory(sandbox);
        string token = new string('A', 64);
        string selection = Path.Combine(sandbox, "fixture-palette.txt");
        if (File.Exists(selection)) File.Delete(selection);
        File.WriteAllText(Path.Combine(sandbox, "Palette.ps1"),
            "param([string]$Action,[string]$Preset,[string]$ExpectedToken)\n" +
            "[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)\n$null=Get-Command Get-FileHash -ErrorAction Stop\n" +
            "$token='" + token + "'\n$sample=Join-Path $PSScriptRoot 'fixture-palette.txt'\n" +
            "if($Action -eq 'Apply' -and $ExpectedToken -ceq $token){ [IO.File]::WriteAllText($sample,$Preset) }\n" +
            "if($Action -eq 'Undo' -and $ExpectedToken -ceq $token){ [IO.File]::Delete($sample) }\n" +
            "$saved=[IO.File]::Exists($sample); $presetValue=if($saved){[IO.File]::ReadAllText($sample)}else{'light'}\n" +
            "$result=@{ ok=$true; supported=$true; role='NPC-000038-Palette'; running=$true; canApply=$true; canUndo=$saved;" +
            " preset=$presetValue; defaultPreset='light'; isDefault=!$saved; token=$token; runtimeLoaded=$true; loadedPreset=$null;" +
            " runtimeMessage='实际档位尚未确认'; message='测试成功' }; [Console]::Out.WriteLine(($result | ConvertTo-Json -Compress)); exit 0\n",
            new UTF8Encoding(true));

        PaletteState initial = PaletteBridge.Run(sandbox, PaletteAction.Status, null, null);
        Require(initial.ok && initial.preset == "light" && initial.isDefault && initial.token == token, "038 default palette status");
        Require(initial.runtimeLoaded && initial.loadedPreset == null && PalettePage.RuntimeText(initial) == "实际档位尚未确认",
            "module status must not imply loaded color");
        PaletteState after = PaletteBridge.Run(sandbox, PaletteAction.Apply, "warm", token);
        Require(after.preset == "warm" && !after.isDefault && after.canUndo && after.message == "测试成功", "palette apply token and UTF-8 reply");
        PaletteState undone = PaletteBridge.Run(sandbox, PaletteAction.Undo, null, token);
        Require(undone.preset == "light" && undone.isDefault && !undone.canUndo, "palette undo response");
        try {
            PaletteBridge.Run(sandbox, PaletteAction.Apply, "bright", "A\" -Preset warm");
            throw new InvalidOperationException("Unexpected token accepted.");
        } catch (InvalidDataException) { }

        PalettePreset native = PalettePreset.Find("native");
        Require(PalettePreset.All.Length == 7 && native.NameFor(PaletteBridge.PaletteRole) == "038 原色" &&
            native.NameFor(PaletteBridge.StudioRole) == "沿用玩家原色" && native.CodeFor(PaletteBridge.StudioRole) == "不覆盖",
            "native preset is role-specific");
        Require(PalettePage.RuntimeText(new PaletteState { role = PaletteBridge.StudioRole, running = true, runtimeLoaded = true,
            preset = "warm", loadedPreset = "native" }).Contains("沿用玩家原色"), "loaded Studio color differs from saved value");
    }

    private static void VerifyScaleSelector(string root, string sample)
    {
        string mods = Directory.CreateDirectory(Path.Combine(root, "mods")).FullName;
        string reader = Directory.CreateDirectory(Path.Combine(root, "NuanNuanNpcReader")).FullName;
        string cfg = Path.Combine(mods, ScaleSelector.FileName), shape = Path.Combine(mods, ShapeProtocol.FileName);
        string presets = Path.Combine(root, "presets.txt");
        string[] model = { "0.84999","0.850","0.942","1.03601","1.036015","1.150","1.1501","null" };
        File.WriteAllLines(Path.Combine(reader, "history.jsonl"), model.Select(m => sample.Insert(1,
            "\"model_scale\":" + m + ",\"instance_scale\":1.105,")));
        using (var form = new MainForm(new ShapeStore(shape), new PresetStore(presets), root)
            { Opacity = 0, ShowInTaskbar = false }) {
            form.Show();
            var panel = Descendants(form).OfType<ScaleSelector>().Single();
            var box = panel.Controls.OfType<ComboBox>().Single();
            var target = panel.Controls.OfType<TextBox>().Single();
            var plus = panel.Controls.OfType<Button>().Single(b => b.Text == "+");
            var minus = panel.Controls.OfType<Button>().Single(b => b.Text == "−");
            var apply = panel.Controls.OfType<Button>().Single(b => b.Text == "应用倍率");
            var reset = panel.Controls.OfType<Button>().Single(b => b.Text == "恢复原始");
            var history = Path.Combine(reader, "history.jsonl");
            Action refresh = () => typeof(ComboBox).GetMethod("OnDropDown",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)
                .Invoke(box, new object[] { EventArgs.Empty });
            Require(box.Visible && box.Enabled && box.DropDownStyle == ComboBoxStyle.DropDownList &&
                box.Items.Cast<string>().SequenceEqual(new[]{"0.850","0.942","1.036","1.150"}) &&
                panel.Controls.OfType<Label>().Any(x => x.Text.Contains("露西亚 0.942") && x.Text.Contains("瓦伦蒂娜 1.000")) &&
                target.Visible && target.Enabled && target.Text == "1.000" && !reset.Enabled && !File.Exists(cfg),
                "separate captured model references, default off");
            target.Text = "0.973";
            box.SelectedItem = "0.942";
            refresh();
            Require(target.Text == "0.973" && !File.Exists(cfg), "selecting or refreshing references leaves draft untouched");
            File.Delete(history);
            refresh();
            Require(!box.Items.Contains("0.942") && target.Text == "0.973" && apply.Enabled &&
                !File.Exists(cfg), "independent from missing references");
            plus.PerformClick();
            Require(target.Text == "0.974" && !File.Exists(cfg), "increase without writing");
            minus.PerformClick();
            Require(target.Text == "0.973" && !File.Exists(cfg), "decrease without writing");
            apply.PerformClick();
            Require(File.ReadAllBytes(cfg).SequenceEqual(Encoding.ASCII.GetBytes("scale=0.973\n")) &&
                reset.Enabled && !apply.Enabled, "ASCII custom scale apply");
            using (var hints = new ToolTip())
            using (var reopened = new ScaleSelector(root, hints))
                Require(reopened.Controls.OfType<TextBox>().Single().Text == "0.973", "new control reads custom scale");
            foreach (string invalid in new[] { "", " ", "0.849", "1.151", "0.9735", "1.0000", "1.000\r\n0.942", "NaN", "1,000", "1.", ".97", "1e0", " 0.942" }) {
                target.Focus();
                target.Text = invalid;
                box.Focus();
                refresh();
                apply.PerformClick();
                Require(target.Text == invalid && !apply.Enabled && !minus.Enabled && !plus.Enabled &&
                    File.ReadAllText(cfg) == "scale=0.973\n", "invalid input preserved without writing: " + invalid);
            }
            target.Text = "0.850";
            Require(!minus.Enabled && plus.Enabled && apply.Enabled, "lower boundary");
            apply.PerformClick();
            Require(File.ReadAllText(cfg) == "scale=0.850\n", "lower scale saved");
            target.Text = "1.150";
            Require(minus.Enabled && !plus.Enabled && apply.Enabled, "upper boundary");
            apply.PerformClick();
            Require(File.ReadAllText(cfg) == "scale=1.150\n", "upper scale saved");
            target.Text = "0.97";
            plus.PerformClick();
            Require(target.Text == "0.971" && File.ReadAllText(cfg) == "scale=1.150\n", "adjust short input without writing");
            foreach (var pair in new[] { new[]{"0.97", "0.970"}, new[]{"1.1", "1.100"}, new[]{"1.05", "1.050"}, new[]{"1", "1.000"} }) {
                target.Text = pair[0];
                apply.PerformClick();
                Require(target.Text == pair[1] && File.ReadAllText(cfg) == "scale=" + pair[1] + "\n", "normalize " + pair[0]);
                target.Text = pair[0];
                Require(!apply.Enabled, "equivalent value needs no write: " + pair[0]);
            }
            panel.Reload();
            Require(reset.Enabled && target.Text == "1.000", "reload retained value");
            reset.PerformClick();
            Require(File.ReadAllText(cfg) == "original\n" && !reset.Enabled && !File.Exists(shape) &&
                !File.Exists(presets), "restore independent of shape and preset files");
            File.WriteAllText(cfg, "scale=1.024\r\n");
            apply.PerformClick();
            Require(!apply.Enabled && File.ReadAllText(cfg) == "scale=1.024\r\n", "stale save rejected");
            panel.Reload();
            Require(reset.Enabled && target.Text == "1.024", "external value visible");
            File.WriteAllText(cfg, "scale=0.850");
            panel.Reload();
            Require(reset.Enabled && target.Text == "0.850", "unterminated value accepted by runtime");
            reset.PerformClick();
            Require(File.ReadAllText(cfg) == "original\n", "restore after external edit");
            foreach(string invalid in new[]{"scale=0.849\n","scale=1.151\n","scale=1,000\n","scale=NaN\n","scale=1.000\n\n","scale=1\n","scale=0.97\n"}) {
                File.WriteAllText(cfg, invalid);
                panel.Reload();
                Require(!target.Enabled && !apply.Enabled && !reset.Enabled && File.ReadAllText(cfg) == invalid,
                    "malformed config preserved");
            }
        }
        Console.WriteLine("PASS scale 0.973, 0.97/1/1.1/1.05 normalization, +/-0.001, bounds, invalid drafts, references, apply/restore, reopen and file conflicts.");
    }

    private static void VerifyAuthorShape(string fixtures)
    {
        const string name = "作者预设 · 暖白短发";
        const string spec = "PRICE1 -7 -1 31 107 x 150 -50 35 -50 -50 x x x x x x\r\n";
        string folder = Path.Combine(fixtures, "preset-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        string file = Path.Combine(folder, ShapeProtocol.FileName);
        string library = Path.Combine(folder, "personal.txt");
        string game = folder;
        var store = new ShapeStore(file);
        var personal = new PresetStore(library);
        var flags = System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance;
        using (var form = new MainForm(store, personal, game))
        {
            Func<string,object> field = key => typeof(MainForm).GetField(key, flags).GetValue(form);
            var combo = (ComboBox)field("presetNames");
            var preview = (CheckBox)field("preview");
            var timer = (Timer)field("previewTimer");
            var session = (ShapeEditSession)field("session");
            var refresh = typeof(MainForm).GetMethod("RefreshPresets", flags);
            Require(combo.Items.Count == 1 && combo.SelectedItem.ToString() == name && preview.Checked &&
                !session.HasChanges && !File.Exists(file) && !File.Exists(library), "author entry inert on clean start");
            typeof(MainForm).GetMethod("EditField", flags).Invoke(form, new object[]{ 0, 1 });
            Require(timer.Enabled, "live preview queued before draft change");
            form.LoadPreset();
            Require(!preview.Checked && !timer.Enabled && session.HasChanges &&
                Encoding.ASCII.GetString(session.CopyDraft().Format()) == spec, "author draft exact weights and timer cancellation");
            Require(!File.Exists(library) && !File.Exists(file), "loading built-in writes nothing");
            var custom = new ShapeValues(false, new int?[16]);
            personal.Save(personal.Read(), name, custom, false);
            byte[] before = File.ReadAllBytes(library);
            refresh.Invoke(form, new object[] { null });
            Require(combo.Items.Count == 2 && combo.SelectedIndex == 1 && combo.GetItemText(combo.Items[0]).Contains("个人"),
                "same-name personal and built-in are distinct across refresh");
            combo.SelectedIndex = 0;
            Require(Encoding.ASCII.GetString(session.CopyDraft().Format()) == spec && !File.Exists(file),
                "selection alone does not load");
            form.LoadPreset();
            Require(session.CopyDraft().Format().SequenceEqual(custom.Format()), "same-name personal loads normally");
            combo.SelectedIndex = 1;
            form.LoadPreset();
            Require(before.SequenceEqual(File.ReadAllBytes(library)) && !File.Exists(file), "load keeps existing personal storage");
            typeof(MainForm).GetMethod("SaveDraft", flags).Invoke(form, new object[] { false });
            Require(File.ReadAllText(file) == spec && before.SequenceEqual(File.ReadAllBytes(library)), "explicit apply only");
            personal.Save(personal.Read(), name, session.CopyDraft(), true);
            refresh.Invoke(form, new object[] { name });
            Require(combo.SelectedIndex == 0 && personal.Read().Entries.Count == 1, "explicit same-name personal save");
            File.WriteAllText(library, "broken");
            refresh.Invoke(form, new object[] { null });
            Require(combo.Items.Count == 1 && combo.SelectedItem.ToString() == name &&
                    File.ReadAllText(library) == "broken", "damaged library preserved");
        }
        File.Delete(file);
        File.Delete(library);
        Directory.Delete(folder);
        Console.WriteLine("PASS author shape: clean start, preview cancellation, draft, explicit apply, personal collision and preservation");
    }

    private static void VerifyNuanNuanNames(string fixtures)
    {
        Require(ShapeProtocol.FileName == "nuannuan-shape.cfg" && GameReadRequest.MapName(42) == @"Local\NuanNuanShapeV2_42" &&
            MakeupGuardConnection.MapName(42, 0xABUL) == @"Local\NuanNuanMakeupGuardV2_42_00000000000000AB", "shape and guard names");
        var resources = typeof(StudioWindow).Assembly.GetManifestResourceNames();
        Require(resources.Contains("NuanNuan.ico"), "window icon resource");
        Require(resources.Contains("NuanNuan.LiveMakeupCatalog.tsv"), "offline makeup catalog");
        string file = Path.Combine(fixtures, "old-presets.txt");
        var shape = new ShapeValues(false, new int?[16]);
        string old = "PRICILLA-PRESETS1\r\n" + Convert.ToBase64String(Encoding.UTF8.GetBytes("旧版")) + "\t" +
            Convert.ToBase64String(shape.Format()) + "\r\n";
        File.WriteAllText(file, old, new UTF8Encoding(false));
        var store = new PresetStore(file);
        var prior = store.Read();
        Require(prior.Entries["旧版"].Format().SequenceEqual(shape.Format()) && File.ReadAllText(file) == old,
            "reading legacy presets leaves the file intact");
        store.Save(prior, "新版", shape, false);
        Require(File.ReadLines(file).First() == "NUANNUAN-PRESETS1" && store.Read().Entries.Count == 2,
            "explicit save uses new header and retains existing entries");
        Console.WriteLine("PASS NuanNuan IPC, resources, config name and legacy presets");
    }

    private static void VerifyIndependentStudio(string fixtures)
    {
        string root = Path.Combine(fixtures, "layout");
        string studio = Path.Combine(root, "人物工作台");
        string local = Path.Combine(fixtures, "local");
        string profile = Path.Combine(local, "NuanNuanIndependent");
        Directory.CreateDirectory(Path.Combine(root, "mods"));
        Directory.CreateDirectory(studio);
        var old = new FaceTemplateStore(Path.Combine(local, "NuanNuanStudioCore", "face-templates.json"));
        old.Add("旧版", FaceImport.Parse(First));
        using (var clean = new StudioWindow(root, studio, local)) {
            Require(!Directory.Exists(profile) && Directory.GetDirectories(root).Length == 2,
                "startup creates no profile or capture directory");
        }
        new FaceTemplateStore(Path.Combine(profile, "face-templates.json")).Add("试用版", FaceImport.Parse(Stylist));
        var shapes = new PresetStore(Path.Combine(profile, "presets-v2.txt"));
        shapes.Save(shapes.Read(), "试用体型", new ShapeValues(false, new int?[16]), false);
        var sample = new NpcLook("A", new[] { new LookLayer("0x83973CBA", "0xAABB0002", "0xA91C77914AB32D95") }, false, false);
        new LookLibrary(Path.Combine(profile, "妆容收藏")).Save(sample, "试用收藏");
        new LookLibrary(Path.Combine(studio, "妆容收藏")).Save(sample, "旧收藏");
        using (var form = new StudioWindow(root, studio, local)) {
            var controls = Descendants(form).ToArray();
            Func<string, ComboBox> field = name => controls.OfType<ComboBox>().Single(c => c.AccessibleName == name);
            Require(controls.OfType<PageSelector>().OrderBy(x => x.TabIndex).Select(x => x.Text)
                .SequenceEqual(new[] { "ID 抓取", "换脸与回退", "妆容调整", "体型调整", "肤色调整" }) &&
                controls.OfType<PageSelector>().Single(x => x.Checked).Text == "换脸与回退", "independent startup");
            Require(controls.OfType<TabPage>().Any(x => x.Text == "采集历史") &&
                controls.OfType<TabPage>().Any(x => x.Text == "附近人物"), "history and live reader");
            Require(controls.OfType<MakeupGuardPanel>().Count() == 1 &&
                !controls.OfType<CheckBox>().Single(x => x.Text.Contains("防花妆")).Enabled, "guard waits for runtime");
            Require(field("换脸模板").Items.OfType<FaceTemplate>().Single(x => !x.BuiltIn).Name == "试用版" &&
                field("外观存档名称").Items.OfType<string>().Single() == "试用体型", "private templates and shapes");
            Require(field("妆容候选与收藏").Items.OfType<NpcLook>().Single().Name == "试用收藏", "private favorites");
            var catalog = field("原生套妆");
            catalog.SelectedIndex = 69;
            Require(catalog.Items.Count == 70 && catalog.Enabled && catalog.SelectedIndex == 69 &&
                new[] { "只抓妆容", "采集所选外观", "预览勾选部位", "预览抓取整妆", "试用原生套妆", "恢复试妆前妆容" }.All(text =>
                    !controls.OfType<Button>().Single(x => x.Text == text).Enabled), "no live actions without a heartbeat");
        }
        Require(old.Read().Single().Name == "旧版", "main profile preserved");
        Console.WriteLine("PASS independent studio: five pages, history, offline makeup, built-in guard and private profile");
    }

    private static void Render(string fixtures, string first, string stylist)
    {
        stylist = stylist.Insert(1, "\"model_scale\":1.072,\"instance_scale\":0.985,");
        string root = Path.Combine(fixtures, "render-NuanNuan");
        string reader = Path.Combine(root, "NuanNuanNpcReader");
        Directory.CreateDirectory(reader);
        Directory.CreateDirectory(Path.Combine(root, "mods"));
        Directory.CreateDirectory(Path.Combine(root, "人物工作台"));
        File.WriteAllText(Path.Combine(reader, "history.jsonl"), first.Trim() + "\n" + stylist.Trim() + "\n" +
            File.ReadAllText(Path.Combine(fixtures, "makeup-history.jsonl"), Encoding.UTF8), new UTF8Encoding(false));
        File.WriteAllText(Path.Combine(reader, "latest.json"), stylist, new UTF8Encoding(false));
        string fixturePreset = null;
        Func<PaletteAction, string, string, PaletteState> palette = (action, preset, token) => {
            if (action == PaletteAction.Apply) fixturePreset = preset;
            if (action == PaletteAction.Undo) fixturePreset = null;
            return new PaletteState { ok = true, supported = true, role = PaletteBridge.StudioRole,
                canApply = true, canUndo = fixturePreset != null, preset = fixturePreset ?? "light", defaultPreset = "light",
                isDefault = fixturePreset == null, token = new string(fixturePreset == null ? 'A' : 'B', 64),
                runtimeMessage = "游戏未运行。保存值将在游戏读取这份配置时生效。" };
        };
        using (MemoryMappedFile guardMap = MemoryMappedFile.CreateNew(null, 64))
        using (MemoryMappedViewAccessor guardEngine = guardMap.CreateViewAccessor())
        using (MemoryMappedFile liveMap = MemoryMappedFile.CreateNew(null, 320))
        using (MemoryMappedViewAccessor liveEngine = liveMap.CreateViewAccessor())
        using (var form = new StudioWindow(root, Path.Combine(root, "人物工作台"), root, palette)) {
            Func<MakeupGuardConnection> guard = () => CreateGuardFixture(FixtureId(), 0x1234567887654321UL, guardMap, guardEngine);
            Func<LiveMakeupConnection> live = () => CreateLiveFixture(FixtureId(), LiveMakeupConnection.GetTickCount64(), liveMap, liveEngine);
            form.RenderFixture(fixtures, guard, live, (reason, target) => {
                liveEngine.Write(44, reason);
                liveEngine.Write(32, target);
                liveEngine.Write(24, LiveMakeupConnection.GetTickCount64());
                Descendants(form).OfType<LiveMakeupPanel>().Single().RefreshFixture();
            });
        }
    }

    private static void Reject(string input, string test)
    {
        try { FaceImport.Parse(input); }
        catch (FormatException) { return; }
        throw new InvalidOperationException("Accepted invalid input: " + test);
    }

    private static void Require(bool result, string test)
    {
        if (!result) throw new InvalidOperationException("Check failed: " + test);
    }
}
