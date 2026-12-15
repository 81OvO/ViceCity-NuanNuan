using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Windows.Forms;

internal sealed class MakeupSetDialog : NuanNuanWindow
{
    private readonly List<MakeupHistorySet> choices;
    private readonly string model;
    private readonly ComboBox filter = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList,
        Margin = Padding.Empty, Anchor = AnchorStyles.Right, Width = StudioTheme.Px(144), AccessibleName = "组合来源筛选" };
    private readonly DataGridView grid = new DataGridView {
        Dock = DockStyle.Fill, ReadOnly = true, AllowUserToAddRows = false, AllowUserToDeleteRows = false,
        RowHeadersVisible = false, MultiSelect = false, SelectionMode = DataGridViewSelectionMode.FullRowSelect,
        AllowUserToResizeRows = false, BorderStyle = BorderStyle.None, EnableHeadersVisualStyles = false,
        CellBorderStyle = DataGridViewCellBorderStyle.SingleHorizontal, GridColor = StudioTheme.Line,
        ColumnHeadersBorderStyle = DataGridViewHeaderBorderStyle.None, Margin = Padding.Empty,
        ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing,
        BackgroundColor = Color.White, AccessibleName = "NPC 采集组合"
    };
    private readonly Label count = MakeupPage.Caption("");
    private readonly Label detail = MakeupPage.Caption("");
    private readonly Button use = MakeupPage.ActionButton("带入组合");
    private readonly ToolTip tips = new ToolTip();

    internal MakeupSetDialog(List<MakeupHistorySet> choices, string model)
    {
        this.choices = choices;
        this.model = "0x" + model;
        Text = "采集妆容组合（实验）";
        AutoScaleMode = AutoScaleMode.None;
        Font = new Font("Microsoft YaHei UI", 9F);
        StartPosition = FormStartPosition.CenterParent;
        BackColor = Color.White;
        Size area = Screen.FromPoint(Cursor.Position).WorkingArea.Size;
        ClientSize = new Size(StudioTheme.Px(730), StudioTheme.Px(444));
        Size = new Size(Math.Min(Width, area.Width), Math.Min(Height, area.Height));
        MinimumSize = new Size(Math.Min(StudioTheme.Px(586), area.Width), Math.Min(StudioTheme.Px(345), area.Height));
        ShowInTaskbar = false;
        var layout = new TableLayoutPanel { ColumnCount = 1, RowCount = 4, Dock = DockStyle.Fill, Padding = StudioTheme.Pad(16) };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        var header = MakeupPage.Rows(1, 0, 100, 0);
        header.Controls.Add(MakeupPage.Heading("采集组合"), 0, 0);
        header.Controls.Add(count, 1, 0);
        filter.Items.AddRange(new object[] { "当前模型", "所有 NPC 来源" });
        header.Controls.Add(filter, 2, 0);
        tips.SetToolTip(filter, "当前模型  " + this.model);
        layout.Controls.Add(header, 0, 0);
        var hint = MakeupPage.Caption("带入同一条记录的妆容，保留当前脸模。缺少的部位跟随预设。");
        hint.Margin = StudioTheme.Pad(0, 8, 0, 12);
        layout.Controls.Add(hint, 0, 1);

        grid.ColumnHeadersHeight = StudioTheme.Px(31);
        grid.RowTemplate.Height = StudioTheme.Px(32);
        grid.ColumnHeadersDefaultCellStyle.BackColor = StudioTheme.Canvas;
        grid.ColumnHeadersDefaultCellStyle.ForeColor = StudioTheme.Muted;
        grid.ColumnHeadersDefaultCellStyle.SelectionBackColor = StudioTheme.Canvas;
        grid.ColumnHeadersDefaultCellStyle.SelectionForeColor = StudioTheme.Muted;
        grid.ColumnHeadersDefaultCellStyle.WrapMode = DataGridViewTriState.False;
        grid.ColumnHeadersDefaultCellStyle.Padding = StudioTheme.Pad(5, 0, 0, 0);
        grid.DefaultCellStyle.Padding = StudioTheme.Pad(5, 0, 0, 0);
        grid.DefaultCellStyle.ForeColor = StudioTheme.Ink;
        grid.DefaultCellStyle.SelectionBackColor = StudioTheme.Tint;
        grid.DefaultCellStyle.SelectionForeColor = StudioTheme.Accent;
        string[] labels = { "临时编号", "采集时间", "已采集部位", "跟随预设" };
        int[] widths = { 24, 30, 29, 17 };
        for (int i = 0; i < labels.Length; ++i) {
            grid.Columns.Add(new DataGridViewTextBoxColumn { HeaderText = labels[i],
                FillWeight = widths[i], AutoSizeMode = DataGridViewAutoSizeColumnMode.Fill,
                SortMode = DataGridViewColumnSortMode.NotSortable });
        }
        layout.Controls.Add(grid, 0, 2);
        var actions = MakeupPage.Rows(1, 100, 0, 0);
        actions.Margin = StudioTheme.Pad(0, 12, 0, 0);
        var cancel = MakeupPage.ActionButton("取消");
        cancel.DialogResult = DialogResult.Cancel;
        use.Tag = "primary";
        actions.Controls.Add(detail, 0, 0);
        actions.Controls.Add(cancel, 1, 0);
        actions.Controls.Add(use, 2, 0);
        layout.Controls.Add(actions, 0, 3);
        Controls.Add(layout);
        StudioTheme.Apply(this);
        filter.SelectedIndexChanged += delegate { RefreshRows(); };
        grid.SelectionChanged += delegate { UpdateSelection(); };
        grid.CellDoubleClick += delegate(object sender, DataGridViewCellEventArgs args) { if (args.RowIndex >= 0) use.PerformClick(); };
        use.Click += delegate { if (SelectedSet != null) DialogResult = DialogResult.OK; };
        AcceptButton = use;
        CancelButton = cancel;
        filter.SelectedIndex = 0;
    }

    internal MakeupHistorySet SelectedSet {
        get { return grid.SelectedRows.Count == 1 ? (MakeupHistorySet)grid.SelectedRows[0].Tag : null; }
    }

    private void RefreshRows()
    {
        bool currentOnly = filter.SelectedIndex == 0;
        grid.SuspendLayout();
        try {
            grid.Rows.Clear();
            foreach (MakeupHistorySet choice in choices.Where(item => !currentOnly || item.Source.Key == model)) {
                Person source = choice.Source;
                string captured = source.Captured.ToLocalTime().ToString("MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
                string parts = String.Join("、", MakeupPart.All.Where(part => !choice.For(part).FollowsPreset).Select(part => part.Label));
                var missing = MakeupPart.All.FirstOrDefault(part => choice.For(part).FollowsPreset);
                int row = grid.Rows.Add(source.Id, captured, parts, missing == null ? "—" : missing.Label);
                grid.Rows[row].Tag = choice;
                foreach (DataGridViewCell cell in grid.Rows[row].Cells) cell.ToolTipText = Details(choice);
            }
        } finally { grid.ResumeLayout(); }
        count.Text = grid.Rows.Count + " 套";
        if (grid.Rows.Count != 0) grid.Rows[0].Selected = true;
        UpdateSelection();
    }

    private static string Details(MakeupHistorySet set)
    {
        return "模型  " + set.Source.Key + "\r\n预设  " + set.Source.Outfit + "\r\n" + set.Description();
    }

    private void UpdateSelection()
    {
        MakeupHistorySet selected = SelectedSet;
        use.Enabled = selected != null;
        if (selected != null) {
            detail.Text = selected.Source.Id + "  ·  " + selected.Source.Captured.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture);
        } else {
            detail.Text = filter.SelectedIndex == 0 ? "当前模型没有可用组合。可切换到所有 NPC 来源。" : "采集历史中暂无含两项以上已验证妆容的组合。";
        }
        tips.SetToolTip(detail, selected == null ? "" : Details(selected));
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) tips.Dispose();
        base.Dispose(disposing);
    }

#if STUDIO_TEST
    internal void UseAllFixture()
    {
        if (filter.SelectedIndex != 0 || grid.Rows.Count != 0 || !detail.Text.Contains("当前模型没有可用组合"))
            throw new InvalidOperationException("Expected an explicit empty result for the 038 model.");
        filter.SelectedIndex = 1;
        if (grid.Rows.Count < 2 || SelectedSet == null) throw new InvalidOperationException("No fallback makeup sets from other NPCs.");
    }
#endif
}
