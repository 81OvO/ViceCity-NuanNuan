using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;
using NuanNuanShape;

internal static class StudioProgram
{
    [STAThread]
    private static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        string directory = AppDomain.CurrentDomain.BaseDirectory;
        string root = Path.GetFullPath(Path.Combine(directory, ".."));
        Application.Run(new StudioWindow(root, directory, Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)));
    }
}

internal sealed class PageSelector : RadioButton
{
    private bool hover;
    internal PageSelector(string caption)
    {
        Text = caption;
        Appearance = Appearance.Button;
        AccessibleRole = AccessibleRole.PageTab;

        Margin = Padding.Empty;
        Cursor = Cursors.Hand;
        SetStyle(ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
    }

    protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); hover = true; Invalidate(); }
    protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); hover = false; Invalidate(); }
    protected override void OnPaint(PaintEventArgs e)
    {
        ((SunsetHeader)Parent).PaintTab(e.Graphics, this, hover);
        if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics,
            Rectangle.Inflate(ClientRectangle, -StudioTheme.Px(4), -StudioTheme.Px(5)));
    }
}

internal sealed class StudioWindow : NuanNuanWindow
{
    private const int PageCount = 5;
    private const int PalettePageIndex = 4;
    private readonly SunsetHeader header = new SunsetHeader();
    private readonly Panel body = new Panel { Dock = DockStyle.Fill, TabIndex = 1 };
    private readonly PageSelector[] buttons = new PageSelector[PageCount];
    private readonly Panel[] pages = new Panel[PageCount];
    private int current = -1;
    private readonly FacePage face;
    private readonly MainWindow reader;
    private readonly MakeupPage makeup;
    private readonly PalettePage palette;

    internal StudioWindow(string root, string directory, string localAppData,
        Func<PaletteAction, string, string, PaletteState> paletteFixture = null)
    {
        Text = NuanNuanWindow.Title;
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.None;
        Font = new Font("Microsoft YaHei UI", 9F);
        ForeColor = StudioTheme.Ink;
        BackColor = StudioTheme.Canvas;
        Size area = Screen.FromPoint(Cursor.Position).WorkingArea.Size;
        ClientSize = new Size(StudioTheme.Px(960), StudioTheme.Px(650));
        Size = new Size(Math.Min(Width, area.Width), Math.Min(Height, area.Height));
        MinimumSize = new Size(Math.Min(StudioTheme.Px(645), area.Width), Math.Min(StudioTheme.Px(436), area.Height));
        Controls.Add(body);
        Controls.Add(header);

        string profile = Path.Combine(localAppData, "NuanNuanIndependent");
        face = new FacePage(directory, new FaceTemplateStore(Path.Combine(profile, "face-templates.json")));
        string readerDirectory = Path.Combine(root, "NuanNuanNpcReader");
        makeup = new MakeupPage(Path.Combine(readerDirectory, "history.jsonl"), face, root,
            Path.Combine(profile, "妆容收藏"));
        reader = new MainWindow(readerDirectory, ImportSelection, delegate(NpcLook look) {
            SelectPage(2);
            makeup.AcceptLook(look);
        });
        var shape = new MainForm(new ShapeStore(Path.Combine(root, "mods", ShapeProtocol.FileName)),
            new PresetStore(Path.Combine(profile, "presets-v2.txt")), root);
        palette = new PalettePage(directory, paletteFixture);
        AddPage(0, "ID 抓取", reader);
        AddPage(1, "换脸与回退", face);
        AddPage(2, "妆容调整", makeup);
        AddPage(3, "体型调整", shape);
        AddPage(PalettePageIndex, "肤色调整", palette);
        StudioTheme.Apply(this);
        SelectPage(1);
        FormClosing += delegate(object sender, FormClosingEventArgs args) {
            if (args.CloseReason != CloseReason.UserClosing) return;
            if (face.Busy) SelectPage(1);
            else if (!makeup.CanClose()) SelectPage(2);
            else if (palette.Busy) SelectPage(PalettePageIndex);
            else return;
            args.Cancel = true;
        };
        Activated += delegate {
            if (current == PalettePageIndex) palette.RefreshState();
            else if (current == 2) makeup.RefreshProtection();
        };
    }

    private void AddPage(int index, string name, Control content)
    {
        var button = buttons[index] = new PageSelector(name) { TabIndex = index, Font = new Font(Font, FontStyle.Bold) };
        button.CheckedChanged += delegate { if (button.Checked) SelectPage(index); };
        header.Controls.Add(button);
        var page = pages[index] = new Panel { BackColor = StudioTheme.Canvas, Dock = DockStyle.Fill, Visible = false,
            AutoScroll = true, AutoScrollMinSize = new Size(StudioTheme.Px(760), content is Form ? StudioTheme.Px(480) : 0),
            AccessibleName = name };
        var form = content as Form;
        if (form != null) {
            form.TopLevel = false;
            form.FormBorderStyle = FormBorderStyle.None;
            form.MinimumSize = Size.Empty;
        }
        content.Dock = DockStyle.Fill;
        page.Controls.Add(content);
        body.Controls.Add(page);
        if (form != null) form.Show();
    }

    private void SelectPage(int index)
    {
        if (index == current) return;
        if (current >= 0) pages[current].Visible = false;
        current = index;
        buttons[index].Checked = true;
        pages[index].Visible = true;
        reader.SetPageVisible(index == 0);
        makeup.SetPageVisible(index == 2);
        if (index == PalettePageIndex) palette.RefreshState();
    }

    protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
    {
        if (keyData == (Keys.Control | Keys.Tab) || keyData == (Keys.Control | Keys.Shift | Keys.Tab)) {
            int step = (keyData & Keys.Shift) != 0 ? -1 : 1;
            SelectPage((current + buttons.Length + step) % buttons.Length);
            buttons[current].Focus();
            return true;
        }
        return base.ProcessCmdKey(ref msg, keyData);
    }

    private void ImportSelection(Person selected)
    {
        face.LoadSelection(selected);
        SelectPage(1);
    }

#if STUDIO_TEST
    internal void RenderFixture(string images, Func<MakeupGuardConnection> protectionFixture,
        Func<LiveMakeupConnection> liveFixture, Action<int, ulong> showLiveState)
    {
        Show();
        if (current != 1) throw new InvalidOperationException("The independent edition must start on the face page.");
        SaveImage(images, 1, "face-empty.png");
        SelectPage(0);
        Message key = new Message();
        ProcessCmdKey(ref key, Keys.Control | Keys.Shift | Keys.Tab);
        if (current != PalettePageIndex) throw new InvalidOperationException("Reverse navigation did not wrap.");
        ProcessCmdKey(ref key, Keys.Control | Keys.Tab);
        if (current != 0) throw new InvalidOperationException("Forward navigation did not wrap.");
        reader.SelectNearbyFixture(1);
        reader.GrabNearbyFixture();
        if (current != 2 || face.Draft != null) throw new InvalidOperationException("Look navigation changed face");
        SelectPage(0);
        reader.SelectNearbyFixture(0);
        SaveImage(images, 0, "npc-look-id.png");
        reader.GrabNearbyFixture();
        if (current != 2 || face.Draft != null) throw new InvalidOperationException("Second look navigation failed");
        makeup.ShowLiveFixture(liveFixture());
        SaveImage(images, 2, "npc-look-selected.png");
        showLiveState(10, 0UL);
        SaveImage(images, 2, "makeup-preselect.png");
        showLiveState(10, 202UL);
        SaveImage(images, 2, "makeup-paused.png");
        showLiveState(0, 202UL);
        SelectPage(0);
        reader.ChooseHistoryFixture("0xA91C77914AB32D95");
        SaveImage(images, 0, "id-reader.png");
        reader.UseHistoryFixture();
        if (current != 1 || !face.ShowsFixture("A91C77914AB32D95", false))
            throw new InvalidOperationException("History selection did not load the stylist capture.");
        SaveImage(images, 1, "face-import.png");
        face.ChooseTemplateFixture(3);
        if (!face.ShowsFixture("60C2ED33168CA0AB", true))
            throw new InvalidOperationException("Pricilla template did not load.");
        SaveImage(images, 1, "face-pricilla.png");
        face.ChooseTemplateFixture();
        if (!face.ShowsFixture("8050969BEB47098F", true))
            throw new InvalidOperationException("Choosing a template did not replace the current draft.");
        SaveImage(images, 1, "face-template.png");
        face.ToggleDetailsFixture(true);
        SaveImage(images, 1, "face-details.png");
        face.ToggleDetailsFixture(false);
        SelectPage(2);
        makeup.PickFixture();
        if (face.Draft.Model != "8050969BEB47098F" || !face.Draft.MakeupFor(MakeupPart.All[1]).HasDonor)
            throw new InvalidOperationException("Picking makeup did not preserve the current face with the selected history donor.");
        SaveImage(images, 2, "makeup.png");
        makeup.ShowProtectionFixture(protectionFixture());
        SaveImage(images, 2, "makeup-protection-fixture.png");
        makeup.RenderSetFixture(images);
        face.ChooseTemplateFixture();
        if (MakeupPart.All.Any(part => !face.Draft.MakeupFor(part).FollowsPreset))
            throw new InvalidOperationException("Loading a template retained makeup from the previous draft.");
        SaveImage(images, 3, "shape.png");
        makeup.CheckProtectionStoppedFixture();
        SelectPage(PalettePageIndex);
        palette.WaitFixture();
        SaveImage(images, PalettePageIndex, "skin-palette.png");
        palette.TestSelectionFixture();
        ClientSize = new Size(StudioTheme.Px(760), StudioTheme.Px(528));
        for (int i = 0; i < pages.Length; i++) {
            buttons[i].PerformClick();
            if (current != i) throw new InvalidOperationException("Page click failed.");
            SaveImage(images, i, "compact-" + i + ".png");
        }
        Size = MinimumSize;
        SaveImage(images, 0, "minimum-id.png");
        for (int i = 0; i < pages.Length; i++) {
            SelectPage(i);
            Application.DoEvents();
            if (pages[i].Controls[0].Width < StudioTheme.Px(760) || !pages[i].HorizontalScroll.Visible)
                throw new InvalidOperationException("Small viewport did not retain the scrollable page width: " + i);
        }
        SelectPage(PalettePageIndex);
        palette.ScrollToActionsFixture();
    }

    private void SaveImage(string directory, int index, string fileName)
    {
        SelectPage(index);
        Refresh();
        Application.DoEvents();
        if (Text != NuanNuanWindow.Title || header.Controls.OfType<NuanNuanMark>().Single().Text != NuanNuanWindow.Brand)
            throw new InvalidOperationException("Brand and navigation title do not match.");
        foreach (Control item in header.Controls) {
            int width = TextRenderer.MeasureText(item.Text, item.Font, Size.Empty,
                TextFormatFlags.NoPadding | TextFormatFlags.SingleLine).Width;
            if (item.Width < width || !header.ClientRectangle.Contains(item.Bounds) ||
                header.Controls.Cast<Control>().Any(other => item != other && item.Bounds.IntersectsWith(other.Bounds)))
                throw new InvalidOperationException("Clipped or overlapping navigation: " + item.Text);
        }
        if (!pages[index].Visible || !buttons[index].Checked || pages.Count(p => p.Visible) != 1 || buttons.Count(b => b.Checked) != 1)
            throw new InvalidOperationException("Navigation does not match the visible page.");
        using (var bitmap = new Bitmap(Width, Height)) {
            DrawToBitmap(bitmap, new Rectangle(Point.Empty, bitmap.Size));
            bitmap.Save(Path.Combine(directory, fileName), ImageFormat.Png);
        }
    }
#endif
}

internal sealed class FacePage : UserControl
{
    private readonly string directory;
    private readonly FaceTemplateStore templateStore;
    private readonly TextBox input = new TextBox { Multiline = true, AcceptsReturn = true, WordWrap = false,
        Dock = DockStyle.Fill, ScrollBars = ScrollBars.Both, MaxLength = FaceImport.TextLimit, AccessibleName = "人物采集记录" };
    private readonly TextBox overview = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical,
        Dock = DockStyle.Fill, BackColor = Color.FromArgb(252, 249, 253), AccessibleName = "待应用数据" };
    private readonly Label validation = new Label { AutoSize = true, Dock = DockStyle.Fill };
    private readonly TextBox result = new TextBox { Dock = DockStyle.Fill, BorderStyle = BorderStyle.None,
        ReadOnly = true, Multiline = true, ScrollBars = ScrollBars.Vertical, BackColor = Color.White, AccessibleName = "操作结果" };
    private readonly Button paste = NewButton("从剪贴板粘贴");
    private readonly Button clear = NewButton("清空");
    private readonly Button apply = NewButton("应用换脸");
    private readonly Button undo = NewButton("回退上次应用");
    private readonly ComboBox templates = NewSelector("换脸模板");
    private readonly Button saveTemplate = NewButton("保存为模板");
    private readonly Button deleteTemplate = NewButton("删除模板");
    private const string ShareFilter = "罪城暖暖脸模 (*.txt)|*.txt";
    private readonly Button exportFile = NewButton("导出另存为…");
    private readonly Button importFile = NewButton("导入文件…");
    private readonly Button details = NewButton("编辑与详情");
    private readonly TableLayoutPanel editors = new TableLayoutPanel { Dock = DockStyle.Fill, Visible = false,
        ColumnCount = 2, RowCount = 2, Margin = Padding.Empty };
    private readonly RowStyle editorRow = new RowStyle(SizeType.Absolute, 0);
    private FaceImport face;
    private FaceImport imported;
    private bool loadingTemplate;

    internal bool Busy { get; private set; }
    internal FaceImport Draft { get { return face; } }
    internal FaceImport Imported { get { return imported; } }
    internal string StatusText { get { return result.Text; } }
    internal event EventHandler DraftChanged;
    internal event EventHandler StatusChanged;

    internal FacePage(string directory, FaceTemplateStore templateStore)
    {
        this.directory = directory;
        this.templateStore = templateStore;
        AutoScaleMode = AutoScaleMode.None;
        BackColor = StudioTheme.Canvas;
        var viewport = new Panel { Dock = DockStyle.Fill, AutoScroll = true };
        var layout = new TableLayoutPanel { ColumnCount = 1, RowCount = 3, Dock = DockStyle.Top,
            AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = StudioTheme.Pad(16) };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        for (int i = 0; i < 3; i++) layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        viewport.Controls.Add(layout);
        Controls.Add(viewport);

        apply.Tag = "primary";
        var choice = Card(4);
        choice.Controls.Add(Heading("换脸模板", "038、短发造型师和 Pricilla 共用 Studio。退出游戏后应用或回退，再启动游戏。"), 0, 0);
        choice.Controls.Add(Bar(templates, apply, undo, saveTemplate, deleteTemplate), 0, 1);
        validation.Margin = StudioTheme.Pad(0, 12, 0, 0);
        validation.TextAlign = ContentAlignment.MiddleLeft;
        choice.Controls.Add(validation, 0, 2);
        choice.Controls.Add(Bar(Heading("脸模分享", "可导入旧版分享。独立版单独保存模板、体型预设和妆容收藏。"),
            exportFile, importFile), 0, 3);
        layout.Controls.Add(choice, 0, 0);

        var record = Card(2);
        var recordBar = Bar(Heading("采集记录", "可粘贴完整记录、JSON 或字段清单。"), paste, clear, details);
        recordBar.Margin = Padding.Empty;
        record.Controls.Add(recordBar, 0, 0);
        record.RowStyles[1] = editorRow;
        editors.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 52));
        editors.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 48));
        editors.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        editors.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        editors.Controls.Add(Caption("原始记录 · 可编辑"), 0, 0);
        editors.Controls.Add(Caption("待应用数据 · 只读"), 1, 0);
        input.Margin = StudioTheme.Pad(0, 0, 12, 0);
        overview.Margin = Padding.Empty;
        input.BorderStyle = overview.BorderStyle = BorderStyle.FixedSingle;
        editors.Controls.Add(input, 0, 1);
        editors.Controls.Add(overview, 1, 1);
        record.Controls.Add(editors, 0, 1);
        layout.Controls.Add(record, 0, 1);
        details.Click += delegate {
            bool expand = !editors.Visible;
            editorRow.Height = expand ? StudioTheme.Px(215) : 0;
            editors.Visible = expand;
            details.Text = expand ? "收起详情" : "编辑与详情";
            if (expand) input.Focus();
        };

        var feedback = Card(2);
        feedback.Margin = Padding.Empty;
        feedback.Controls.Add(Heading("操作结果", "仅限离线剧情。抓妆与游戏内试妆不会修改当前脸模草稿。"), 0, 0);
        feedback.RowStyles[1] = new RowStyle(SizeType.Absolute, StudioTheme.Px(66));
        result.ForeColor = StudioTheme.Muted;
        result.ScrollBars = ScrollBars.None;
        result.Visible = false;
        string emptyDraft = "选择模板，或从「ID 抓取」的采集历史带入人物。";
        var placeholder = new Label { Text = emptyDraft, AutoSize = true,
            ForeColor = StudioTheme.Muted, Margin = StudioTheme.Pad(0, 8, 0, 0) };
        var messages = new Panel { Dock = DockStyle.Fill, Padding = StudioTheme.Pad(0, 8, 0, 0), Margin = Padding.Empty };
        placeholder.Dock = DockStyle.Fill;
        messages.Controls.Add(placeholder);
        messages.Controls.Add(result);
        feedback.Controls.Add(messages, 0, 1);
        layout.Controls.Add(feedback, 0, 2);
        viewport.SizeChanged += delegate {
            bool roomy = viewport.Height >= StudioTheme.Px(560);
            layout.SuspendLayout();
            foreach (Control card in layout.Controls)
                card.Padding = StudioTheme.Pad(18, roomy ? 22 : 16, 18, roomy ? 22 : 16);
            layout.ResumeLayout(true);
        };
        DraftChanged += delegate {
            placeholder.Text = face == null ? emptyDraft : "记录已就绪，可以保存模板或调整妆容。";
        };
        result.TextChanged += delegate {
            result.Visible = result.TextLength != 0;
            placeholder.Visible = result.TextLength == 0;
            result.ScrollBars = result.GetPreferredSize(new Size(StudioTheme.Px(640), 0)).Height > StudioTheme.Px(58) ?
                ScrollBars.Vertical : ScrollBars.None;
            EventHandler handler = StatusChanged;
            if (handler != null) handler(this, EventArgs.Empty);
        };
        input.TextChanged += delegate {
            if (!loadingTemplate) {
                templates.SelectedIndex = 0;
                result.Clear();
            }
            ValidateInput();
        };
        paste.Click += delegate { PasteClipboard(); };
        clear.Click += delegate {
            input.Clear();
            result.Clear();
            if (editors.Visible) input.Focus();
        };
        apply.Click += async delegate { await ApplyDraft(); };
        undo.Click += async delegate { await Run("Undo"); };
        templates.SelectedIndexChanged += delegate { UpdateButtons(); };
        templates.DropDown += delegate {
            var selected = templates.SelectedItem as FaceTemplate;
            RefreshTemplates(selected == null ? null : selected.Name, selected != null && selected.BuiltIn);
        };
        templates.SelectionChangeCommitted += delegate { LoadTemplate(); };
        saveTemplate.Click += delegate { SaveTemplate(); };
        deleteTemplate.Click += delegate { DeleteTemplate(); };
        exportFile.Click += delegate {
            using (var dialog = new SaveFileDialog { Title = "导出脸模另存为", Filter = ShareFilter,
                    DefaultExt = "txt", AddExtension = true, FileName = "罪城暖暖-脸模.txt",
                    OverwritePrompt = true, RestoreDirectory = true }) {
                if (dialog.ShowDialog(FindForm()) == DialogResult.OK)
                    ExportFile(dialog.FileName, File.Exists(dialog.FileName));
            }
        };
        importFile.Click += delegate {
            using (var dialog = new OpenFileDialog { Title = "导入分享的脸模", Filter = ShareFilter,
                    CheckFileExists = true, Multiselect = false, RestoreDirectory = true }) {
                if (dialog.ShowDialog(FindForm()) == DialogResult.OK) ImportFile(dialog.FileName);
            }
        };
        RefreshTemplates(null);
        ValidateInput();
    }

    private static Button NewButton(string text)
    {
        return new Button { Text = text, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Anchor = AnchorStyles.Left,
            Padding = StudioTheme.Pad(10, 3, 10, 3), Margin = StudioTheme.Pad(8, 0, 0, 0) };
    }

    private static ComboBox NewSelector(string label)
    {
        return new ComboBox { AccessibleName = label, DropDownStyle = ComboBoxStyle.DropDownList, Anchor = AnchorStyles.Left,
            Width = StudioTheme.Px(246), DropDownWidth = StudioTheme.Px(405), Margin = Padding.Empty };
    }

    private static TableLayoutPanel Card(int rows)
    {
        var panel = new TableLayoutPanel { ColumnCount = 1, RowCount = rows, Dock = DockStyle.Fill, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, Margin = StudioTheme.Pad(0, 0, 0, 12),
            Padding = StudioTheme.Pad(18, 16, 18, 16), BackColor = Color.White };
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        for (int i = 0; i < rows; i++) panel.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        return panel;
    }

    private static Label Caption(string text)
    {
        return new Label { Text = text, AutoSize = true, Margin = StudioTheme.Pad(0, 14, 0, 6), ForeColor = StudioTheme.Muted };
    }

    private TableLayoutPanel Heading(string text, string note)
    {
        var title = new Label { Text = text, AutoSize = true, Anchor = AnchorStyles.Left,
            Font = new Font("Microsoft YaHei UI", 10.5F, FontStyle.Bold), Margin = StudioTheme.Pad(0, 0, 14, 0) };
        var hint = new Label { Text = note, AutoSize = true, ForeColor = StudioTheme.Muted,
            Anchor = AnchorStyles.Left, Margin = Padding.Empty };
        var row = Bar(title, hint);
        row.Margin = Padding.Empty;
        return row;
    }

    private static TableLayoutPanel Bar(params Control[] items)
    {
        var row = new TableLayoutPanel { RowCount = 1, ColumnCount = items.Length, Dock = DockStyle.Fill, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, Margin = StudioTheme.Pad(0, 12, 0, 0) };
        for (int i = 0; i < items.Length; i++) {
            bool grow = (i == 0 && items[i] is TableLayoutPanel) || (i == 1 && items[i] is Label);
            row.ColumnStyles.Add(grow ? new ColumnStyle(SizeType.Percent, 100) : new ColumnStyle(SizeType.AutoSize));
            row.Controls.Add(items[i], i, 0);
        }
        return row;
    }
    internal void LoadSelection(Person selected)
    {
        if (Busy) return;
        try {
            string config = FaceImport.FromPerson(selected).Config();
            templates.SelectedIndex = 0;
            FillInput(config);
            result.Text = "已带入 " + selected.Id + " 的本次采集数据。";
        } catch (FormatException error) {
            result.Text = "带入失败，草稿未变。" + error.Message;
        }
    }

    private void FillInput(string data)
    {
        string normalized = data.Replace("\n", "\r\n");
        if (input.Text == normalized) ValidateInput();
        else input.Text = normalized;
        input.Select(0, 0);
    }

    private void LoadTemplate()
    {
        var selected = templates.SelectedItem as FaceTemplate;
        if (selected == null) return;
        loadingTemplate = true;
        try { FillInput(selected.Config); }
        finally { loadingTemplate = false; }
        result.Text = "已载入“" + selected.Name + "”模板。";
    }

#if STUDIO_TEST
    internal void ToggleDetailsFixture(bool expand)
    {
        if (editors.Visible == expand) throw new InvalidOperationException("Unexpected initial details state.");
        string previous = Draft.Config();
        details.PerformClick();
        if (editors.Visible != expand || previous != Draft.Config() || (expand && (input.ReadOnly || !overview.ReadOnly ||
            input.Height < StudioTheme.Px(100) || !overview.Text.Contains(Draft.Model))))
            throw new InvalidOperationException("Expanding details changed the draft or hid the editors.");
    }

    internal bool ShowsFixture(string model, bool fromTemplate)
    {
        return (templates.SelectedItem is FaceTemplate) == fromTemplate && face != null && face.Config().StartsWith("model=" + model + "\n");
    }

    internal void ChooseTemplateFixture(int index = 1)
    {
        templates.SelectedIndex = index;
        LoadTemplate();
    }
#endif

    internal bool ExportFile(string path, bool overwrite)
    {
        if (Busy || face == null) return false;
        return Share("导出", delegate {
            FaceShareFile.Write(path, face, overwrite);
            result.Text = "已导出当前脸模和妆容。把这个 .txt 文件发给对方，在换脸页点“导入文件…”即可载入。";
        });
    }

    internal bool ImportFile(string path)
    {
        if (Busy) return false;
        return Share("导入", delegate {
            string config = FaceShareFile.Read(path).Config();
            templates.SelectedIndex = 0;
            FillInput(config);
            result.Text = "脸模已载入草稿，尚未应用。可点“保存为模板”加入个人模板。";
        });
    }

    private bool Share(string action, Action transfer)
    {
        try {
            transfer();
            return true;
        } catch (InvalidDataException error) { result.Text = action + "失败。" + error.Message; }
          catch (FormatException error) { result.Text = action + "失败。" + error.Message; }
          catch (IOException error) { result.Text = action + "失败。" + error.Message; }
          catch (UnauthorizedAccessException) { result.Text = action + "失败。没有文件访问权限，请换个位置。"; }
          catch (ArgumentException) { result.Text = action + "失败。文件路径无效。"; }
          catch (NotSupportedException) { result.Text = action + "失败。文件路径不受支持。"; }
        return false;
    }

    internal void SaveTemplate()
    {
        if (face == null) return;
        using (var dialog = new TemplateNameDialog()) {
            if (dialog.ShowDialog(FindForm()) != DialogResult.OK) return;
            try {
                templateStore.Add(dialog.TemplateName, face);
                RefreshTemplates(dialog.TemplateName);
                result.Text = "已保存“" + dialog.TemplateName + "”模板。";
            } catch (InvalidDataException error) { result.Text = error.Message; }
              catch (IOException error) { result.Text = "模板保存失败。" + error.Message; }
              catch (UnauthorizedAccessException error) { result.Text = "模板保存失败。" + error.Message; }
        }
    }

    private void DeleteTemplate()
    {
        var selected = templates.SelectedItem as FaceTemplate;
        if (selected == null || selected.BuiltIn) return;
        if (MessageBox.Show(FindForm(), "删除个人模板“" + selected.Name + "”？", "删除模板", MessageBoxButtons.YesNo,
                MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        try {
            templateStore.Remove(selected.Name);
            RefreshTemplates(null);
            result.Text = "已删除“" + selected.Name + "”模板。";
        } catch (InvalidDataException error) { result.Text = error.Message; }
          catch (IOException error) { result.Text = "模板删除失败。" + error.Message; }
          catch (UnauthorizedAccessException error) { result.Text = "模板删除失败。" + error.Message; }
    }

    private void RefreshTemplates(string select, bool builtin = false)
    {
        FaceTemplate[] available = BuiltInFaceTemplates.All;
        try { available = available.Concat(templateStore.Read().OrderBy(item => item.Name, StringComparer.CurrentCultureIgnoreCase)).ToArray(); }
        catch (InvalidDataException error) { result.Text = error.Message; }
        catch (IOException error) { result.Text = "模板读取失败。" + error.Message; }
        catch (UnauthorizedAccessException error) { result.Text = "模板读取失败。" + error.Message; }
        templates.BeginUpdate();
        templates.Items.Clear();
        templates.Items.Add("选择模板…");
        templates.Items.AddRange(available);
        templates.SelectedIndex = 1 + Array.FindIndex(available, item => item.BuiltIn == builtin &&
            String.Equals(item.Name, select, StringComparison.OrdinalIgnoreCase));
        templates.EndUpdate();
    }

    private void PasteClipboard()
    {
        try {
            PasteRecord(Clipboard.GetText());
        } catch (System.Runtime.InteropServices.ExternalException) {
            result.Text = "剪贴板暂不可用，请重试。";
        }
    }

    internal void PasteRecord(string text)
    {
        if (Busy) return;
        try {
            if (text != null && text.Length <= FaceImport.TextLimit &&
                System.Text.RegularExpressions.Regex.IsMatch(text.Trim(), @"^(?:0[xX])?[0-9a-fA-F]{16}$"))
                throw new FormatException("只有模型 ID 无法换脸。请在「ID 抓取」中复制采集记录或直接带入换脸。");
            FaceImport.Parse(text);
        } catch (FormatException error) {
            result.Text = "粘贴失败，草稿未变。" + error.Message;
            return;
        }
        templates.SelectedIndex = 0;
        if (input.Text == text) ValidateInput();
        else input.Text = text;
        result.Text = "已粘贴到草稿，尚未应用。";
    }

    private void ValidateInput()
    {
        face = imported = null;
        try {
            face = imported = FaceImport.Parse(input.Text);
        } catch (FormatException error) {
            validation.ForeColor = String.IsNullOrWhiteSpace(input.Text) ? StudioTheme.Muted : Color.FromArgb(154, 46, 39);
            validation.Text = String.IsNullOrWhiteSpace(input.Text) ? "请选择模板或带入采集记录。" : error.Message;
        }
        ShowDraft();
    }

    internal void ChangeMakeup(MakeupPart part, MakeupChoice choice)
    {
        if (Busy || face == null) return;
        try {
            SetMakeupDraft(face.WithMakeup(part, choice), "已更新待应用的" + part.Label + "。");
        } catch (FormatException error) { result.Text = error.Message; }
    }

    internal void ChangeMakeupSet(MakeupHistorySet set)
    {
        if (Busy || face == null) return;
        try {
            SetMakeupDraft(face.WithMakeupSet(set), "已带入 " + set.Source.Id + " 的采集妆容组合。");
        } catch (FormatException error) { result.Text = error.Message; }
    }

    private void SetMakeupDraft(FaceImport draft, string message)
    {
        face = draft;
        templates.SelectedIndex = 0;
        ShowDraft();
        result.Text = message;
    }

    private void ShowDraft()
    {
        overview.Text = face == null ? "" : face.Overview();
        if (face != null) {
            validation.ForeColor = StudioTheme.Accent;
            validation.Text = "必填项校验通过，可应用。" + (face.MissingOptionalCount == 0 ? "" : "未提供 " + face.MissingOptionalCount + " 项可选数据。");
        }
        UpdateButtons();
        EventHandler handler = DraftChanged;
        if (handler != null) handler(this, EventArgs.Empty);
    }

    private void UpdateButtons()
    {
        var selected = templates.SelectedItem as FaceTemplate;
        importFile.Enabled = paste.Enabled = clear.Enabled = undo.Enabled = templates.Enabled = !Busy;
        exportFile.Enabled = apply.Enabled = saveTemplate.Enabled = !Busy && face != null;
        deleteTemplate.Enabled = !Busy && selected != null && !selected.BuiltIn;
    }

    internal Task ApplyDraft() { return Run("Apply"); }

    private async Task Run(string action)
    {
        if (Busy) return;
        if (action == "Apply" && face == null) return;
        string payload = action == "Apply" ? Convert.ToBase64String(Encoding.ASCII.GetBytes(face.Config())) : null;
        Busy = true;
        input.ReadOnly = true;
        ShowDraft();
        result.Text = "正在" + (action == "Apply" ? "应用换脸" : "回退") + "，请稍候…";
        try {
            result.Text = await Task.Run(() => StudioCommand.Run(directory, payload));
        } catch (InvalidOperationException error) {
            result.Text = error.Message;
        } catch (Win32Exception error) {
            result.Text = "无法启动应用程序。" + error.Message;
        } catch (IOException error) {
            result.Text = "无法读取应用结果。" + error.Message;
        } finally {
            Busy = false;
            input.ReadOnly = false;
            ShowDraft();
        }
    }
}

internal sealed class TemplateNameDialog : NuanNuanWindow
{
    private readonly TextBox field = new TextBox { Dock = DockStyle.Fill, MaxLength = FaceTemplateStore.NameLimit, AccessibleName = "模板名称" };

    internal TemplateNameDialog()
    {
        Text = "保存换脸模板";
        AutoScaleMode = AutoScaleMode.None;
        Font = new Font("Microsoft YaHei UI", 9F);
        FormBorderStyle = FormBorderStyle.FixedDialog;
        StartPosition = FormStartPosition.CenterParent;
        MaximizeBox = MinimizeBox = ShowInTaskbar = false;
        ClientSize = new Size(StudioTheme.Px(390), StudioTheme.Px(156));
        var layout = new TableLayoutPanel { RowCount = 3, ColumnCount = 1, Dock = DockStyle.Fill, Padding = StudioTheme.Pad(14) };
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        layout.Controls.Add(new Label { Text = "模板名称", AutoSize = true });
        layout.Controls.Add(field);
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft };
        var cancel = new Button { Text = "取消", DialogResult = DialogResult.Cancel, AutoSize = true };
        var save = new Button { Text = "保存", DialogResult = DialogResult.OK, AutoSize = true, Enabled = false };
        field.TextChanged += delegate { save.Enabled = !String.IsNullOrWhiteSpace(TemplateName); };
        buttons.Controls.Add(cancel);
        buttons.Controls.Add(save);
        layout.Controls.Add(buttons);
        Controls.Add(layout);
        AcceptButton = save;
        CancelButton = cancel;
        save.Tag = "primary";
        save.Padding = cancel.Padding = StudioTheme.Pad(12, 3, 12, 3);
        buttons.Padding = StudioTheme.Pad(0, 10, 0, 0);
        StudioTheme.Apply(this);
        ActiveControl = field;
    }

    internal string TemplateName { get { return field.Text.Trim(); } }
}

internal static class StudioCommand
{
    internal static string Run(string directory, string payload)
    {
        string action = payload == null ? "Undo" : "Apply -Data " + payload;
        StudioScriptReply reply = Execute(directory, "Apply.ps1", "-Action " + action, -1);
        string message = (reply.Output + "\r\n" + reply.Error).Trim();
        if (reply.ExitCode != 0) return "操作失败（" + reply.ExitCode + "）。" + (message.Length == 0 ? "" : "\r\n" + message);
        return message.Length == 0 ? "操作已完成。" : message;
    }

    internal static StudioScriptReply Execute(string directory, string filename, string arguments, int timeout)
    {
        string script = Path.Combine(directory, filename);
        if (!File.Exists(script)) throw new InvalidOperationException("工作台缺少同目录的 " + filename + "。");
        string powershell = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System),
            "WindowsPowerShell", "v1.0", "powershell.exe");
        var start = new ProcessStartInfo(powershell,
            "-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + script + "\" " + arguments) {
            WorkingDirectory = directory,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8
        };
        start.EnvironmentVariables.Remove("PSModulePath");
        using (var process = Process.Start(start)) {
            Task<string> stdout = process.StandardOutput.ReadToEndAsync();
            Task<string> stderr = process.StandardError.ReadToEndAsync();
            if (!process.WaitForExit(timeout)) {
                if (!process.HasExited) process.Kill();
                throw new IOException("读取工作台状态超时，请刷新后重试。");
            }
            return new StudioScriptReply(process.ExitCode, stdout.GetAwaiter().GetResult().Trim(), stderr.GetAwaiter().GetResult().Trim());
        }
    }
}

internal sealed class StudioScriptReply
{
    internal readonly int ExitCode;
    internal readonly string Output, Error;

    internal StudioScriptReply(int exitCode, string output, string error)
    {
        ExitCode = exitCode;
        Output = output;
        Error = error;
    }
}
