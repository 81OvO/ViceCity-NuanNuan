using System;
using System.IO;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

internal enum PaletteAction { Status, Apply, Undo }

internal sealed class PaletteState
{
    public bool ok { get; set; }
    public bool supported { get; set; }
    public string role { get; set; }
    public bool running { get; set; }
    public bool canApply { get; set; }
    public bool canUndo { get; set; }
    public string preset { get; set; }
    public string defaultPreset { get; set; }
    public bool isDefault { get; set; }
    public bool legacy { get; set; }
    public string token { get; set; }
    public string message { get; set; }
    public bool runtimeLoaded { get; set; }
    public string loadedPreset { get; set; }
    public string runtimeMessage { get; set; }
}

internal static class PaletteBridge
{
    internal const string PaletteRole = "NPC-000038-Palette";
    internal const string StudioRole = "Studio";
    private static readonly Regex Token = new Regex(@"\A[0-9A-F]{64}\z", RegexOptions.CultureInvariant);

    internal static PaletteState Run(string directory, PaletteAction action, string preset, string token)
    {
        string args = "-Action " + action;
        switch (action) {
            case PaletteAction.Status:
                break;
            case PaletteAction.Apply:
                if (PalettePreset.Find(preset) == null) throw new InvalidDataException("请选择可用的肤色档位。");
                args += " -Preset " + preset + " -ExpectedToken " + RequireToken(token);
                break;
            case PaletteAction.Undo:
                args += " -ExpectedToken " + RequireToken(token);
                break;
            default:
                throw new ArgumentOutOfRangeException("action");
        }
        return Parse(StudioCommand.Execute(directory, "Palette.ps1", args, action == PaletteAction.Status ? 10000 : -1));
    }

    private static string RequireToken(string token)
    {
        if (token == null || !Token.IsMatch(token)) throw new InvalidDataException("请先刷新肤色状态，再重试。");
        return token;
    }

    internal static PaletteState Parse(StudioScriptReply reply)
    {
        var json = new JavaScriptSerializer { MaxJsonLength = 32768, RecursionLimit = 8 };
        PaletteState state;
        try {
            string text = reply.Output.Trim().TrimStart('\uFEFF').Trim();
            if (!text.StartsWith("{", StringComparison.Ordinal) || !text.EndsWith("}", StringComparison.Ordinal))
                throw new ArgumentException();
            state = json.Deserialize<PaletteState>(text);
        } catch (ArgumentException) { throw InvalidReply(reply); }
          catch (InvalidOperationException) { throw InvalidReply(reply); }
        if (state == null || state.ok != (reply.ExitCode == 0) ||
            ((state.canApply || state.canUndo) && (!state.supported || state.token == null || !Token.IsMatch(state.token))) ||
            (state.supported && state.role != PaletteRole && state.role != StudioRole) ||
            (state.preset != null && PalettePreset.Find(state.preset) == null) ||
            (state.loadedPreset != null && (!state.running || !state.runtimeLoaded || PalettePreset.Find(state.loadedPreset) == null)))
            throw InvalidReply(reply);
        return state;
    }

    private static InvalidDataException InvalidReply(StudioScriptReply reply)
    {
        return new InvalidDataException("肤色状态接口返回无效结果。" + (String.IsNullOrWhiteSpace(reply.Error) ? "" : "\r\n" + reply.Error));
    }
}
