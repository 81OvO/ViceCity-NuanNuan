using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using PricillaShape;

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
#if !STUDIO_PROTECTION_ONLY
            VerifyLiveMakeup();
            VerifyPreselection(fixtures);
            VerifyLookCapture(fixtures);
#endif
            VerifyMakeupGuard();
            VerifyCommand(fixtures);
            VerifyPaletteCommand(fixtures);
            VerifyTemplates(fixtures);
            VerifyAuthorShape(fixtures);
            if (args.Contains("--render")) Render(fixtures, first, stylist);
            Console.WriteLine("Studio offline tests passed.");
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine(error);
            return 1;
        }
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
#if !STUDIO_PROTECTION_ONLY
        Require(LiveMakeupPanel.Describe(LiveMakeupResult.Unconfirmed, "试妆", true).Contains("可尝试恢复") &&
                LiveMakeupPanel.Describe(LiveMakeupResult.Unconfirmed, "试妆", false).Contains("未能确认") &&
                LiveMakeupPanel.Describe(LiveMakeupResult.Unconfirmed, null, true).Contains("未能确认"),
                "restore prompt only on an unconfirmed preview with a usable restore point");
#endif
    }

#if !STUDIO_PROTECTION_ONLY
    private static void VerifyLookCapture(string fixtures)
    {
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
            File.WriteAllText(result, json.Replace("false", "true").Replace("captured\"", "partial\""));
            Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look.Choices().All(x => x.Overlay),
                "unverified parts cannot trigger removal of missing layers");
            File.WriteAllText(result, json);
            Require(request.Poll(path, DateTimeOffset.UtcNow.AddSeconds(16), out look, out info) && look == null, "late matching response cannot be consumed");
            Require(request.Poll(path, DateTimeOffset.UtcNow, out look, out info) && look != null && !look.Overlay && look.Layers.Length == 6 &&
                look.Summary().Contains("眼线、眉妆、睫毛妆"), "six known layer types in full capture");
            var part = look.Choices().Single(x => x.Scope == "仅唇妆");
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

    private static void VerifyLiveMakeup()
    {
        LiveMakeupChoice[] choices = LiveMakeupChoice.Load();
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
            client.Send(known, LiveMakeupOperation.Apply, choices[1].Hash, now + 8000);
            ulong nonce = engine.ReadUInt64(56);
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 1 && nonce != 0 && engine.ReadUInt64(64) == known.Session &&
                engine.ReadUInt64(72) == known.Target && engine.ReadUInt64(80) == now + 23000 && engine.ReadUInt32(88) == choices[1].Hash,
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
            Require(client.Poll(now + 38005) == LiveMakeupResult.Expired && engine.ReadInt32(48) == 4, "unaccepted request expires and is canceled atomically");
            engine.Write(24, now + 38006);
            client.Send(client.ReadStatus(now + 38006), LiveMakeupOperation.Restore, 0, now + 38006);
            Require(client.CancelBeforeClose() && engine.ReadInt32(48) == 4, "closing cancels only an unaccepted request");
        }
    }

    private static void VerifyPreselection(string fixtures)
    {
        using (MemoryMappedFile map = MemoryMappedFile.CreateNew(null, 320))
        using (MemoryMappedViewAccessor engine = map.CreateViewAccessor())
        using (var panel = new LiveMakeupPanel(Path.Combine(fixtures, "offline", "vodka.exe"))) {
            var controls = Descendants(panel).ToArray();
            Func<string, ComboBox> field = name => controls.OfType<ComboBox>().Single(c => c.AccessibleName == name);
            Func<string, Button> button = text => controls.OfType<Button>().Single(c => c.Text == text);
            ComboBox native = field("原生套妆"), looks = field("妆容候选与收藏"), scope = field("试妆与收藏范围");
            Button apply = button("立即试妆"), preview = button("预览所选"), restore = button("恢复试妆前妆容");
            Button next = button("下一套"), previous = button("上一套");
            native.SelectedIndex = 69;
            Require(native.Enabled && native.Items.Count == 70 && !apply.Enabled && !restore.Enabled,
                "all 69 native looks are selectable without a game; no write actions");
            var client = CreateLiveFixture(FixtureId(), LiveMakeupConnection.GetTickCount64(), map, engine);
            panel.ShowConnectionFixture(client);
            engine.Write(32, 0UL);
            engine.Write(40, 1);
            Require(panel.RefreshFixture().Contains("可先选妆") && native.Enabled && !apply.Enabled && !restore.Enabled,
                "legacy V2 publishes no target; deny restore even with orphaned restore flag");
            Func<string, NpcLook> look = id => new NpcLook(id, new[] {
                new LookLayer("0x83973CBA", id == "A" ? "0xAABB0002" : "0xAABB0003", "0xA91C77914AB32D95") }, false, false);
            panel.AcceptLook(look("A"));
            panel.AcceptLook(look("B"));
            previous.PerformClick();
            Require(looks.Enabled && scope.Enabled && next.Enabled && !preview.Enabled && ((NpcLook)looks.SelectedItem).Name == "A",
                "candidate navigation and scopes available with no target");
            native.SelectedIndex = 69;
            scope.SelectedIndex = 1;
            engine.Write(44, 10);
            Require(panel.RefreshFixture().Contains("暂不可控") && !preview.Enabled && !apply.Enabled,
                "paused without verified target never allows queueing");
            engine.Write(32, 202UL);
            Require(panel.RefreshFixture().Contains("15 秒") && apply.Enabled && preview.Enabled && restore.Enabled,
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
            scope.SelectedIndex = 1;
            Require(engine.ReadInt32(48) == 0, "online dropdown selection does not submit");
            engine.Write(44, 10);
            next.PerformClick();
            Require(engine.ReadInt32(48) == 0, "pause between update and step never silently queues");
            panel.RefreshFixture();
            apply.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadUInt32(88) == 0xD7286217 && engine.ReadUInt64(72) == 202 &&
                !apply.Enabled && !preview.Enabled && panel.RefreshFixture().Contains("等待确认"), "explicit queued native request");
            engine.Write(44, 0);
            ReplyLiveFixture(engine, 0, engine.ReadUInt64(56));
            Require(panel.RefreshFixture().Contains("已在游戏中应用") && apply.Enabled, "confirmed native application");
            previous.PerformClick();
            Require(engine.ReadInt32(48) == 1 && engine.ReadInt32(52) == 3, "active game previous/next still previews immediately");
            Require(panel.CanClose() && engine.ReadInt32(48) == 4, "close cancels unclaimed preview");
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
#endif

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

    private static void VerifyAuthorShape(string fixtures)
    {
        const string name = "作者预设 · 暖白短发";
        const string spec = "PRICE1 -7 -1 31 107 x 150 -50 35 -50 -50 x x x x x x\r\n";
        string folder = Path.Combine(fixtures, "preset-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        string file = Path.Combine(folder, ShapeProtocol.FileName);
        string library = Path.Combine(folder, "personal.txt");
        string game = Path.Combine(folder, "vodka.exe");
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

    private static void Render(string fixtures, string first, string stylist)
    {
        string root = Path.Combine(fixtures, "render-VODKA");
        string reader = Path.Combine(root, "shvi", "NpcTargetReader");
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
            return new PaletteState { ok = true, supported = true, role = PaletteBridge.PaletteRole,
                canApply = true, canUndo = fixturePreset != null, preset = fixturePreset ?? "light", defaultPreset = "light",
                isDefault = fixturePreset == null, token = new string(fixturePreset == null ? 'A' : 'B', 64),
                runtimeMessage = "游戏未运行。保存值将在游戏读取这份配置时生效。" };
        };
        using (MemoryMappedFile guardMap = MemoryMappedFile.CreateNew(null, 64))
        using (MemoryMappedViewAccessor guardEngine = guardMap.CreateViewAccessor())
#if !STUDIO_PROTECTION_ONLY
        using (MemoryMappedFile liveMap = MemoryMappedFile.CreateNew(null, 320))
        using (MemoryMappedViewAccessor liveEngine = liveMap.CreateViewAccessor())
#endif
        using (var form = new StudioWindow(root, Path.Combine(root, "人物工作台"), Path.Combine(root, "presets-v2.txt"),
            Path.Combine(root, "face-templates.json"), palette)) {
            // Start each simulated heartbeat when its page is ready, after rendering the preceding pages.
            Func<MakeupGuardConnection> guard = () => CreateGuardFixture(FixtureId(), 0x1234567887654321UL, guardMap, guardEngine);
#if STUDIO_PROTECTION_ONLY
            form.RenderFixture(fixtures, guard);
#else
            Func<LiveMakeupConnection> live = () => CreateLiveFixture(FixtureId(), LiveMakeupConnection.GetTickCount64(), liveMap, liveEngine);
            form.RenderFixture(fixtures, guard, live, (reason, target) => {
                liveEngine.Write(44, reason);
                liveEngine.Write(32, target);
                liveEngine.Write(24, LiveMakeupConnection.GetTickCount64());
                Descendants(form).OfType<LiveMakeupPanel>().Single().RefreshFixture();
            });
#endif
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

