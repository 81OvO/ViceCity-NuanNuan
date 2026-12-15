using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;

internal sealed class MakeupPart
{
    internal static readonly MakeupPart[] All = {
        new MakeupPart(0, "blush", "腮红", "0x83973CBA"),
        new MakeupPart(1, "eyeShadow", "眼影", "0x8CBFFD53"),
        new MakeupPart(2, "lipstick", "唇妆", "0x9F7CE58F")
    };

    internal readonly int Index;
    internal readonly string Key, Label, Category;

    private MakeupPart(int index, string key, string label, string category)
    {
        Index = index;
        Key = key;
        Label = label;
        Category = category;
    }

    internal static MakeupPart ForCategory(string category)
    {
        return Array.Find(All, part => String.Equals(part.Category, category, StringComparison.OrdinalIgnoreCase));
    }
}

internal sealed class MakeupChoice
{
    private const string Zero32 = "00000000";
    private const string Zero64 = "0000000000000000";
    private static readonly Regex Hex = new Regex(@"\A(?:0[xX])?([0-9a-fA-F]+)\z", RegexOptions.CultureInvariant);
    internal static readonly MakeupChoice Follow = new MakeupChoice(Zero32, Zero64, Zero32);
    internal readonly string Kit, Model, Preset;

    private MakeupChoice(string kit, string model, string preset)
    {
        Kit = kit;
        Model = model;
        Preset = preset;
    }

    internal bool FollowsPreset { get { return Kit == Zero32; } }
    internal bool HasDonor { get { return Model != Zero64; } }

    internal static MakeupChoice Parse(MakeupPart part, string value)
    {
        string[] fields = value.Split(':');
        if (fields.Length != 1 && fields.Length != 3)
            throw new FormatException("“" + part.Label + "”需要 Kit，或 Kit:供体模型:供体预设。");
        string kit = ReadHex(part, fields[0], 8);
        if (fields.Length == 1) return kit == Zero32 ? Follow : new MakeupChoice(kit, Zero64, Zero32);

        string model = ReadHex(part, fields[1], 16);
        string preset = ReadHex(part, fields[2], 8);
        if (model == Zero64 && preset == Zero32)
            return kit == Zero32 ? Follow : new MakeupChoice(kit, Zero64, Zero32);
        if (kit == Zero32 || model == Zero64 || preset == Zero32 || !FaceImport.IsCompatibleModel(model))
            throw new FormatException("“" + part.Label + "”的供体需要有效的 Kit、模型和装备预设。");
        return new MakeupChoice(kit, model, preset);
    }

    internal static MakeupChoice FromCapture(MakeupPart part, string kit, string state)
    {
        if (kit == null || !String.Equals(state, "0x" + FaceImport.SupportedState, StringComparison.OrdinalIgnoreCase))
            throw new FormatException("“" + part.Label + "”缺少已验证的 Kit 或状态 0x" + FaceImport.SupportedState + "。");
        string normalized = ReadHex(part, kit, 8);
        if (normalized == Zero32) throw new FormatException("“" + part.Label + "”的 Kit ID 为零，无法验证采集结果。");
        return new MakeupChoice(normalized, Zero64, Zero32);
    }

    internal MakeupChoice ForFace(string model, string preset)
    {
        return Model == model && Preset == preset ? new MakeupChoice(Kit, Zero64, Zero32) : this;
    }

    private static string ReadHex(MakeupPart part, string value, int digits)
    {
        Match match = Hex.Match(value);
        if (!match.Success || match.Groups[1].Length != digits)
            throw new FormatException("“" + part.Label + "”需要 " + digits + " 位十六进制值。");
        return match.Groups[1].Value.ToUpperInvariant();
    }

    internal string Display()
    {
        if (FollowsPreset) return "跟随预设";
        return "Kit 0x" + Kit + (HasDonor ? " · 跨采集来源" : " · 本脸预设");
    }

    public override string ToString() { return Kit + ":" + Model + ":" + Preset; }
}

internal sealed class MakeupHistoryOption
{
    internal readonly MakeupChoice Choice;
    private readonly Person source;

    private MakeupHistoryOption(Person source, MakeupChoice choice)
    {
        this.source = source;
        Choice = choice;
    }

    internal static IEnumerable<MakeupHistoryOption> ForPart(IEnumerable<Person> people, MakeupPart part)
    {
        foreach (Person person in people) {
            MakeupHistoryOption option = FromPerson(person, part);
            if (option != null) yield return option;
        }
    }

    internal static MakeupHistoryOption FromPerson(Person person, MakeupPart part)
    {
        if (person.AppearanceStatus != "captured" || person.Captured == DateTimeOffset.MinValue || person.Outfit == null) return null;
        try {
            MakeupChoice first = null;
            foreach (Kit kit in person.Kits.Where(item => item.Kind != "part" && item.Category == part.Category)) {
                MakeupChoice choice = MakeupChoice.FromCapture(part, kit.Key, kit.State);
                if (first != null && first.Kit != choice.Kit) return null;
                first = choice;
            }
            if (first == null) return null;
            return new MakeupHistoryOption(person, MakeupChoice.Parse(part, first.Kit + ":" + person.Key + ":" + person.Outfit));
        } catch (FormatException) {
            return null;
        }
    }

    public override string ToString()
    {
        return source.Id + "  " + source.Captured.ToLocalTime().ToString("MM-dd HH:mm:ss", CultureInfo.InvariantCulture) +
            "  Kit 0x" + Choice.Kit + "  模型 0x" + Choice.Model + "  预设 0x" + Choice.Preset;
    }
}

internal sealed class MakeupHistorySet
{
    internal readonly Person Source;
    private readonly MakeupChoice[] choices;

    private MakeupHistorySet(Person source, MakeupChoice[] choices)
    {
        Source = source;
        this.choices = choices;
    }

    internal MakeupChoice For(MakeupPart part) { return choices[part.Index]; }

    internal static List<MakeupHistorySet> FromHistory(IEnumerable<Person> people)
    {
        var results = new List<MakeupHistorySet>();
        var seen = new HashSet<string>(StringComparer.Ordinal);
        foreach (Person source in people.OrderByDescending(item => item.Captured)) {
            MakeupChoice[] choices = MakeupPart.All.Select(part => MakeupHistoryOption.FromPerson(source, part))
                .Select(option => option == null ? MakeupChoice.Follow : option.Choice).ToArray();
            string[] known = choices.Where(choice => !choice.FollowsPreset).Select(choice => choice.Kit).ToArray();
            if (known.Length < 2 || known.Distinct().Count() != known.Length) continue;
            string identity = source.Key + ":" + source.Outfit + ":" + String.Join(":", choices.Select(choice => choice.Kit));
            if (seen.Add(identity)) results.Add(new MakeupHistorySet(source, choices));
        }
        return results;
    }

    internal string Description()
    {
        return String.Join(Environment.NewLine, MakeupPart.All.Select(part => part.Label + "  " +
            (For(part).FollowsPreset ? "跟随预设" : "0x" + For(part).Kit)));
    }
}
