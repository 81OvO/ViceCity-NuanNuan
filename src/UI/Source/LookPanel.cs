#if !STUDIO_PROTECTION_ONLY
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

internal sealed class LookPanel : UserControl
{
    private readonly ComboBox picker = Selector("妆容候选与收藏");
    private readonly ComboBox scope = Selector("试妆与收藏范围");
    private readonly Button previous = MakeupPage.ActionButton("上一套");
    private readonly Button next = MakeupPage.ActionButton("下一套");
    private readonly Button preview = MakeupPage.ActionButton("预览所选");
    private readonly Button save = MakeupPage.ActionButton("保存妆容…");
    private readonly Label summary = MakeupPage.Caption("");
    private readonly ToolTip tips = new ToolTip { AutoPopDelay = 15000 };
    private readonly Action<NpcLook, bool> send;
    private readonly LookLibrary library;
    private bool ready, waiting, queueOnly;

    internal LookPanel(string directory, Action<NpcLook, bool> send)
    {
        this.send = send;
        library = new LookLibrary(directory);
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        Dock = DockStyle.Fill;
        Margin = StudioTheme.Pad(0, 8, 0, 0);
        var layout = MakeupPage.Rows(2, 100);
        var actions = MakeupPage.Rows(1, 0, 100, 0, 0, 0, 0, 0);
        actions.Controls.Add(MakeupPage.Caption("目标妆容"), 0, 0);
        actions.Controls.Add(picker, 1, 0);
        scope.Width = StudioTheme.Px(94);
        scope.Margin = StudioTheme.Pad(8, 0, 0, 0);
        actions.Controls.Add(scope, 2, 0);
        actions.Controls.Add(previous, 3, 0);
        actions.Controls.Add(next, 4, 0);
        actions.Controls.Add(preview, 5, 0);
        actions.Controls.Add(save, 6, 0);
        preview.Tag = "primary";
        summary.Margin = StudioTheme.Pad(0, 6, 0, 0);
        summary.ForeColor = StudioTheme.Accent;
        layout.Controls.Add(actions, 0, 0);
        layout.Controls.Add(summary, 0, 1);
        Controls.Add(layout);
        SizeChanged += delegate { summary.MaximumSize = new Size(Math.Max(StudioTheme.Px(150), ClientSize.Width), 0); };

        picker.FormattingEnabled = scope.FormattingEnabled = true;
        picker.Format += delegate(object sender, ListControlConvertEventArgs args) {
            var look = args.ListItem as NpcLook;
            if (look != null) args.Value = (look.Saved ? "收藏  " : "") + look.Name;
        };
        picker.DropDown += delegate {
            int width = picker.Items.Cast<object>().Max(x => TextRenderer.MeasureText(picker.GetItemText(x), picker.Font).Width);
            picker.DropDownWidth = Math.Min(Screen.FromControl(this).WorkingArea.Width, Math.Max(picker.Width, width + StudioTheme.Px(32)));
        };
        scope.Format += delegate(object sender, ListControlConvertEventArgs args) {
            var look = args.ListItem as NpcLook;
            if (look != null) args.Value = look.Scope;
        };
        picker.SelectedIndexChanged += delegate { SelectScope(); };
        scope.SelectedIndexChanged += delegate { ShowSummary(null); };
        previous.Click += delegate { Step(-1); };
        next.Click += delegate { Step(1); };
        preview.Click += delegate { if (Chosen != null && ready && !waiting) send(Chosen, false); };
        save.Click += delegate { SaveChosen(); };
        tips.SetToolTip(previous, "选择同组上一套。角色可操控时直接预览，暂停或未连接时仅切换选择。");
        tips.SetToolTip(next, "选择同组下一套。角色可操控时直接预览，暂停或未连接时仅切换选择。");
        tips.SetToolTip(save, "仅收藏所选妆层，不写入游戏存档。临时候选在退出工作台后清空。");
        tips.SetToolTip(scope, "整套会卸下目标缺少的妆层。选分项时，其他妆层保留。");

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
        SelectScope();
        ShowSummary(existing != null ? "重复妆容，已选中" : saved ? "已有相同收藏" :
            look.Overlay ? "部分未验证，仅可替换已读项" : "已加入候选");
    }

    private NpcLook Selected { get { return picker.SelectedItem as NpcLook; } }
    private NpcLook Chosen { get { return scope.SelectedItem as NpcLook; } }

    private void SelectScope()
    {
        scope.Items.Clear();
        if (Selected != null) {
            scope.Items.AddRange(Selected.Choices().ToArray());
            scope.SelectedIndex = 0;
        } else {
            scope.Items.Add("整套 / 分项");
            scope.SelectedIndex = 0;
        }
        ShowSummary(null);
        SetReady(ready, waiting, queueOnly);
    }

    private void ShowSummary(string text)
    {
        NpcLook look = Chosen;
        summary.Text = (text == null ? "" : text + "   ·   ") + (look == null ?
            "在「ID 抓取」中选择附近人物，点击「只抓妆容」。候选退出后清空，收藏可重用。" : look.Summary());
        string detail = look == null ? "" : look.Name + Environment.NewLine +
            String.Join(Environment.NewLine, look.Layers.Select(x => x.Label + "   " + x.KitId + "   来源模型 " + x.Model));
        tips.SetToolTip(summary, detail);
        tips.SetToolTip(picker, detail);
    }

    internal void SetReady(bool ready, bool waiting, bool queueOnly)
    {
        this.ready = ready;
        this.waiting = waiting;
        this.queueOnly = queueOnly;
        bool hasLook = Chosen != null;
        picker.Enabled = save.Enabled = hasLook && !waiting;
        scope.Enabled = hasLook && !waiting && scope.Items.Count > 1;
        preview.Enabled = hasLook && ready && !waiting;
        previous.Enabled = next.Enabled = hasLook && !waiting && Group().Length > 1;
    }

    private NpcLook[] Group()
    {
        return picker.Items.OfType<NpcLook>().Where(x => x.Saved == Selected.Saved).ToArray();
    }

    private void Step(int offset)
    {
        var group = Group();
        int index = Array.IndexOf(group, Selected);
        picker.SelectedItem = group[(index + offset + group.Length) % group.Length];
        if (ready && !waiting && !queueOnly) send(Chosen, true);
    }

    private void SaveChosen()
    {
        NpcLook selected = Chosen;
        if (selected == null || waiting) return;
        using (var dialog = new JingHuiWindow { Text = "保存妆容预设", StartPosition = FormStartPosition.CenterParent,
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
                        error.Message : "无法保存，请检查工作台目录权限。";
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
#endif
