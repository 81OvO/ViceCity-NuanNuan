using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Windows.Forms;


internal sealed class MakeupPage : UserControl
{
    private readonly string historyPath;
    private readonly FacePage face;
    private readonly ToolTip tips = new ToolTip { AutoPopDelay = 15000, InitialDelay = 350, ReshowDelay = 100 };
    private readonly Label target = Caption("");
    private readonly Label status = Caption("");
    private readonly Label details = Caption("");
    private readonly LinkLabel showDetails = new LinkLabel { Text = "查看编号", AutoSize = true, Anchor = AnchorStyles.Left,
        Margin = Padding.Empty, LinkColor = StudioTheme.Accent, ActiveLinkColor = StudioTheme.Accent, LinkBehavior = LinkBehavior.HoverUnderline };
    private readonly Button save = ActionButton("保存为脸模模板");
    private readonly Button apply = ActionButton("应用脸模与妆容");
    private readonly Button pickSet = ActionButton("带入采集组合…");
    private List<MakeupHistorySet> sets = new List<MakeupHistorySet>();
    private readonly Slot[] slots = new Slot[MakeupPart.All.Length];
    private readonly MakeupGuardPanel protection;
    internal void RefreshProtection() { protection.RefreshGame(); }
#if !STUDIO_PROTECTION_ONLY
    private readonly LiveMakeupPanel live;
    private readonly Panel scroll;
    internal void AcceptLook(NpcLook look)
    {
        live.AcceptLook(look);
        scroll.AutoScrollPosition = Point.Empty;
    }
#endif

    internal MakeupPage(string historyPath, FacePage face, string gamePath)
    {
        this.historyPath = historyPath;
        this.face = face;
        var viewport = new Panel { Dock = DockStyle.Fill, AutoScroll = true, BackColor = StudioTheme.Canvas };
        var layout = Rows(2, 100);
        layout.Dock = DockStyle.Top;
        layout.Padding = StudioTheme.Pad(16);
        var game = Rows(2, 100);
        game.BackColor = Color.White;
        game.Margin = StudioTheme.Pad(0, 0, 0, 12);
#if !STUDIO_PROTECTION_ONLY
        scroll = viewport;
        live = new LiveMakeupPanel(gamePath);
        game.Controls.Add(live, 0, 0);
#endif
        protection = new MakeupGuardPanel(gamePath);
        game.Controls.Add(protection, 0, 1);
#if !STUDIO_PROTECTION_ONLY
        live.AvailabilityChanged += RefreshProtection;
#endif
        VisibleChanged += delegate { protection.SetPageVisible(Visible); };
        layout.Controls.Add(game, 0, 0);

        var mix = Rows(5, 100);
        mix.BackColor = Color.White;
        mix.Padding = StudioTheme.Pad(16, 12, 16, 12);
        var heading = Rows(1, 0, 0, 100, 0, 0);
        heading.Controls.Add(Heading("NPC 妆容混搭"), 0, 0);
        heading.Controls.Add(target, 1, 0);
        heading.Controls.Add(showDetails, 2, 0);
        var refresh = ActionButton("刷新历史");
        refresh.Click += delegate { RefreshHistory(); };
        heading.Controls.Add(refresh, 3, 0);
        heading.Controls.Add(pickSet, 4, 0);
        tips.SetToolTip(pickSet, "从同一条 NPC 采集记录带入妆容，保留当前脸模。此功能仍在实验中。");
        mix.Controls.Add(heading, 0, 0);

        var matrix = Rows(4, 0, 42, 58, 0, 0);
        matrix.Margin = StudioTheme.Pad(0, 12, 0, 8);
        matrix.BackColor = StudioTheme.Canvas;
        matrix.Padding = StudioTheme.Pad(12, 9, 12, 6);
        matrix.Controls.Add(Caption("部位"), 0, 0);
        matrix.Controls.Add(Caption("待应用妆容"), 1, 0);
        matrix.Controls.Add(Caption("从采集历史替换"), 2, 0);
        var reset = Caption("重置单项");
        reset.Margin = StudioTheme.Pad(8, 0, 0, 0);
        matrix.Controls.Add(reset, 3, 0);
        matrix.SetColumnSpan(reset, 2);
        foreach (MakeupPart part in MakeupPart.All) {
            var slot = new Slot(part);
            slots[part.Index] = slot;
            int row = part.Index + 1;
            var name = Caption(part.Label);
            name.ForeColor = StudioTheme.Ink;
            matrix.Controls.Add(name, 0, row);
            matrix.Controls.Add(slot.Current, 1, row);
            matrix.Controls.Add(slot.History, 2, row);
            matrix.Controls.Add(slot.Follow, 3, row);
            matrix.Controls.Add(slot.Restore, 4, row);
            slot.History.SelectionChangeCommitted += delegate { ApplyPick(part); };
            slot.History.DropDown += delegate {
                int itemWidth = slot.History.Items.Cast<object>().Max(item => TextRenderer.MeasureText(item.ToString(), slot.History.Font).Width);
                slot.History.DropDownWidth = Math.Min(Screen.FromControl(this).WorkingArea.Width, Math.Max(slot.History.Width, itemWidth + StudioTheme.Px(32)));
            };
            slot.Follow.Click += delegate { face.ChangeMakeup(part, MakeupChoice.Follow); };
            slot.Restore.Click += delegate {
                if (face.Imported != null) face.ChangeMakeup(part, face.Imported.MakeupFor(part));
            };
            tips.SetToolTip(slot.Follow, "沿用游戏默认妆容。商店可能显示露西亚的原妆。");
            tips.SetToolTip(slot.Restore, "恢复载入脸模时的" + part.Label + "。");
        }
        mix.Controls.Add(matrix, 0, 1);

        save.Click += delegate { face.SaveTemplate(); };
        apply.Click += async delegate { await face.ApplyDraft(); };
        apply.Tag = "primary";
        pickSet.Click += delegate { PickSet(); };
        details.Visible = false;
        details.Margin = StudioTheme.Pad(0, 2, 0, 10);
        mix.Controls.Add(details, 0, 2);
        showDetails.LinkClicked += delegate {
            details.Visible = !details.Visible;
            showDetails.Text = details.Visible ? "收起编号" : "查看编号";
        };
        var actions = Rows(1, 100, 0, 0);
        actions.Controls.Add(Caption("退出游戏后再应用。跨人物混搭可能缺少资源。"), 0, 0);
        actions.Controls.Add(save, 1, 0);
        actions.Controls.Add(apply, 2, 0);
        mix.Controls.Add(actions, 0, 3);
        status.Margin = StudioTheme.Pad(0, 8, 0, 0);
        status.ForeColor = StudioTheme.Ink;
        status.Visible = false;
        mix.Controls.Add(status, 0, 4);
        layout.Controls.Add(mix, 0, 1);
        viewport.Controls.Add(layout);
        Controls.Add(viewport);
        mix.SizeChanged += delegate {
            details.MaximumSize = status.MaximumSize = new Size(Math.Max(StudioTheme.Px(100), mix.ClientSize.Width - mix.Padding.Horizontal), 0);
        };
        // Keep all primary actions in view on short displays. Use roomier rows on large ones.
        int previousGap = -1;
        viewport.SizeChanged += delegate {
            int gap = Math.Max(0, Math.Min(12, (viewport.Height - StudioTheme.Px(536)) / StudioTheme.Px(12)));
            if (gap == previousGap) return;
            previousGap = gap;
            mix.SuspendLayout();
            matrix.SuspendLayout();
            mix.Padding = StudioTheme.Pad(16, 12 + gap, 16, 12 + gap);
            matrix.Margin = StudioTheme.Pad(0, 12 + gap, 0, 8 + gap);
            matrix.Padding = StudioTheme.Pad(12, 9 + gap, 12, 6 + gap);
            foreach (Slot slot in slots) {
                slot.Restore.Margin = slot.Follow.Margin = StudioTheme.Pad(8, 7 + gap, 0, 2 + gap / 2);
                slot.History.Margin = StudioTheme.Pad(0, 5 + gap / 2, 0, 0);
                slot.Current.Margin = StudioTheme.Pad(0, 5 + gap / 2, 12, 0);
                matrix.GetControlFromPosition(0, slot.Part.Index + 1).Margin = slot.Current.Margin;
            }
            matrix.ResumeLayout();
            mix.ResumeLayout();
        };
        // Resizing another page can leave the scroll range at its previous height.
        VisibleChanged += delegate { if (Visible) viewport.PerformLayout(); };
        face.DraftChanged += delegate { ShowDraft(); };
        face.StatusChanged += delegate {
            status.Text = face.StatusText;
            status.Visible = !String.IsNullOrWhiteSpace(status.Text);
        };
        ShowDraft();
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) tips.Dispose();
        base.Dispose(disposing);
    }

    internal bool CanClose()
    {
#if STUDIO_PROTECTION_ONLY
        return true;
#else
        return live.CanClose();
#endif
    }

    internal void RefreshHistory()
    {
        var people = Snapshots.History(historyPath);
        sets = MakeupHistorySet.FromHistory(people);
        foreach (Slot slot in slots) {
            var choices = people.Select(item => new HistoryItem(item, slot.Part)).Where(item => item.Option != null).ToArray();
            slot.History.BeginUpdate();
            slot.History.Items.Clear();
            slot.History.Items.Add(choices.Length == 0 ? "暂无可用记录" : "选择来源（" + choices.Length + " 条）");
            slot.History.Items.AddRange(choices);
            slot.History.SelectedIndex = 0;
            slot.History.EndUpdate();
        }
        ShowDraft();
    }

    private void PickSet()
    {
        FaceImport draft = face.Draft;
        if (face.Busy || draft == null) return;
        RefreshHistory();
        using (var dialog = new MakeupSetDialog(sets, draft.Model)) {
            if (dialog.ShowDialog(FindForm()) == DialogResult.OK) face.ChangeMakeupSet(dialog.SelectedSet);
        }
    }

    private void ApplyPick(MakeupPart part)
    {
        ComboBox selector = slots[part.Index].History;
        var option = selector.SelectedItem as HistoryItem;
        if (option == null) return;
        selector.SelectedIndex = 0;
        face.ChangeMakeup(part, option.Option.Choice);
    }

    private void ShowDraft()
    {
        FaceImport draft = face.Draft;
        FaceImport original = face.Imported;
        target.Text = draft == null ? "请先在「换脸与回退」载入脸模" : "脸模  " + ModelName(draft);
        tips.SetToolTip(target, draft == null ? "" : "模型  0x" + draft.Model + "\r\n预设  0x" + draft.Preset);
        showDetails.Visible = draft != null;
        if (draft == null) { details.Visible = false; showDetails.Text = "查看编号"; }
        var lines = new List<string>();
        if (draft != null) lines.Add("脸模  0x" + draft.Model + "    预设  0x" + draft.Preset);
        bool canEdit = !face.Busy && draft != null;
        foreach (Slot slot in slots) {
            MakeupChoice choice = draft == null ? MakeupChoice.Follow : draft.MakeupFor(slot.Part);
            MakeupChoice initial = original == null ? MakeupChoice.Follow : original.MakeupFor(slot.Part);
            bool unchanged = choice.ToString() == initial.ToString();
            HistoryItem match = choice.HasDonor ? slot.History.Items.OfType<HistoryItem>()
                .FirstOrDefault(item => item.Option.Choice.ToString() == choice.ToString()) : null;
            slot.Current.Text = draft == null ? "等待脸模" : choice.FollowsPreset ? "跟随预设" :
                match != null ? match.ShortName : choice.HasDonor ? "其他来源 · " + choice.Kit.Substring(4) :
                unchanged ? "导入时的妆容" : "本脸模 · " + choice.Kit.Substring(4);
            string description = choice.Display();
            if (choice.HasDonor) description += "\r\n模型  0x" + choice.Model + "\r\n预设  0x" + choice.Preset;
            if (choice.FollowsPreset && initial.FollowsPreset) description += " · 导入时未指定";
            lines.Add(slot.Part.Label + "  " + description.Replace("\r\n", "    "));
            tips.SetToolTip(slot.Current, draft == null ? "" : description);
            slot.History.Enabled = canEdit && slot.History.Items.Count > 1;
            slot.Follow.Enabled = canEdit && !choice.FollowsPreset;
            slot.Restore.Enabled = canEdit && !unchanged;
        }
        details.Text = String.Join(Environment.NewLine, lines);
        apply.Enabled = save.Enabled = pickSet.Enabled = canEdit;
    }

    private static string ModelName(FaceImport draft)
    {
        foreach (FaceTemplate template in BuiltInFaceTemplates.All) {
            if (template.Config.StartsWith("model=" + draft.Model + "\n", StringComparison.Ordinal)) return template.Name;
        }
        return "…" + draft.Model.Substring(10);
    }

    internal static Button ActionButton(string text)
    {
        return new Button { Text = text, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Anchor = AnchorStyles.Left, Padding = StudioTheme.Pad(9, 3, 9, 3), Margin = StudioTheme.Pad(8, 0, 0, 0) };
    }

    internal static Label Caption(string text)
    {
        return new Label { Text = text, AutoSize = true, Anchor = AnchorStyles.Left, UseMnemonic = false,
            Margin = StudioTheme.Pad(0, 0, 12, 0), ForeColor = StudioTheme.Muted };
    }

    internal static Label Heading(string text)
    {
        var label = Caption(text);
        label.Font = new Font("Microsoft YaHei UI", 11F, FontStyle.Bold);
        label.ForeColor = StudioTheme.Ink;
        label.Margin = StudioTheme.Pad(0, 0, 16, 0);
        return label;
    }

    internal static TableLayoutPanel Rows(int count, params int[] weights)
    {
        var table = new TableLayoutPanel { ColumnCount = weights.Length, RowCount = count, Margin = Padding.Empty,
            Dock = DockStyle.Fill, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink };
        foreach (int weight in weights)
            table.ColumnStyles.Add(weight == 0 ? new ColumnStyle(SizeType.AutoSize) : new ColumnStyle(SizeType.Percent, weight));
        for (int row = 0; row < count; ++row) table.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        return table;
    }

#if STUDIO_TEST
    internal void ShowProtectionFixture(MakeupGuardConnection simulated)
    {
        protection.ShowConnectionFixture(simulated);
    }

#if !STUDIO_PROTECTION_ONLY
    internal void ShowLiveFixture(LiveMakeupConnection simulated)
    {
        live.ShowConnectionFixture(simulated);
    }
#endif

    internal void PickFixture()
    {
        foreach (Slot slot in slots) {
            slot.History.SelectedIndex = slot.Part.Index + 1;
            ApplyPick(slot.Part);
        }
    }

    internal void RenderSetFixture(string images)
    {
        using (var dialog = new MakeupSetDialog(sets, face.Draft.Model)) {
            dialog.Show(FindForm());
            dialog.UseAllFixture();
            dialog.Refresh();
            Application.DoEvents();
            using (var bitmap = new Bitmap(dialog.Width, dialog.Height)) {
                dialog.DrawToBitmap(bitmap, new Rectangle(Point.Empty, bitmap.Size));
                bitmap.Save(System.IO.Path.Combine(images, "makeup-sets.png"), System.Drawing.Imaging.ImageFormat.Png);
            }
            MakeupHistorySet selected = dialog.SelectedSet;
            face.ChangeMakeupSet(selected);
            if (face.Draft.Model != "8050969BEB47098F" || MakeupPart.All.Any(part => face.Draft.MakeupFor(part).Kit != selected.For(part).Kit))
                throw new InvalidOperationException("Importing the capture set did not replace just the three makeup choices.");
        }
    }
#endif

    private sealed class HistoryItem
    {
        internal readonly MakeupHistoryOption Option;
        internal readonly string ShortName;
        private readonly Person source;

        internal HistoryItem(Person person, MakeupPart part)
        {
            source = person;
            Option = MakeupHistoryOption.FromPerson(source, part);
            ShortName = source.Id + "  ·  " + source.Captured.ToLocalTime().ToString("HH:mm:ss", CultureInfo.InvariantCulture);
        }

        public override string ToString()
        {
            return source.Id + "  ·  " + source.Captured.ToLocalTime().ToString("MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
        }
    }

    private sealed class Slot
    {
        internal readonly MakeupPart Part;
        internal readonly Label Current = Caption("");
        internal readonly ComboBox History = new ComboBox { Anchor = AnchorStyles.Left | AnchorStyles.Right, Width = 1,
            DropDownStyle = ComboBoxStyle.DropDownList, Margin = Padding.Empty };
        internal readonly Button Follow = ActionButton("跟随预设");
        internal readonly Button Restore = ActionButton("恢复导入");

        internal Slot(MakeupPart part)
        {
            Part = part;
            Current.ForeColor = StudioTheme.Ink;
            Follow.Margin = Restore.Margin = StudioTheme.Pad(8, 7, 0, 2);
            History.Margin = StudioTheme.Pad(0, 5, 0, 0);
            History.AccessibleName = part.Label + "采集历史";
            Follow.AccessibleName = part.Label + "跟随预设";
            Restore.AccessibleName = "恢复导入时的" + part.Label;
        }
    }
}
