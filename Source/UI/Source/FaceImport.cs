using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.Serialization.Json;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;
using System.Xml.Linq;

internal sealed class FaceImport
{
    internal const int TextLimit = 65536;
    internal const string SupportedState = "44E21C90";
    private static readonly string[] Keys = {
        "model", "state", "preset", "head", "eyes", "brows", "lashes", "hair", "browColor",
        "hairColor", "lashColor", "skinKit", "teeth", "eyeMask"
    };
    private static readonly string[] Labels = {
        "模型 ID", "状态", "装备预设", "头部套件", "眼睛", "眉形", "睫毛", "发型", "眉色",
        "发色", "睫毛色", "肤色 Kit", "牙齿", "眼部遮罩"
    };
    private static readonly string[] Categories = {
        "378AD10C", "EA24B45E", "7C50AD43", "83A664E7", "864B03AE", "BC5D1108",
        "83BC550A", "BB5A1E47", "2B7F9BC8", "96EDAE5C", "F87BA513"
    };
    private const string H8 = "0[xX][0-9A-Fa-f]{8}";
    private const string H16 = "0[xX][0-9A-Fa-f]{16}";
    private static readonly Regex Compact = new Regex(@"^([^:=：]+?)\s*[:=：]\s*(\S+)$", RegexOptions.CultureInvariant);
    private static readonly Regex ModelLine = new Regex(@"^模型 ID\s+(" + H16 + @")\s+模型名\s+[\w.\-]+$", RegexOptions.CultureInvariant);
    private static readonly Regex PresetLine = new Regex(@"^采集时间\s+[0-9]{4}-[0-9]{2}-[0-9]{2}\s+[0-9]{2}:[0-9]{2}:[0-9]{2}\s+装备预设\s+(" + H8 + ")$", RegexOptions.CultureInvariant);
    private static readonly Regex DetailLine = new Regex(
        @"^(\S+)(?:\s+Kit\s+(" + H8 + @"))?(?:\s+部件\s+(" + H8 + @"))?\s+状态\s+(" + H8 + @"|未知)(?:\s+类别\s+(" + H8 + "))?$", RegexOptions.CultureInvariant);
    // Some capture reports include one display-only hint immediately after an item.
    // Catalog names can differ between machines and must never supply face fields.
    private static readonly Regex CatalogHint = new Regex(
        @"^目录提示  (?:缺少物品编号|名称未知|替代编号有歧义|手机壳，略过|多包，需包号|包号不符|未归类|" +
        @"(?:主表·(?:包号未核实·)?|扩展·包号(?:相符|未核实)·)\S[^\p{Cc}]*)" +
        @"(?:（包号证据不足，已忽略）)?$", RegexOptions.CultureInvariant);
    private static readonly Regex ReportMetadata = new Regex(
        @"^(?:临时编号\s+[\w-]+\s+距离\s+(?:[0-9]+(?:[.,][0-9]+)? m|未知|—)(?:\s+来源\s+[\w .·/\-]+)?|" +
        @"模型尺度\s+(?:[01]\.[0-9]{3}×|未知)\s+实例尺度\s+(?:[01]\.[0-9]{3}×|未知)|" +
        @"外观来源\s+(?:目标实时衣柜(?:\s+部分散件未读)?|旧版采集记录)|" +
        @"Pack\s+" + H8 + @"(?:\s+12 字节键\s+0[xX][0-9A-Fa-f]{24})?|" +
        @"12 字节键\s+0[xX][0-9A-Fa-f]{24})$", RegexOptions.CultureInvariant);
    private readonly string[] values = new string[Keys.Length];
    private readonly MakeupChoice[] makeup = new MakeupChoice[MakeupPart.All.Length];

    internal string Model { get { return values[0]; } }
    internal string Preset { get { return values[2]; } }

    internal static FaceImport Parse(string text)
    {
        if (String.IsNullOrWhiteSpace(text)) throw new FormatException("粘贴一份完整采集记录，或从采集历史选择人物带入。");
        if (text.Length > TextLimit) throw new FormatException("内容过长。请一次只粘贴一份人物记录。");
        text = text.Trim().TrimStart('\uFEFF').TrimStart();
        if (text.StartsWith("{", StringComparison.Ordinal)) {
            CheckJsonProperties(text);
            return FromPerson(Snapshots.Capture(text));
        }

        string[] lines = text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.RemoveEmptyEntries)
            .Select(line => line.Trim()).Where(line => line.Length != 0).ToArray();
        if (lines.Length == 0) throw new FormatException("需要一份人物记录。");
        return ModelLine.IsMatch(lines[0]) ? FromReport(lines) : FromCompactList(lines);
    }

    internal static FaceImport FromPerson(Person person)
    {
        if (person == null) throw new FormatException("未识别到一份完整的单人物采集 JSON。");
        var result = new FaceImport();
        result.Set(0, person.Key);
        if (person.AppearanceStatus != "captured" || person.Outfit == null)
            throw new FormatException("这份记录缺少可用的外观或装备预设。请采集完整外观。");
        result.Set(2, person.Outfit);
        foreach (Kit kit in person.Kits) {
            if (kit.Kind == "part") continue;
            MakeupPart part = MakeupPart.ForCategory(kit.Category);
            if (part != null) result.AddCapturedMakeup(part, kit.Key, kit.State);
            else if (KitIndex(kit.Category) >= 3) {
                if (kit.Key == null) throw new FormatException("面部类别的套件 ID 缺失或格式有误。");
                result.AddKit(kit.Category, kit.Key, kit.State);
            }
        }
        return result.Verify();
    }

    private static void CheckJsonProperties(string text)
    {
        XElement root;
        try {
            var quotas = new XmlDictionaryReaderQuotas { MaxDepth = 24, MaxStringContentLength = TextLimit };
            using (var reader = JsonReaderWriterFactory.CreateJsonReader(Encoding.UTF8.GetBytes(text), quotas))
                root = XElement.Load(reader);
        } catch (XmlException) {
            throw new FormatException("JSON 读取失败。请复制单个完整的采集对象。");
        }
        if ((string)root.Attribute("type") != "object") throw new FormatException("请粘贴单个采集对象。");
        foreach (XElement member in root.DescendantsAndSelf().Where(node => (string)node.Attribute("type") == "object")) {
            var names = new HashSet<string>(StringComparer.Ordinal);
            if (member.Elements().Any(property => !names.Add((string)property.Attribute("item") ?? property.Name.LocalName)))
                throw new FormatException("JSON 含有重复字段。请复制一份原始采集记录。");
        }
    }

    private static FaceImport FromCompactList(string[] lines)
    {
        var result = new FaceImport();
        foreach (string line in lines) {
            Match field = Compact.Match(line);
            if (!field.Success) throw new FormatException("清单每行填写一个字段和十六进制值，例如 preset=0xE6B50A84。");
            string key = field.Groups[1].Value.Trim();
            int index = Array.FindIndex(Keys, value => value.Equals(key, StringComparison.OrdinalIgnoreCase));
            if (index < 0) index = Array.IndexOf(Labels, key);
            if (index >= 0) {
                result.Set(index, field.Groups[2].Value);
                continue;
            }
            MakeupPart part = Array.Find(MakeupPart.All, item => item.Key.Equals(key, StringComparison.OrdinalIgnoreCase) || item.Label == key);
            if (part == null) throw new FormatException("清单中含有未识别的字段。可直接使用采集历史中的完整记录。");
            if (result.makeup[part.Index] != null) throw new FormatException("“" + part.Label + "”出现多次。请一次只输入一份记录。");
            result.makeup[part.Index] = MakeupChoice.Parse(part, field.Groups[2].Value);
        }
        return result.Verify();
    }

    private static FaceImport FromReport(string[] lines)
    {
        var result = new FaceImport();
        bool afterItem = false;
        foreach (string line in lines) {
            bool isHint = afterItem && CatalogHint.IsMatch(line);
            afterItem = false;
            if (isHint) continue;
            Match model = ModelLine.Match(line);
            if (model.Success) {
                result.Set(0, model.Groups[1].Value);
                continue;
            }
            Match preset = PresetLine.Match(line);
            if (preset.Success) {
                result.Set(2, preset.Groups[1].Value);
                continue;
            }
            if (ReportMetadata.IsMatch(line)) continue;

            Match kit = DetailLine.Match(line);
            if (!kit.Success) throw new FormatException("采集报告包含未识别或缺失的行。请复制一份完整记录。");
            afterItem = kit.Groups[3].Success;
            string name = kit.Groups[1].Value;
            string category = kit.Groups[5].Value;
            string key = kit.Groups[2].Value;
            int index = KitIndex(category);
            MakeupPart part = MakeupPart.ForCategory(category);
            if (name == "散件") continue;
            if (index >= 3) {
                string expected = index == 11 ? "肤色" : Labels[index];
                if (name != expected) throw new FormatException("套件标签与实际类别有冲突。");
                if (key.Length == 0) throw new FormatException("“" + name + "”缺少已验证的 Kit ID。");
                result.AddKit(category, key, kit.Groups[4].Value);
            } else if (part != null) {
                if (part.Label != name) throw new FormatException("妆容标签与实际类别有冲突。");
                result.AddCapturedMakeup(part, key, kit.Groups[4].Value);
            } else if (Labels.Skip(3).Contains(name) || name == "肤色" || MakeupPart.All.Any(item => item.Label == name)) {
                throw new FormatException("缺少套件类别，无法校验“" + name + "”。");
            } else if (name != "套件") {
                throw new FormatException("采集报告中含有未识别的套件标签。");
            }
        }
        return result.Verify();
    }

    private static int KitIndex(string category)
    {
        if (String.IsNullOrEmpty(category) || category.Length != 10) return -1;
        int index = Array.IndexOf(Categories, category.Substring(2).ToUpperInvariant());
        return index < 0 ? -1 : index + 3;
    }

    private void AddKit(string category, string key, string state)
    {
        int index = KitIndex(category);
        if (index < 3) return;
        if (!String.Equals(state, "0x" + SupportedState, StringComparison.OrdinalIgnoreCase))
            throw new FormatException("“" + Labels[index] + "”的状态未知或不兼容。支持的状态为 0x" + SupportedState + "。");
        values[1] = SupportedState;
        string value = FormatHex(index, key);
        if (values[index] != null && values[index] != value)
            throw new FormatException("“" + Labels[index] + "”出现不同套件。请复采该人物以消除冲突。");
        values[index] = value;
    }

    private void AddCapturedMakeup(MakeupPart part, string kit, string state)
    {
        MakeupChoice choice = MakeupChoice.FromCapture(part, kit, state);
        MakeupChoice previous = makeup[part.Index];
        if (previous != null && previous.Kit != choice.Kit) throw new FormatException("“" + part.Label + "”出现不同套件。请复采该人物以消除冲突。");
        makeup[part.Index] = choice;
    }

    private void Set(int index, string value)
    {
        if (values[index] != null) throw new FormatException("“" + Labels[index] + "”出现多次。请一次只输入一份记录。");
        values[index] = FormatHex(index, value);
    }

    private static string FormatHex(int index, string value)
    {
        int length = index == 0 ? 16 : 8;
        if (value.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) value = value.Substring(2);
        ulong number;
        if (value.Length != length || !UInt64.TryParse(value, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out number))
            throw new FormatException("“" + Labels[index] + "”需要 " + length + " 位十六进制数字。");
        return number.ToString("X" + length, CultureInfo.InvariantCulture);
    }

    private FaceImport Verify()
    {
        string[] missing = Labels.Take(5).Where((label, index) => values[index] == null || values[index].All(c => c == '0')).ToArray();
        if (missing.Length != 0) throw new FormatException("缺少必填项 " + String.Join("、", missing) + "。");
        if (values[1] != SupportedState) throw new FormatException("支持的状态为 0x" + SupportedState + "。");
        if (!IsCompatibleModel(Model))
            throw new FormatException("这个模型 ID 无法用作换脸来源。");
        var parts = new HashSet<string>(StringComparer.Ordinal);
        for (int i = 3; i < values.Length; i++) {
            if (values[i] != null && values[i] != "00000000" && !parts.Add(values[i]))
                throw new FormatException("“" + Labels[i] + "”的套件 ID 与另一类别重复。");
        }
        foreach (MakeupPart part in MakeupPart.All) {
            MakeupChoice choice = MakeupFor(part);
            if (choice.FollowsPreset) continue;
            if (!parts.Add(choice.Kit)) throw new FormatException("“" + part.Label + "”的套件 ID 与另一类别重复。");
            makeup[part.Index] = choice.ForFace(Model, Preset);
        }
        return this;
    }

    internal static bool IsCompatibleModel(string model)
    {
        return model != "0000000000000000" && model != "FFFFFFFFFFFFFFFF" && model != "6B13B6B43F959856" && model != "FBF1DAE41545B75D";
    }

    internal MakeupChoice MakeupFor(MakeupPart part) { return makeup[part.Index] ?? MakeupChoice.Follow; }

    internal FaceImport WithMakeup(MakeupPart part, MakeupChoice choice)
    {
        FaceImport result = Copy();
        result.makeup[part.Index] = choice;
        return result.Verify();
    }

    internal FaceImport WithMakeupSet(MakeupHistorySet set)
    {
        FaceImport result = Copy();
        foreach (MakeupPart part in MakeupPart.All) result.makeup[part.Index] = set.For(part);
        return result.Verify();
    }

    private FaceImport Copy()
    {
        var copy = new FaceImport();
        values.CopyTo(copy.values, 0);
        makeup.CopyTo(copy.makeup, 0);
        return copy;
    }

    internal string Config()
    {
        var result = new StringBuilder();
        for (int i = 0; i < Keys.Length; i++) result.Append(Keys[i]).Append('=').Append(values[i] ?? "00000000").Append('\n');
        foreach (MakeupPart part in MakeupPart.All) result.Append(part.Key).Append('=').Append(MakeupFor(part)).Append('\n');
        return result.ToString();
    }

    internal string Overview()
    {
        var result = new StringBuilder();
        for (int i = 0; i < Keys.Length; i++) {
            if (!String.IsNullOrEmpty(values[i]) && values[i].Any(c => c != '0'))
                result.AppendLine(Labels[i] + "   0x" + values[i]);
        }
        string[] missing = MissingOptional().ToArray();
        if (missing.Length != 0) result.AppendLine().AppendLine("未提供的可选项").AppendLine(String.Join("、", missing));
        result.AppendLine();
        foreach (MakeupPart part in MakeupPart.All) result.AppendLine(part.Label + "   " + MakeupFor(part).Display());
        return result.ToString();
    }

    internal int MissingOptionalCount { get { return MissingOptional().Count(); } }

    private IEnumerable<string> MissingOptional()
    {
        return Labels.Skip(5).Where((label, index) => String.IsNullOrEmpty(values[index + 5]) || values[index + 5] == "00000000");
    }
}
