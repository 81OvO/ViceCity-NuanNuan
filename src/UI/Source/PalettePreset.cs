using System;
using System.Drawing;

internal sealed class PalettePreset
{
    internal static readonly PalettePreset[] All = {
        new PalettePreset("light", "自然浅白", "比 038 原色浅，红黄感较弱", "A08E070B", "#B5927A", "#BCA087"),
        new PalettePreset("warm", "暖白", "偏暖，保留红润感", "B26C42A5", "#C99273", "#D1A07F"),
        new PalettePreset("cool", "柔冷", "轻微提亮，色调偏冷", "D9BACEA1", "#AA8878", "#B19685"),
        new PalettePreset("bright", "极亮", "亮度最高，强光下可能过曝", "1FD86488", "#FFC49D", "#FFD7AE"),
        new PalettePreset("native", "038 原色", "沿用 038 原生肤色", "1ED4AB90", "#A27960", "#A8856B"),
        new PalettePreset("mandy", "曼迪", "比 038 原色深", "C9575610", "#916850", "#977359"),
        new PalettePreset("pricilla", "Pricilla", "与曼迪接近，略浅", "93A4F0EF", "#926951", "#98745A")
    };

    internal readonly string Id, Name, Caption, Kit;
    internal readonly Color First, Second;

    private PalettePreset(string id, string name, string caption, string kit, string first, string second)
    {
        Id = id;
        Name = name;
        Caption = caption;
        Kit = kit;
        First = ColorTranslator.FromHtml(first);
        Second = ColorTranslator.FromHtml(second);
    }

    internal static PalettePreset Find(string id) { return Array.Find(All, item => item.Id == id); }

    internal bool UsesActiveFace(string role) { return Id == "native" && role != PaletteBridge.PaletteRole; }

    internal string NameFor(string role) { return UsesActiveFace(role) ? "沿用玩家原色" : Name; }

    internal string CaptionFor(string role) { return UsesActiveFace(role) ? "让游戏保留玩家自身的肤色" : Caption; }

    internal string CodeFor(string role) { return UsesActiveFace(role) ? "不覆盖" : "0x" + Kit; }
}
