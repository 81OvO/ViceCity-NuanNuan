using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

internal sealed class LookRequest
{
    internal readonly string Id;
    internal string Session { get { return session; } }
    private readonly string token, mode, session, model;
    private readonly DateTimeOffset start;

    internal LookRequest(string directory, Person source, string mode)
    {
        Id = source.Id;
        session = source.Session;
        model = source.Key;
        this.mode = mode;
        start = DateTimeOffset.UtcNow;
        token = Snapshots.WriteRequest(directory, source, mode);
    }

    // An explicit ordinary appearance capture can corroborate a zero-layer reply.
    // Never merge a different donor, assume a variant's state, or clear unobserved slots.
    internal static NpcLook ReadSnapshotOverlay(Dictionary<string, object> snapshot, string session,
        string id, string model, DateTimeOffset start, DateTimeOffset reply)
    {
        object raw, complete;
        if (!Snapshots.IsVersionOne(snapshot) ||
            Snapshots.Text(snapshot, "appearance_source") != "metaped_live" ||
            Snapshots.Text(snapshot, "appearance_status") != "captured" ||
            Snapshots.Text(snapshot, "target_source") != "nearby_request" ||
            !snapshot.TryGetValue("appearance_parts_complete", out complete) || !Equals(complete, true) ||
            Snapshots.Text(snapshot, "session_id") != session || Snapshots.Text(snapshot, "npc_id") != id ||
            Snapshots.Hex(snapshot, "model_key", 16) != model ||
            String.IsNullOrWhiteSpace(Snapshots.Text(snapshot, "request_id")) ||
            !snapshot.TryGetValue("appearance_items", out raw) || !(raw is object[])) return null;
        DateTimeOffset at = Snapshots.Timestamp(snapshot, "captured_at");
        DateTimeOffset seen = Snapshots.Timestamp(snapshot, "observed_at");
        // A completed full capture immediately before the explicit makeup request only.
        if (at < start.AddSeconds(-10) || at > start || at > reply ||
            seen < at.AddSeconds(-1) || seen > start) return null;
        var rows = (object[])raw;
        if (rows.Length == 0 || rows.Length > 512) return null;
        var layers = new List<LookLayer>();
        foreach (var v in rows) {
            var row = v as Dictionary<string, object>;
            string category = Snapshots.Hex(row, "category", 8);
            if (!LookLayer.Categories.Contains(category)) continue;
            string kit = Snapshots.Hex(row, "kit", 8);
            if (Snapshots.Text(row, "kind") != "kit" ||
                Snapshots.Text(row, "state_status") != "known" ||
                Snapshots.Hex(row, "item_id", 8) != kit ||
                Snapshots.Hex(row, "state", 8) != "0x44E21C90") return null;
            try { layers.Add(new LookLayer(category, kit, model)); }
            catch (FormatException) { return null; }
        }
        if (layers.Count == 0) return null;
        try { return new NpcLook(id + "  ·  外观快照补读", layers, true, false); }
        catch (FormatException) { return null; }
    }



    internal bool Poll(string directory, DateTimeOffset now, out NpcLook look, out string message)
    {
        look = null;
        message = "抓妆超时，请重新选择目标并切回游戏。";
        if (now < start || now - start > TimeSpan.FromSeconds(15)) return true;
        var row = Snapshots.Object(Snapshots.Read(Path.Combine(directory, "makeup-result.json"), 16384));
        if (Snapshots.Text(row, "request_id") != token) return false;
        message = "抓妆回执与所选目标不符，已忽略。";
        if (!Snapshots.IsVersionOne(row) || Snapshots.Text(row, "kind") != "makeup" ||
            Snapshots.Text(row, "session_id") != session || Snapshots.Text(row, "npc_id") != Id ||
            Snapshots.Hex(row, "model_key", 16) != model || Snapshots.Text(row, "mode") != mode) return true;
        DateTimeOffset stamp = Snapshots.Timestamp(row, "captured_at");
        DateTimeOffset observed = Snapshots.Timestamp(row, "observed_at");
        if (stamp < start.AddSeconds(-1) || stamp > now.AddSeconds(1) ||
            observed < start.AddSeconds(-1) || observed > now.AddSeconds(1)) {
            message = "抓妆回执已失效，请重新选择。";
            return true;
        }
        string status = Snapshots.Text(row, "appearance_status");
        switch (status) {
            case "none":
                look = mode == "nearby" && Snapshots.Text(row, "appearance_source") == "metaped_live" ? ReadSnapshotOverlay(Snapshots.Object(Snapshots.Read(Path.Combine(directory, "latest.json"), 65536)),
                    session, Id, model, start, stamp) : null;
                message = look == null
                    ? Id + " 未识别到可单独应用的妆层。可先用附近列表采集同一 NPC 的外观，十秒内再点只抓妆容。"
                    : "专用抓妆未识别妆层；已从这次同目标外观补读可验证的分项，其他妆层保留。";
                return true;
            case "expired": message = "抓妆请求已过期，请重新选择目标。"; return true;
            case "target_lost": message = "目标已失效，请重新选择附近人物。"; return true;
            case "out_of_range": message = "人物已超出扫描范围，请靠近再试。"; return true;
            case "ambiguous": message = "目标妆层存在冲突，未加入候选。"; return true;
            case "unavailable":
                switch (Snapshots.Text(row, "appearance_message")) {
                    case "无法确认目标距离，请稍后再试。":
                        message = "抓妆时无法确认目标距离，请靠近并重新选中目标。"; break;
                    case "妆容套件未通过实时校验，请稍后再试。":
                        message = "读取到了妆容套件，但未通过实时校验；未加入候选。"; break;
                    default:
                        message = "未能读取可信妆层，未加入候选；请重新抓妆。"; break;
                }
                return true;
            case "captured": case "partial": break;
            default: message = "抓妆失败，请确认读取器版本与目标。"; return true;
        }
        message = "妆容缺少可信数据，未加入候选。";
        object value;
        if (Snapshots.Text(row, "appearance_source") != "metaped_live" ||
            !row.TryGetValue("appearance_items", out value) || !(value is object[])) return true;
        try {
            var layers = ((object[])value).Select(item => {
                var layer = item as Dictionary<string,object>;
                string kit = Snapshots.Hex(layer, "kit", 8);
                if (Snapshots.Text(layer, "kind") != "kit" || Snapshots.Text(layer, "state_status") != "known" ||
                    Snapshots.Hex(layer, "item_id", 8) != kit || Snapshots.Hex(layer, "state", 8) != "0x44E21C90")
                    throw new FormatException();
                return new LookLayer(Snapshots.Hex(layer, "category", 8), kit, model);
            });
            look = new NpcLook(Id + "  ·  " + stamp.ToLocalTime().ToString("HH:mm:ss", CultureInfo.InvariantCulture),
                layers, !row.ContainsKey("unverified_layers") || !Equals(row["unverified_layers"], false), false);
            message = "已读取 " + Id + " 的妆容。";
        } catch (FormatException) { }
        return true;
    }
}

internal sealed class LookLayer
{
    internal static readonly string[] Categories = { "0x83973CBA", "0x8CBFFD53", "0x9F7CE58F", "0x424F80A0", "0x0242A48F", "0x637BC818" };
    private static readonly string[] Labels = { "腮红", "眼影", "唇妆", "眼线", "眉妆", "睫毛妆" };
    internal static string Part(string category) { return Labels[Array.IndexOf(Categories, category)]; }
    internal readonly string Category, KitId, Model;
    internal LookLayer(string category, string kit, string model)
    {
        if (!Categories.Contains(category) || String.IsNullOrEmpty(kit) || kit == "0x00000000" || kit == "0xFFFFFFFF" ||
            String.IsNullOrEmpty(model) || model == "0x0000000000000000" || model == "0xFFFFFFFFFFFFFFFF")
            throw new FormatException();
        Category = category;
        KitId = kit;
        Model = model;
    }
    internal string Label { get { return Part(Category); } }
}

internal sealed class NpcLook
{
    internal readonly string Name;
    internal readonly bool Overlay, Saved;
    internal readonly LookLayer[] Layers;
    internal NpcLook(string name, IEnumerable<LookLayer> layers, bool overlay, bool saved)
    {
        Name = name;
        Saved = saved;
        Overlay = overlay;
        Layers = layers.OrderBy(x => Array.IndexOf(LookLayer.Categories, x.Category)).ToArray();
        if (Layers.Length == 0 || Layers.Select(x => x.Category).Distinct().Count() != Layers.Length ||
            Layers.Select(x => x.KitId).Distinct().Count() != Layers.Length) throw new FormatException();
    }

    internal string Identity { get { return (Overlay ? "+" : "=") + String.Join("/", Layers.Select(x => x.Category + x.KitId + x.Model)); } }
    internal string Scope { get { return !Overlay ? "整套" : Layers.Length == 1 ? "仅" + Layers[0].Label : "仅已读分项"; } }
    internal string Summary()
    {
        var missing = LookLayer.Categories.Except(Layers.Select(x => x.Category)).Select(LookLayer.Part);
        string scope = Overlay ? "其余保留" : missing.Any() ? "预览时卸下缺项" : "全部替换";
        return String.Join("、", Layers.Select(x => x.Label)) +
            (missing.Any() && !Overlay ? "   ·   缺 " + String.Join("、", missing) : "") + "   ·   " + scope;
    }

    internal IEnumerable<NpcLook> Choices()
    {
        yield return this;
        if (!Overlay && Layers.Length < LookLayer.Categories.Length)
            yield return new NpcLook(Name, Layers, true, Saved);
        if (Layers.Length > 1)
            foreach (var layer in Layers) yield return new NpcLook(Name, new[] { layer }, true, Saved);
    }

    internal byte[] Payload()
    {
        var bytes = new byte[96];
        using (var writer = new BinaryWriter(new MemoryStream(bytes))) {
            foreach (var layer in Layers) {
                writer.Write(Convert.ToUInt32(layer.KitId, 16));
                writer.Write(Convert.ToUInt32(layer.Category, 16));
                writer.Write(Convert.ToUInt64(layer.Model, 16));
            }
        }
        return bytes;
    }
}

internal sealed class LookLibrary
{
    private readonly string directory;
    internal LookLibrary(string directory) { this.directory = directory; }
    private static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
    private static string Digest(string value)
    {
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(Utf8.GetBytes(value))).Replace("-", "");
    }
    private static bool Valid(string name)
    {
        return !String.IsNullOrWhiteSpace(name) && name.Length <= 32 && name.Trim() == name &&
            !name.Any(c => Char.IsControl(c) || Char.GetUnicodeCategory(c) == UnicodeCategory.Format);
    }
    private static string FileName(string name) { return Digest(name.Normalize().ToUpperInvariant()) + ".json"; }

    internal NpcLook Save(NpcLook chosen, string name)
    {
        name = name.Trim();
        if (!Valid(name)) throw new ArgumentException("请填写 1 至 32 个字符的名称。");
        var saved = new NpcLook(name, chosen.Layers, chosen.Overlay, true);
        string content = new JavaScriptSerializer().Serialize(new {
            schema_version = 1, name = name, mode = chosen.Overlay ? "overlay" : "set",
            layers = chosen.Layers.Select(x => new { category = x.Category, kit = x.KitId, model = x.Model }).ToArray(),
            checksum = Digest(name + "\n" + chosen.Identity)
        });
        Directory.CreateDirectory(directory);
        string path = Path.Combine(directory, FileName(name));
        string temporary = Path.Combine(directory, Guid.NewGuid().ToString("N") + ".tmp");
        try {
            File.WriteAllText(temporary, content, Utf8);
            File.Move(temporary, path);
        } catch (IOException) {
            if (File.Exists(path)) throw new IOException("已有同名收藏，请换一个名称。");
            throw;
        } finally { if (File.Exists(temporary)) File.Delete(temporary); }
        return saved;
    }

    internal List<NpcLook> Load(out int rejected)
    {
        rejected = 0;
        var saved = new List<NpcLook>();
        if (!Directory.Exists(directory)) return saved;
        foreach (string path in Directory.GetFiles(directory, "*.json")) {
            try {
                var row = Snapshots.Object(Snapshots.Read(path, 8192));
                string name = Snapshots.Text(row, "name"), mode = Snapshots.Text(row, "mode");
                object value;
                if (!Snapshots.IsVersionOne(row) || !Valid(name) || Path.GetFileName(path) != FileName(name) ||
                    (mode != "overlay" && mode != "set") || !row.TryGetValue("layers", out value) ||
                    !(value is object[])) throw new FormatException();
                var look = new NpcLook(name, ((object[])value).Select(item => {
                    var layer = item as Dictionary<string,object>;
                    return new LookLayer(Snapshots.Hex(layer, "category", 8), Snapshots.Hex(layer, "kit", 8), Snapshots.Hex(layer, "model", 16));
                }), mode == "overlay", true);
                if (Snapshots.Text(row, "checksum") != Digest(name + "\n" + look.Identity)) throw new FormatException();
                saved.Add(look);
            } catch (FormatException) { rejected++; }
              catch (ArgumentException) { rejected++; }
        }
        return saved.OrderBy(x => x.Name).ToList();
    }
}
