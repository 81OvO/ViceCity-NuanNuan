using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

internal sealed class LookPanel : UserControl
{
    private readonly ComboBox picker = Selector("妆容候选与收藏");
    private readonly Button previous = MakeupPage.ActionButton("上一条候选");
    private readonly Button next = MakeupPage.ActionButton("下一条候选");
    private readonly Button preview = MakeupPage.ActionButton("预览勾选部位");
    private readonly Button previewWhole = MakeupPage.ActionButton("预览抓取整妆");
    private readonly Button save = MakeupPage.ActionButton("收藏所选妆容…");
    private readonly CheckBox[] layerChecks = LookLayer.Categories.Select(category =>
        new CheckBox { AutoSize = true, Text = LookLayer.Part(category),
            AccessibleName = "选择妆层：" + LookLayer.Part(category), Tag = category,
            Margin = StudioTheme.Pad(0, 0, 16, 4), UseVisualStyleBackColor = true }).ToArray();
    private readonly Label summary = MakeupPage.Caption("");
    private readonly ToolTip tips = new ToolTip { AutoPopDelay = 15000 };
    private readonly Action<NpcLook, bool> send;
    private readonly LookLibrary library;
    private bool ready, waiting, queueOnly, changingLayers, allowParts, allowWhole;

    internal LookPanel(string directory, Action<NpcLook, bool> send)
    {
        this.send = send;
        library = new LookLibrary(directory);
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        Dock = DockStyle.Fill;
        Margin = StudioTheme.Pad(0, 10, 0, 0);
        var layout = MakeupPage.Rows(5, 100);
        layout.Controls.Add(MakeupPage.Heading("抓取的 NPC 妆容"), 0, 0);
        var candidate = MakeupPage.Rows(1, 0, 100, 0, 0);
        candidate.Margin = StudioTheme.Pad(0, 6, 0, 5);
        candidate.Controls.Add(MakeupPage.Caption("候选／收藏"), 0, 0);
        candidate.Controls.Add(picker, 1, 0);
        candidate.Controls.Add(previous, 2, 0);
        candidate.Controls.Add(next, 3, 0);
        layout.Controls.Add(candidate, 0, 1);

        var layers = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, WrapContents = true,
            Margin = StudioTheme.Pad(0, 2, 0, 1), Padding = StudioTheme.Pad(0, 2, 0, 0),
            AccessibleName = "选择要预览的妆层" };
        foreach (CheckBox check in layerChecks) {
            layers.Controls.Add(check);
            check.CheckedChanged += delegate {
                if (!changingLayers) {
                    ShowSummary(null);
                    SetReady(ready, waiting, queueOnly, allowParts, allowWhole);
                }
            };
        }
        layout.Controls.Add(layers, 0, 2);

        var actions = MakeupPage.Rows(1, 0, 0, 0, 100);
        actions.Margin = StudioTheme.Pad(0, 3, 0, 2);
        LiveMakeupPanel.ReserveButtonCaption(preview, "排队预览勾选部位");
        LiveMakeupPanel.ReserveButtonCaption(previewWhole, "排队预览抓取整妆");
        preview.Margin = Padding.Empty;
        preview.Tag = "primary";
        actions.Controls.Add(preview, 0, 0);
        actions.Controls.Add(previewWhole, 1, 0);
        actions.Controls.Add(save, 2, 0);
        layout.Controls.Add(actions, 0, 3);
        summary.Margin = StudioTheme.Pad(0, 5, 0, 0);
        summary.ForeColor = StudioTheme.Accent;
        layout.Controls.Add(summary, 0, 4);
        Controls.Add(layout);
        SizeChanged += delegate { summary.MaximumSize = new Size(Math.Max(StudioTheme.Px(150), ClientSize.Width), 0); };

        picker.FormattingEnabled = true;
        picker.Format += delegate(object sender, ListControlConvertEventArgs args) {
            var look = args.ListItem as NpcLook;
            if (look != null) args.Value = (look.Saved ? "收藏  " : "") + look.Name;
        };
        picker.DropDown += delegate {
            if (picker.Items.Count == 0) return;
            int width = picker.Items.Cast<object>().Max(x => TextRenderer.MeasureText(picker.GetItemText(x), picker.Font).Width);
            picker.DropDownWidth = Math.Min(Screen.FromControl(this).WorkingArea.Width, Math.Max(picker.Width, width + StudioTheme.Px(32)));
        };
        picker.SelectedIndexChanged += delegate { SelectLayers(); };
        previous.Click += delegate { Step(-1); };
        next.Click += delegate { Step(1); };
        preview.Click += delegate { Submit(SelectedParts); };
        previewWhole.Click += delegate { Submit(Whole); };
        save.Click += delegate { SaveChosen(); };
        tips.SetToolTip(preview, "仅预览勾选部位，其他妆层保持不变。");
        tips.SetToolTip(previewWhole, "只用于可作为整妆预览的候选，可能卸下候选中已确认缺少的部位。");
        tips.SetToolTip(previous, "只切换候选，不会自动试妆。");
        tips.SetToolTip(next, "只切换候选，不会自动试妆。");
        tips.SetToolTip(save, "只收藏当前所选范围，不写入游戏存档。临时候选在退出工作台后清空。");

        string warning = null;
        try {
            int rejected;
            picker.Items.AddRange(library.Load(out rejected).ToArray());
            if (rejected > 0) warning = "已跳过 " + rejected + " 个损坏的收藏";
        } catch (Exception error) {
            if (!(error is IOException || error is UnauthorizedAccessException)) throw;
            warning = "收藏读取失败，请检查目录权限";
        }
        if (picker.Items.Count == 0) picker.Items.Add("从 ID 抓取添加候选");
        picker.SelectedIndex = 0;
        ShowSummary(warning);
        SetReady(false, false, false);
    }

    private static ComboBox Selector(string name)
    {
        return new ComboBox { AccessibleName = name, Margin = Padding.Empty, Width = 1,
            DropDownStyle = ComboBoxStyle.DropDownList, Anchor = AnchorStyles.Left | AnchorStyles.Right };
    }

    internal void AcceptLook(NpcLook look)
    {
        var existing = picker.Items.OfType<NpcLook>().FirstOrDefault(x => !x.Saved && x.Identity == look.Identity);
        bool saved = picker.Items.OfType<NpcLook>().Any(x => x.Saved && x.Identity == look.Identity);
        if (Selected == null) picker.Items.Clear();
        if (existing != null) picker.Items.Remove(existing);
        picker.Items.Insert(0, look);
        picker.SelectedIndex = 0;
        SelectLayers();
        ShowSummary((existing != null ? "重复妆容，已选中" : saved ? "已有相同收藏" : "已抓取") +
            "，尚未提交。请点「" + (look.Overlay ? "预览勾选部位" : "预览抓取整妆") + "」。");
    }

    private NpcLook Selected { get { return picker.SelectedItem as NpcLook; } }
    private NpcLook Whole { get { return Selected != null && !Selected.Overlay ? Selected : null; } }
    private NpcLook Chosen { get { return SelectedParts ?? Whole; } }
    private NpcLook SelectedParts
    {
        get {
            NpcLook look = Selected;
            if (look == null) return null;
            var selected = layerChecks.Where(check => check.Checked).Select(check => (string)check.Tag).ToArray();
            if (selected.Length == 0 || selected.Any(category => !look.Layers.Any(layer => layer.Category == category))) return null;
            return look.SelectOverlay(selected);
        }
    }

    private void SelectLayers()
    {
        NpcLook look = Selected;
        changingLayers = true;
        try {
            foreach (CheckBox check in layerChecks)
                check.Checked = look != null && look.Overlay && look.Layers.Any(layer => layer.Category == (string)check.Tag);
        } finally { changingLayers = false; }
        ShowSummary(null);
        SetReady(ready, waiting, queueOnly, allowParts, allowWhole);
    }

    private void ShowSummary(string text)
    {
        NpcLook look = Selected, parts = SelectedParts;
        string current = look == null ?
            "到「ID 抓取」点「只抓妆容」，或选择已收藏的妆容。这里的预览不写入游戏存档。" :
            parts != null ? "已勾选 " + String.Join("、", parts.Layers.Select(x => x.Label)) + "。其他妆层保留。" :
            "当前未勾选任何部位。" + (Whole != null ? " 可选整妆；整妆可能卸下已确认缺少的部位。" : " 请至少勾选一项。");
        summary.Text = (text == null ? "" : text + "   ·   ") + current;
        string detail = look == null ? "" : look.Name + Environment.NewLine +
            String.Join(Environment.NewLine, look.Layers.Select(x => x.Label + "   " + x.KitId + "   来源模型 " + x.Model));
        tips.SetToolTip(summary, detail);
        tips.SetToolTip(picker, detail);
    }

    internal void SetReady(bool ready, bool waiting, bool queueOnly, bool allowParts = false, bool allowWhole = false)
    {
        this.ready = ready;
        this.waiting = waiting;
        this.queueOnly = queueOnly;
        this.allowParts = allowParts;
        this.allowWhole = allowWhole;
        NpcLook look = Selected;
        var parts = SelectedParts;
        picker.Enabled = look != null && !waiting;
        foreach (CheckBox check in layerChecks) {
            check.Enabled = look != null && !waiting && look.Layers.Any(layer => layer.Category == (string)check.Tag);
            tips.SetToolTip(check, look == null || !look.Layers.Any(layer => layer.Category == (string)check.Tag) ? "本候选没有此妆层" : null);
        }
        preview.Text = queueOnly ? "排队预览勾选部位" : "预览勾选部位";
        previewWhole.Text = queueOnly ? "排队预览抓取整妆" : "预览抓取整妆";
        preview.Enabled = parts != null && ready && !waiting && allowParts;
        previewWhole.Enabled = Whole != null && ready && !waiting && allowWhole;
        save.Text = parts != null ? "收藏勾选部位…" : Whole != null ? "收藏抓取整妆…" : "收藏所选妆容…";
        save.Enabled = Chosen != null && !waiting;
        previous.Enabled = next.Enabled = look != null && !waiting && Group().Length > 1;
    }

    private NpcLook[] Group()
    {
        return picker.Items.OfType<NpcLook>().Where(x => x.Saved == Selected.Saved).ToArray();
    }

    private void Step(int offset)
    {
        if (Selected == null || waiting) return;
        var group = Group();
        int index = Array.IndexOf(group, Selected);
        picker.SelectedItem = group[(index + offset + group.Length) % group.Length];
    }

    private void Submit(NpcLook look)
    {
        if (look != null && ready && !waiting && (look.Overlay ? allowParts : allowWhole)) send(look, false);
    }

    private void SaveChosen()
    {
        NpcLook selected = Chosen;
        if (selected == null || waiting) return;
        using (var dialog = new NuanNuanWindow { Text = "保存妆容预设", StartPosition = FormStartPosition.CenterParent,
            FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false,
            AutoScaleMode = AutoScaleMode.None, Font = Font, BackColor = Color.White, Padding = StudioTheme.Pad(18),
            ClientSize = new Size(StudioTheme.Px(480), StudioTheme.Px(208)) }) {
            var layout = MakeupPage.Rows(5, 100);
            var title = MakeupPage.Heading("收藏所选妆容  ·  " + selected.Scope);
            var description = MakeupPage.Caption(selected.Name + "\n" + selected.Summary());
            description.MaximumSize = new Size(StudioTheme.Px(440), 0);
            description.Margin = StudioTheme.Pad(0, 8, 0, 10);
            var name = new TextBox { AccessibleName = "妆容预设名称", MaxLength = 32, Dock = DockStyle.Top,
                Text = selected.Saved ? selected.Name : selected.Name + " " + selected.Scope, Margin = Padding.Empty };
            var status = MakeupPage.Caption("只保存上方所选妆层。不会修改脸模或游戏存档。");
            status.Margin = StudioTheme.Pad(0, 6, 0, 10);
            var row = MakeupPage.Rows(1, 100, 0, 0);
            var ok = MakeupPage.ActionButton("保存收藏");
            var cancel = MakeupPage.ActionButton("取消");
            ok.Tag = "primary";
            cancel.DialogResult = DialogResult.Cancel;
            row.Controls.Add(cancel, 1, 0);
            row.Controls.Add(ok, 2, 0);
            layout.Controls.Add(title, 0, 0);
            layout.Controls.Add(description, 0, 1);
            layout.Controls.Add(name, 0, 2);
            layout.Controls.Add(status, 0, 3);
            layout.Controls.Add(row, 0, 4);
            dialog.Controls.Add(layout);
            dialog.AcceptButton = ok;
            dialog.CancelButton = cancel;
            dialog.Shown += delegate { name.Focus(); name.SelectAll(); };
            NpcLook saved = null;
            ok.Click += delegate {
                try { saved = library.Save(selected, name.Text); }
                catch (Exception error) {
                    if (!(error is IOException || error is UnauthorizedAccessException || error is ArgumentException)) throw;
                    status.Text = error is ArgumentException || error.Message.StartsWith("已有同名收藏", StringComparison.Ordinal) ?
                        error.Message : "无法保存，请检查个人妆容收藏目录的写入权限。";
                    name.Focus();
                    return;
                }
                dialog.DialogResult = DialogResult.OK;
            };
            StudioTheme.Apply(dialog);
            if (dialog.ShowDialog(FindForm()) == DialogResult.OK && saved != null) {
                picker.Items.Add(saved);
                picker.SelectedItem = saved;
                ShowSummary("已保存收藏");
            }
        }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) tips.Dispose();
        base.Dispose(disposing);
    }
}
