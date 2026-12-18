using System;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class PalettePage : UserControl
{
    private readonly Func<PaletteAction, string, string, Task<PaletteState>> transport;
    private readonly Label role = ValueLabel();
    private readonly Label saved = ValueLabel();
    private readonly Label chosen = ValueLabel();
    private readonly Label runtime = BodyLabel();
    private readonly Label legacy = BodyLabel();
    private readonly Label feedback = BodyLabel();
    private readonly TableLayoutPanel layout;
    private readonly PalettePresetCard[] cards;
    private readonly Button apply = ActionButton("保存并应用", true);
    private readonly Button undo = ActionButton("撤销上次调色", false);
    private readonly Button refresh = ActionButton("刷新状态", false);
    private PaletteState state;
    private bool requesting;

    internal bool Busy { get; private set; }

    internal PalettePage(string directory, Func<PaletteAction, string, string, PaletteState> fixture = null)
    {
        if (fixture == null) transport = (action, preset, token) => Task.Run(() => PaletteBridge.Run(directory, action, preset, token));
        else transport = (action, preset, token) => Task.FromResult(fixture(action, preset, token));
        BackColor = StudioTheme.Canvas;
        AutoScroll = true;
        layout = new TableLayoutPanel { ColumnCount = 1, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Dock = DockStyle.Top, Padding = StudioTheme.Pad(16) };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        Controls.Add(layout);

        var summary = new TableLayoutPanel { ColumnCount = 3, RowCount = 2, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Dock = DockStyle.Fill, BackColor = Color.White, Padding = StudioTheme.Pad(14, 10, 14, 12), Margin = StudioTheme.Pad(0, 0, 0, 8) };
        for (int i = 0; i < 3; i++) summary.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100F / 3));
        AddSummary(summary, 0, "当前角色", role);
        AddSummary(summary, 1, "已保存档位", saved);
        AddSummary(summary, 2, "选中档位", chosen);
        layout.Controls.Add(summary);

        runtime.Margin = StudioTheme.Pad(1, 0, 0, 6);
        layout.Controls.Add(runtime);
        layout.Controls.Add(BodyLabel("色块按 038 材质估算，实际肤色受所选模板和光线影响。"));

        var swatches = new TableLayoutPanel { ColumnCount = 1, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Dock = DockStyle.Fill, BackColor = Color.White, Margin = StudioTheme.Pad(0, 4, 0, 8) };
        swatches.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        cards = PalettePreset.All.Select(preset => new PalettePresetCard(preset)).ToArray();
        foreach (PalettePresetCard card in cards) {
            card.CheckedChanged += delegate { UpdateSelection(); };
            swatches.Controls.Add(card);
        }
        layout.Controls.Add(swatches);

        layout.Controls.Add(BodyLabel("所有模板共用肤色配置，保存后下次启动仍有效。撤销仅恢复调色配置。"));
        legacy.ForeColor = Color.FromArgb(133, 76, 23);
        layout.Controls.Add(legacy);
        var actions = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            WrapContents = false, Margin = StudioTheme.Pad(0, 3, 0, 3) };
        actions.Controls.AddRange(new Control[] { apply, undo, refresh });
        layout.Controls.Add(actions);
        feedback.ForeColor = StudioTheme.Ink;
        layout.Controls.Add(feedback);
        SizeChanged += delegate { ResizeNotes(); };
        apply.Click += async delegate { await Request(PaletteAction.Apply, true); };
        undo.Click += async delegate { await Request(PaletteAction.Undo, true); };
        refresh.Click += async delegate { await Request(PaletteAction.Status, true); };
        ShowState();
    }

    private static Label ValueLabel()
    {
        return new Label { AutoSize = true, ForeColor = StudioTheme.Ink, Margin = Padding.Empty };
    }

    private static Label BodyLabel(string text = "")
    {
        return new Label { Text = text, AutoSize = true, ForeColor = StudioTheme.Muted, Margin = StudioTheme.Pad(1, 2, 0, 5) };
    }

    private static Button ActionButton(string text, bool primary)
    {
        return new Button { Text = text, AutoSize = true, Tag = primary ? "primary" : null,
            Padding = StudioTheme.Pad(9, 4, 9, 4), Margin = StudioTheme.Pad(0, 0, 8, 0) };
    }

    private static void AddSummary(TableLayoutPanel summary, int column, string title, Label value)
    {
        var caption = BodyLabel(title);
        caption.Margin = StudioTheme.Pad(0, 0, 0, 4);
        summary.Controls.Add(caption, column, 0);
        summary.Controls.Add(value, column, 1);
    }

    private void ResizeNotes()
    {
        int width = Math.Max(StudioTheme.Px(360), ClientSize.Width - layout.Padding.Horizontal - StudioTheme.Px(12));
        foreach (Label label in layout.Controls.OfType<Label>()) label.MaximumSize = new Size(width, 0);
        foreach (Label label in new[] { role, saved, chosen }) label.MaximumSize = new Size(Math.Max(StudioTheme.Px(120), width / 3), 0);
    }

    private PalettePreset Selection {
        get {
            PalettePresetCard card = cards.FirstOrDefault(item => item.Checked);
            return card == null ? null : card.Preset;
        }
    }

    private void SelectPreset(string id)
    {
        foreach (PalettePresetCard card in cards) card.Checked = card.Preset.Id == id;
    }

    internal async void RefreshState() { await Request(PaletteAction.Status, false); }

    private async Task Request(PaletteAction action, bool interactive)
    {
        if (requesting || IsDisposed || Disposing) return;
        if ((action == PaletteAction.Apply && !apply.Enabled) || (action == PaletteAction.Undo && !undo.Enabled)) return;
        requesting = true;
        Busy = action != PaletteAction.Status;
        PalettePreset selection = Selection;
        string id = selection == null ? null : selection.Id;
        string token = state == null ? null : state.token;
        if (interactive) feedback.Text = action == PaletteAction.Status ? "正在读取肤色状态…" :
            action == PaletteAction.Apply ? "正在保存肤色…" : "正在撤销上次调色…";
        UpdateSelection();
        try {
            PaletteState next = await transport(action, id, token);
            if (IsDisposed || Disposing) return;
            PaletteState previous = state;
            state = next;
            if (previous == null || previous.role != next.role || previous.token != next.token || action == PaletteAction.Undo)
                SelectPreset(next.preset);
            if (interactive || !next.ok || !next.supported) feedback.Text = next.message ?? "";
            else if (previous == null || previous.role != next.role || previous.token != next.token)
                feedback.Text = "";
        } catch (InvalidOperationException error) {
            ShowError(error);
        } catch (InvalidDataException error) {
            ShowError(error);
        } catch (IOException error) {
            ShowError(error);
        } catch (Win32Exception error) {
            ShowError(error);
        } finally {
            Busy = requesting = false;
            if (!IsDisposed && !Disposing) ShowState();
        }
    }

    private void ShowError(Exception error)
    {
        if (IsDisposed || Disposing) return;
        state = null;
        feedback.Text = error.Message;
    }

    private void ShowState()
    {
        string currentRole = state == null ? null : state.role;
        role.Text = RoleName(currentRole);
        PalettePreset stored = state == null ? null : PalettePreset.Find(state.preset);
        saved.Text = state != null && state.legacy ? "旧版曼迪标记" : stored == null ? "—" :
            stored.NameFor(currentRole) + (state.isDefault ? "（未保存，默认）" : "");
        runtime.Text = "游戏内状态  " + RuntimeText(state);
        legacy.Visible = state != null && state.legacy;
        if (legacy.Visible) legacy.Text = "当前保留了旧版曼迪标记。保存新色号后会替换该标记。";
        foreach (PalettePresetCard card in cards) card.SetRole(currentRole);
        UpdateSelection();
        ResizeNotes();
    }

    internal static string RoleName(string role)
    {
        if (role == PaletteBridge.PaletteRole) return "038 肤色版";
        if (role == PaletteBridge.StudioRole) return "Studio 工作台换脸版";
        return String.IsNullOrEmpty(role) ? "未识别" : role + "（不支持调色）";
    }

    internal static string RuntimeText(PaletteState state)
    {
        if (state == null) return "等待读取";
        if (!String.IsNullOrWhiteSpace(state.runtimeMessage)) {
            if (state.running && state.runtimeLoaded && PalettePreset.Find(state.loadedPreset) != null)
                return state.runtimeMessage + "  " + PalettePreset.Find(state.loadedPreset).NameFor(state.role);
            return state.runtimeMessage;
        }
        if (!state.running) return "游戏未运行";
        if (!state.runtimeLoaded) return "未确认匹配的调色模块";
        PalettePreset loaded = PalettePreset.Find(state.loadedPreset);
        return loaded == null ? "调色模块已加载，本局实际档位尚未确认" : "已加载 " + loaded.NameFor(state.role);
    }

    private void UpdateSelection()
    {
        foreach (PalettePresetCard card in cards) card.Enabled = !requesting;
        PalettePreset selection = Selection;
        chosen.Text = selection == null ? "未选择" : selection.NameFor(state == null ? null : state.role);
        apply.Enabled = !requesting && state != null && state.ok && state.canApply && selection != null &&
            (selection.Id != state.preset || state.isDefault || state.legacy);
        undo.Enabled = !requesting && state != null && state.ok && state.canUndo;
        refresh.Enabled = !requesting;
    }

#if STUDIO_TEST
    internal void WaitFixture(string stage = "status")
    {
        var elapsed = System.Diagnostics.Stopwatch.StartNew();
        while (requesting && elapsed.ElapsedMilliseconds < 4000) {
            Application.DoEvents();
            System.Threading.Thread.Sleep(10);
        }
        if (requesting || state == null)
            throw new InvalidOperationException("Palette fixture failed at " + stage + " (busy " + requesting + ", state " + (state != null) + "). " + feedback.Text);
    }

    internal void TestSelectionFixture()
    {
        if (Selection == null || Selection.Id != "light" || state.preset != "light" || !state.isDefault)
            throw new InvalidOperationException("Palette did not distinguish an effective default from a saved preset.");
        cards.First(item => item.Preset.Id == "warm").Checked = true;
        if (state.preset != "light" || !apply.Enabled) throw new InvalidOperationException("Selecting a color incorrectly changed saved state.");
        apply.PerformClick();
        WaitFixture("apply");
        if (state.preset != "warm" || Selection.Id != "warm" || !undo.Enabled)
            throw new InvalidOperationException("Palette apply did not update both selected and saved state.");
        undo.PerformClick();
        WaitFixture("undo");
        if (state.preset != "light" || Selection.Id != "light" || undo.Enabled)
            throw new InvalidOperationException("Palette undo did not restore the prior state.");
    }

    internal void ScrollToActionsFixture()
    {
        if (!VerticalScroll.Visible)
            throw new InvalidOperationException("Minimum-height palette must expose a vertical scrollbar.");
        ScrollControlIntoView(apply);
        Application.DoEvents();
        int bottom = PointToClient(apply.PointToScreen(new Point(0, apply.Height))).Y;
        if (bottom > ClientSize.Height || VerticalScroll.Value == 0)
            throw new InvalidOperationException("The palette action bar cannot be reached by scrolling.");
    }
#endif
}

internal sealed class PalettePresetCard : RadioButton
{
    internal readonly PalettePreset Preset;
    private string role;
    private bool hover;

    internal PalettePresetCard(PalettePreset preset)
    {
        Preset = preset;
        Appearance = Appearance.Button;
        Dock = DockStyle.Fill;
        Height = StudioTheme.Px(37);
        Margin = Padding.Empty;
        Cursor = Cursors.Hand;
        SetStyle(ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
        SetRole(null);
    }

    internal void SetRole(string value)
    {
        role = value;
        AccessibleName = Preset.NameFor(role) + "，" + Preset.CaptionFor(role) + "，" + Preset.CodeFor(role);
        Invalidate();
    }

    protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); hover = true; Invalidate(); }
    protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); hover = false; Invalidate(); }
    protected override void OnCheckedChanged(EventArgs e) { base.OnCheckedChanged(e); Invalidate(); }

    protected override void OnPaint(PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        g.Clear(Checked || hover ? StudioTheme.Tint : Color.White);
        using (var line = new Pen(StudioTheme.Line)) g.DrawLine(line, 0, Height - 1, Width, Height - 1);
        int centerY = Height / 2;
        int radius = StudioTheme.Px(6);
        var marker = new Rectangle(StudioTheme.Px(13), centerY - radius, 2 * radius, 2 * radius);
        using (var pen = new Pen(Checked ? StudioTheme.Accent : StudioTheme.Muted)) g.DrawEllipse(pen, marker);
        if (Checked) {
            int inset = StudioTheme.Px(3);
            using (var fill = new SolidBrush(StudioTheme.Accent)) g.FillEllipse(fill, Rectangle.Inflate(marker, -inset, -inset));
        }

        int chip = StudioTheme.Px(23);
        int x = StudioTheme.Px(39);
        bool dynamic = Preset.UsesActiveFace(role);
        PaintChip(g, new Rectangle(x, centerY - chip / 2, chip, chip), dynamic ? StudioTheme.Canvas : Preset.First, dynamic);
        PaintChip(g, new Rectangle(x + chip, centerY - chip / 2, chip, chip), dynamic ? Color.White : Preset.Second, dynamic);
        int nameX = StudioTheme.Px(103), detailX = StudioTheme.Px(243), codeWidth = StudioTheme.Px(119);
        int codeX = Math.Max(detailX, Width - codeWidth);
        Draw(g, Preset.NameFor(role), nameX, detailX - nameX, Checked ? StudioTheme.Accent : StudioTheme.Ink, false);
        Draw(g, Preset.CaptionFor(role), detailX, codeX - detailX, StudioTheme.Muted, false);
        Draw(g, Preset.CodeFor(role), codeX, Width - codeX - StudioTheme.Px(13), StudioTheme.Muted, true);
        if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(g, Rectangle.Inflate(ClientRectangle, -3, -3));
    }

    private static void PaintChip(Graphics g, Rectangle area, Color color, bool dynamic)
    {
        using (var brush = new SolidBrush(color)) g.FillRectangle(brush, area);
        if (dynamic) using (var line = new Pen(StudioTheme.Line)) g.DrawRectangle(line, area);
    }

    private void Draw(Graphics graphics, string text, int x, int width, Color color, bool right)
    {
        if (width <= 0) return;
        TextRenderer.DrawText(graphics, text, Font, new Rectangle(x, 0, width, Height), color,
            TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.SingleLine |
            (right ? TextFormatFlags.Right : TextFormatFlags.Left));
    }
}
