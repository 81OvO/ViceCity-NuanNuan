using System;
using System.Collections;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

internal sealed class Person
{
    public string Session, Id, Key, Name, Source, RequestId, Outfit, OutfitStatus, AppearanceStatus;
    public string AppearanceSource, AppearanceError, AppearanceMessage;
    public bool PartsIncomplete;
    public bool Live;
    public double? Distance;
    public DateTimeOffset Captured, Observed;
    public readonly List<Kit> Kits = new List<Kit>();

    public string Identity { get { return Session + "/" + Id + "/" + Key; } }
}

internal sealed class Kit
{
    public string Key, ItemId, State, Category, Pack, RawKey, Kind;

    public string Name
    {
        get
        {
            switch (Category)
            {
                case "0x378AD10C": return "头部套件";
                case "0x864B03AE": return "发型";
                case "0x83BC550A": return "发色";
                case "0xEA24B45E": return "眼睛";
                case "0x7C50AD43": return "眉形";
                case "0x83A664E7": return "睫毛";
                case "0xBC5D1108": return "眉色";
                case "0xBB5A1E47": return "睫毛色";
                case "0x83973CBA": return "腮红";
                case "0x8CBFFD53": return "眼影";
                case "0x9F7CE58F": return "唇妆";
                case "0x2B7F9BC8": return "肤色";
                case "0xF87BA513": return "眼部遮罩";
                case "0x96EDAE5C": return "牙齿";
                default: return null;
            }
        }
    }
}

internal sealed class Nearby
{
    public DateTimeOffset Observed;
    public string Session, Status;
    public Person MakeupLock;
    public bool Limited;
    public double? Radius;
    public readonly List<Person> People = new List<Person>();
}

internal static class Snapshots
{
    public const int MinRadius = 1, DefaultRadius = 30, MaxRadius = 100;
    private static readonly JavaScriptSerializer Json = new JavaScriptSerializer {
        MaxJsonLength = 1024 * 1024, RecursionLimit = 24
    };
    private static readonly CultureInfo Invariant = CultureInfo.InvariantCulture;

    public static Dictionary<string, object> Object(string content)
    {
        if (String.IsNullOrWhiteSpace(content)) return null;
        try { return Json.DeserializeObject(content) as Dictionary<string, object>; }
        catch (ArgumentException) { return null; }
        catch (InvalidOperationException) { return null; }
    }

    private static object Field(Dictionary<string, object> row, string key)
    {
        object value;
        return row != null && row.TryGetValue(key, out value) ? value : null;
    }

    internal static string Text(Dictionary<string, object> row, string key) { return Field(row, key) as string; }

    internal static DateTimeOffset Timestamp(Dictionary<string, object> row, string key)
    {
        DateTimeOffset result;
        DateTimeOffset.TryParse(Text(row, key), Invariant, DateTimeStyles.AssumeUniversal, out result);
        return result;
    }

    private static double? Number(Dictionary<string, object> row, string key)
    {
        object value = Field(row, key);
        if (!(value is int || value is long || value is decimal || value is double)) return null;
        double result = Convert.ToDouble(value, Invariant);
        return result >= 0 && !Double.IsInfinity(result) ? (double?)result : null;
    }

    internal static string Hex(Dictionary<string, object> row, string key, int digits)
    {
        string value = Text(row, key);
        ulong number;
        if (value == null || value.Length != digits + 2 || !value.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ||
            !UInt64.TryParse(value.Substring(2), NumberStyles.AllowHexSpecifier, Invariant, out number)) return null;
        return "0x" + number.ToString("X" + digits, Invariant);
    }

    private static string RawKey(Dictionary<string, object> row)
    {
        string value = Text(row, "raw_key");
        if (value == null || value.Length != 26 || !value.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
            return null;
        bool hex = value.Skip(2).All(c => (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'));
        return hex ? "0x" + value.Substring(2).ToUpperInvariant() : null;
    }

    private static bool Flag(Dictionary<string, object> row, string key)
    {
        object value = Field(row, key);
        return value is bool && (bool)value;
    }

    private static IEnumerable Items(Dictionary<string, object> row, string key)
    {
        return Field(row, key) as object[] ?? new object[0];
    }

    internal static bool IsVersionOne(Dictionary<string, object> row)
    {
        return Number(row, "schema_version") == 1.0;
    }

    public static Person Capture(string content)
    {
        Dictionary<string, object> row = Object(content);
        return IsVersionOne(row) ? ParsePerson(row, Text(row, "session_id")) : null;
    }

    private static Person ParsePerson(Dictionary<string, object> row, string session)
    {
        string key = Hex(row, "model_key", 16);
        string id = Text(row, "npc_id");
        if (String.IsNullOrEmpty(id) || String.IsNullOrEmpty(session) || key == null || key == "0x0000000000000000")
            return null;
        var person = new Person {
            Session = session, Id = id, Key = key, Name = Text(row, "model_name"), Source = Text(row, "target_source"),
            RequestId = Text(row, "request_id"), Live = Flag(row, "live"), Captured = Timestamp(row, "captured_at"),
            Observed = Timestamp(row, "observed_at"), Distance = Number(row, "distance_m"), Outfit = Hex(row, "outfit_id", 8),
            OutfitStatus = Text(row, "outfit_status"), AppearanceStatus = Text(row, "appearance_status"),
            AppearanceSource = Text(row, "appearance_source"), AppearanceError = Text(row, "appearance_error"),
            AppearanceMessage = Text(row, "appearance_message"),
            PartsIncomplete = Equals(Field(row, "appearance_parts_complete"), false)
        };
        if (person.AppearanceStatus == "captured") {
            foreach (object item in Items(row, "appearance_items")) {
                var part = item as Dictionary<string, object>;
                var component = new Kit {
                    Key = Hex(part, "kit", 8), ItemId = Hex(part, "item_id", 8), Category = Hex(part, "category", 8),
                    State = String.Equals(Text(part, "state_status"), "unverified", StringComparison.OrdinalIgnoreCase) ? null : Hex(part, "state", 8),
                    Pack = Hex(part, "pack", 8), RawKey = RawKey(part), Kind = Text(part, "kind")
                };
                if (component.Key != null || component.ItemId != null || component.Category != null || component.RawKey != null)
                    person.Kits.Add(component);
            }
        }
        return person;
    }

    public static Nearby Scan(string content)
    {
        Dictionary<string, object> row = Object(content);
        if (!IsVersionOne(row)) return null;
        var scan = new Nearby {
            Observed = Timestamp(row, "observed_at"), Session = Text(row, "session_id"), Status = Text(row, "status"),
            MakeupLock = ParsePerson(Field(row, "makeup_lock") as Dictionary<string, object>, Text(row, "session_id")),
            Limited = Flag(row, "scan_limited"), Radius = Number(row, "radius_m")
        };
        foreach (object item in Items(row, "npcs")) {
            Person person = ParsePerson(item as Dictionary<string, object>, scan.Session);
            if (person != null) scan.People.Add(person);
        }
        scan.People.Sort((left, right) => {
            int distance = (left.Distance ?? Double.MaxValue).CompareTo(right.Distance ?? Double.MaxValue);
            return distance != 0 ? distance : StringComparer.Ordinal.Compare(left.Id, right.Id);
        });
        return scan;
    }

    public static bool Fresh(DateTimeOffset value, DateTimeOffset now)
    {
        return value != DateTimeOffset.MinValue && Math.Abs((now - value).TotalSeconds) <= 5;
    }

    public static string Read(string path, int limit)
    {
        try {
            using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            using (var reader = new StreamReader(file, Encoding.UTF8)) {
                if (file.Length > limit) return null;
                return reader.ReadToEnd();
            }
        } catch (IOException) { return null; }
          catch (UnauthorizedAccessException) { return null; }
    }

    public static List<Person> History(string path)
    {
        const int limit = 4 * 1024 * 1024;
        var recent = new Queue<Person>();
        try {
            using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                bool partial = file.Length > limit;
                if (partial) file.Seek(-limit, SeekOrigin.End);
                using (var reader = new StreamReader(file, Encoding.UTF8)) {
                    if (partial) reader.ReadLine();
                    string line;
                    while ((line = reader.ReadLine()) != null) {
                        Person person = Capture(line);
                        if (person == null) continue;
                        if (recent.Count == 300) recent.Dequeue();
                        recent.Enqueue(person);
                    }
                }
            }
        } catch (IOException) { }
          catch (UnauthorizedAccessException) { }
        return recent.Reverse().ToList();
    }

    public static string WriteRequest(string directory, Person person, string makeupMode = null)
    {
        DateTimeOffset session;
        int number;
        if (!DateTimeOffset.TryParseExact(person.Session, "yyyy-MM-dd'T'HH:mm:ss.fff'Z'", Invariant,
                DateTimeStyles.AssumeUniversal, out session) || !person.Id.StartsWith("NPC-", StringComparison.Ordinal) ||
            !Int32.TryParse(person.Id.Substring(4), NumberStyles.None, Invariant, out number))
            throw new InvalidDataException("附近记录缺少可核对的会话或临时编号。");
        string token = Guid.NewGuid().ToString("N");
        string body = String.Join("\n", new[] {person.Session, person.Id, person.Key, token, ""});
        if (makeupMode == null) WriteAtomic(directory, "request.txt", body);
        else if (makeupMode == "nearby" || makeupMode == "lock")
            WriteAtomic(directory, "makeup-request.txt", body + makeupMode + "\n");
        else throw new InvalidDataException("未知的抓妆方式。");
        return token;
    }

    public static int ReadRadius(string directory)
    {
        string value = Read(Path.Combine(directory, "radius.txt"), 5);
        if (value == null) return DefaultRadius;
        if (value.EndsWith("\n", StringComparison.Ordinal)) value = value.Substring(0, value.Length - 1);
        if (value.EndsWith("\r", StringComparison.Ordinal)) value = value.Substring(0, value.Length - 1);
        int meters;
        return value.Length <= 3 && (value.Length < 2 || value[0] != '0') &&
            Int32.TryParse(value, NumberStyles.None, Invariant, out meters) &&
            meters >= MinRadius && meters <= MaxRadius ? meters : DefaultRadius;
    }

    public static void WriteRadius(string directory, int meters)
    {
        if (meters < MinRadius || meters > MaxRadius)
            throw new ArgumentOutOfRangeException("meters");
        WriteAtomic(directory, "radius.txt", meters.ToString(Invariant) + "\n");
    }

    private static void WriteAtomic(string directory, string name, string content)
    {
        string target = Path.Combine(directory, name);
        string scratch = Path.Combine(directory, name + "." + Guid.NewGuid().ToString("N") + ".tmp");
        var encoding = new UTF8Encoding(false);
        try {
            File.WriteAllText(scratch, content, encoding);
            for (int attempt = 0; ; ++attempt) {
                try {
                    if (File.Exists(target)) File.Replace(scratch, target, null);
                    else File.Move(scratch, target);
                    return;
                } catch (IOException) {
                    if (attempt != 0 || !File.Exists(scratch)) throw;
                }
            }
        } finally {
            if (File.Exists(scratch)) File.Delete(scratch);
        }
    }
}

internal sealed class MainWindow : JingHuiWindow
{
    private readonly string DirectoryPath;
    private readonly Label Status = new Label { AutoSize = true, Anchor = AnchorStyles.Left, UseMnemonic = false };
    private readonly Label Hint = new Label { AutoSize = true, Anchor = AnchorStyles.Left, UseMnemonic = false };
    private readonly Label Summary = new Label { AutoSize = true, Anchor = AnchorStyles.Left, UseMnemonic = false };
    private readonly Label Context = new Label { AutoSize = true, Anchor = AnchorStyles.Left, UseMnemonic = false };
    private readonly Button Freeze = new Button { Text = "冻结列表", AutoSize = true };
    private readonly Button Current = new Button { Text = "查看锁定 / 最近采集", AutoSize = true };
    private readonly Button Request = new Button { Text = "采集所选外观", AutoSize = true, Tag = "primary" };
    private readonly Button Grab = new Button { Text = "只抓妆容", AutoSize = true, Tag = "primary" };
    private readonly Action<NpcLook> onLook;
    private LookRequest pendingLook;
    private readonly Button Copy = new Button { Text = "复制模型 ID", AutoSize = true };
    private readonly Button CopyAll = new Button { Text = "复制采集记录", AutoSize = true };
    private readonly Button UseSelection = new Button { Text = "带入换脸", AutoSize = true, Tag = "primary" };
    private readonly Button Details = new Button { Text = "查看明细", AutoSize = true };
    private readonly NumericUpDown Radius = new NumericUpDown {
        Minimum = Snapshots.MinRadius, Maximum = Snapshots.MaxRadius, Increment = 1, Width = 61
    };
    private readonly DataGridView PeopleGrid = NewGrid();
    private readonly DataGridView HistoryGrid = NewGrid();
    private readonly TabControl Tabs = new TabControl { Dock = DockStyle.Fill };
    private readonly Timer Watch = new Timer { Interval = 850 };
    private Nearby Scan, Frozen;
    private Person Latest;
    private bool ShowCurrent = true, Updating, InitialRead = true;
    private int SavedRadius;
    private bool SettingRadius;
    private string GridState, Pending, Notice;
    private DateTimeOffset RequestTime, NoticeUntil;
    private DateTime LastHistory;
    private long LastHistorySize = -1;

    public MainWindow(string directory, Action<Person> useSelection = null, Action<NpcLook> onLook = null)
    {
        DirectoryPath = directory;
        this.onLook = onLook;
        Text = JingHuiWindow.Brand + " · 人物模型读取";
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(StudioTheme.Px(780), StudioTheme.Px(530));
        ClientSize = new Size(StudioTheme.Px(980), StudioTheme.Px(700));
        AutoScaleMode = AutoScaleMode.None;
        Font = new Font("Microsoft YaHei UI", 9F);
        BackColor = StudioTheme.Canvas;
        Status.Font = new Font(Font, FontStyle.Bold);
        Hint.ForeColor = Context.ForeColor = StudioTheme.Muted;
        Summary.Font = new Font(Font.FontFamily, 10F, FontStyle.Bold);
        Summary.ForeColor = StudioTheme.Accent;

        AddColumns(PeopleGrid, "状态");
        AddColumns(HistoryGrid, "采集时间");
        var nearbyPage = new TabPage("附近人物");
        var historyPage = new TabPage("采集历史");
        nearbyPage.Controls.Add(PeopleGrid);
        historyPage.Controls.Add(HistoryGrid);
        Tabs.TabPages.Add(nearbyPage);
        Tabs.TabPages.Add(historyPage);

        foreach (Button button in new[] { Freeze, Current, Request, Grab, Copy, CopyAll, Details, UseSelection }) {
            button.AutoSizeMode = AutoSizeMode.GrowAndShrink;
            button.Padding = StudioTheme.Pad(7, 3, 7, 3);
            button.Margin = StudioTheme.Pad(0, 2, 8, 2);
        }
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = false, Margin = Padding.Empty };
        var radiusLabel = new Label { Text = "扫描范围（米）", AutoSize = true, Anchor = AnchorStyles.Left,
            Margin = Padding.Empty, Font = new Font(Font, FontStyle.Bold) };
        Radius.AccessibleName = "附近人物扫描范围（米）";
        Radius.Width = StudioTheme.Px(64);
        Radius.Anchor = AnchorStyles.Left;
        Radius.Margin = StudioTheme.Pad(0, 0, 12, 0);
        SavedRadius = Snapshots.ReadRadius(directory);
        Radius.Value = SavedRadius;
        buttons.Controls.AddRange(new Control[] { radiusLabel, Radius, Freeze, Current, Request });
        if (onLook != null) buttons.Controls.Add(Grab);
        var actions = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = false, Margin = StudioTheme.Pad(0, 6, 0, 0) };
        if (useSelection != null) {
            actions.Controls.Add(UseSelection);
            UseSelection.Click += delegate {
                Person selected = SelectedPerson();
                if (selected != null) useSelection(selected);
            };
        }
        actions.Controls.AddRange(new Control[] { Copy, CopyAll, Details });
        var scan = Section();
        var scanInfo = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1, AutoSize = true, Margin = StudioTheme.Pad(0, 5, 0, 0) };
        scanInfo.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        scanInfo.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        Status.Margin = StudioTheme.Pad(0, 0, 16, 0);
        Hint.Margin = Padding.Empty;
        scanInfo.Controls.AddRange(new Control[] { Status, Hint });
        scan.Controls.Add(buttons);
        scan.Controls.Add(scanInfo);
        var selection = Section();
        Summary.Margin = Padding.Empty;
        Context.Margin = StudioTheme.Pad(0, 3, 0, 0);
        selection.Controls.Add(Summary);
        selection.Controls.Add(Context);
        selection.Controls.Add(actions);
        var body = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, Padding = StudioTheme.Pad(14) };
        body.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        body.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        Tabs.Margin = StudioTheme.Pad(0, 10, 0, 10);
        Tabs.Padding = new Point(StudioTheme.Px(12), StudioTheme.Px(5));
        body.Controls.Add(scan, 0, 0);
        body.Controls.Add(Tabs, 0, 1);
        body.Controls.Add(selection, 0, 2);
        Controls.Add(body);
        body.SizeChanged += delegate {
            int width = Math.Max(100, body.ClientSize.Width - body.Padding.Horizontal - scan.Padding.Horizontal);
            Status.MaximumSize = Hint.MaximumSize = Context.MaximumSize = Summary.MaximumSize = new Size(width, 0);
        };

        Freeze.Click += delegate {
            Frozen = Frozen == null ? Scan : null;
            Freeze.Text = Frozen == null ? "冻结列表" : "恢复刷新";
            Notice = null;
            RefreshView();
        };
        Current.Click += delegate { FollowLatest(); RefreshSelection(); };
        Details.Click += delegate { ShowDetails(); };
        Request.Click += delegate { RequestSelection(); };
        Grab.Click += delegate { GrabLook(); };
        Radius.ValueChanged += delegate { SaveRadius(); };
        Copy.Click += delegate { CopySelection(false); };
        CopyAll.Click += delegate { CopySelection(true); };
        PeopleGrid.SelectionChanged += SelectChanged;
        HistoryGrid.SelectionChanged += SelectChanged;
        Tabs.SelectedIndexChanged += SelectChanged;
        Watch.Tick += delegate { RefreshView(); };
        RefreshView();
        Watch.Start();
        if (useSelection == null) StudioTheme.Apply(this);
    }

    private static TableLayoutPanel Section()
    {
        var section = new TableLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, ColumnCount = 1,
            BackColor = Color.White, Padding = StudioTheme.Pad(14, 10, 14, 10), Margin = Padding.Empty };
        section.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        return section;
    }

    private void ShowDetails()
    {
        Person selected = SelectedPerson();
        if (selected == null) return;
        using (var dialog = new JingHuiWindow { Text = "采集明细  ·  " + selected.Id, StartPosition = FormStartPosition.CenterParent,
            ShowInTaskbar = false, Font = Font, AutoScaleMode = AutoScaleMode.None, BackColor = Color.White,
            ClientSize = new Size(Math.Min(ClientSize.Width, StudioTheme.Px(850)), Math.Min(ClientSize.Height, StudioTheme.Px(540))),
            Padding = StudioTheme.Pad(14) }) {
            var detail = new TextBox { ReadOnly = true, Multiline = true, ScrollBars = ScrollBars.Vertical,
                BackColor = Color.White, Dock = DockStyle.Fill, BorderStyle = BorderStyle.None, Text = Describe(selected) };
            var close = new Button { AutoSize = true, Text = "关闭", DialogResult = DialogResult.Cancel, Dock = DockStyle.Bottom,
                Padding = StudioTheme.Pad(4) };
            dialog.Controls.Add(detail);
            dialog.Controls.Add(close);
            dialog.CancelButton = close;
            dialog.Shown += delegate { detail.Select(0, 0); };
            StudioTheme.Apply(dialog);
            dialog.ShowDialog(TopLevelControl ?? this);
        }
    }

    private void FollowLatest()
    {
        Updating = true;
        try {
            PeopleGrid.ClearSelection();
            HistoryGrid.ClearSelection();
            ShowCurrent = true;
        } finally { Updating = false; }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) Watch.Dispose();
        base.Dispose(disposing);
    }

    private static DataGridView NewGrid()
    {
        var grid = new DataGridView {
            Dock = DockStyle.Fill, ReadOnly = true, AllowUserToAddRows = false, AllowUserToDeleteRows = false, MultiSelect = false,
            RowHeadersVisible = false, AutoGenerateColumns = false, SelectionMode = DataGridViewSelectionMode.FullRowSelect,
            BackgroundColor = Color.White, BorderStyle = BorderStyle.None,
            AllowUserToResizeRows = false, EnableHeadersVisualStyles = false, GridColor = StudioTheme.Canvas,
            CellBorderStyle = DataGridViewCellBorderStyle.SingleHorizontal,
            ColumnHeadersBorderStyle = DataGridViewHeaderBorderStyle.None,
            ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing,
            ColumnHeadersHeight = StudioTheme.Px(32)
        };
        grid.ColumnHeadersDefaultCellStyle.BackColor = StudioTheme.Canvas;
        grid.ColumnHeadersDefaultCellStyle.ForeColor = StudioTheme.Muted;
        grid.ColumnHeadersDefaultCellStyle.SelectionBackColor = StudioTheme.Canvas;
        grid.ColumnHeadersDefaultCellStyle.SelectionForeColor = StudioTheme.Muted;
        grid.ColumnHeadersDefaultCellStyle.Padding = StudioTheme.Pad(9, 0, 0, 0);
        grid.DefaultCellStyle.Padding = StudioTheme.Pad(9, 0, 0, 0);
        grid.DefaultCellStyle.ForeColor = StudioTheme.Ink;
        grid.DefaultCellStyle.SelectionBackColor = StudioTheme.Tint;
        grid.DefaultCellStyle.SelectionForeColor = StudioTheme.Accent;
        grid.RowTemplate.Height = StudioTheme.Px(33);
        grid.SizeChanged += delegate {
            if (!grid.IsHandleCreated || grid.SelectedRows.Count == 0 ||
                grid.ClientSize.Height < grid.ColumnHeadersHeight + grid.RowTemplate.Height) return;
            int selected = grid.SelectedRows[0].Index;
            int count = grid.DisplayedRowCount(false);
            int first = grid.FirstDisplayedScrollingRowIndex;
            if (count > 0 && first >= 0 && selected >= first + count)
                grid.FirstDisplayedScrollingRowIndex = selected - count + 1;
        };
        return grid;
    }

    private static void AddColumns(DataGridView grid, string first)
    {
        bool history = first == "采集时间";
        grid.Columns.Add("status", first);
        grid.Columns.Add("id", "临时编号");
        grid.Columns.Add("name", "模型名");
        grid.Columns.Add("distance", "距离");
        grid.Columns.Add(history ? "parts" : "key", history ? "外观记录" : "模型 ID（64 位）");
        if (!history) grid.Columns[4].DefaultCellStyle.Font = new Font("Consolas", 10F);
        grid.ColumnHeadersDefaultCellStyle.WrapMode = DataGridViewTriState.False;
        int[] widths = history ? new[] { 138, 118, 148, 85, 153 } : new[] { 102, 118, 146, 85, 188 };
        foreach (DataGridViewColumn column in grid.Columns) {
            column.SortMode = DataGridViewColumnSortMode.NotSortable;
            column.MinimumWidth = StudioTheme.Px(widths[column.Index]);
            if (column.Name == "name") column.AutoSizeMode = DataGridViewAutoSizeColumnMode.Fill;
            else column.Width = column.MinimumWidth;
        }
        grid.Paint += delegate(object sender, PaintEventArgs e) {
            if (grid.Rows.Count != 0) return;
            var area = grid.ClientRectangle;
            area.Y += grid.ColumnHeadersHeight;
            area.Height -= grid.ColumnHeadersHeight;
            string empty = history ? "暂无采集记录" : "等待附近人物数据。游戏中按住 Z 再按右键锁定人物。";
            TextRenderer.DrawText(e.Graphics, empty, grid.Font, area, StudioTheme.Muted,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        };
    }

#if STUDIO_TEST
    internal void SelectNearbyFixture(int index)
    {
        string stamp = DateTimeOffset.UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", CultureInfo.InvariantCulture);
        var serializer = new JavaScriptSerializer();
        File.WriteAllText(Path.Combine(DirectoryPath, "nearby.json"), serializer.Serialize(new {
            schema_version = 1, session_id = "2026-12-14T00:00:00.000Z", observed_at = stamp, status = "ready", radius_m = 30,
            npcs = new [] {
                new { npc_id = "NPC-000009", model_key = "0xE9648A99E2870F62", model_name = "m_ban_safe_f_00", distance_m = 1.6 },
                new { npc_id = "NPC-000002", model_key = "0xA91C77914AB32D95", model_name = "未知", distance_m = 2.3 }
            }
        }));
        RefreshView();
        Tabs.SelectedIndex = 0;
        PeopleGrid.ClearSelection();
        PeopleGrid.CurrentCell = PeopleGrid.Rows[index].Cells[0];
        PeopleGrid.Rows[index].Selected = true;
        RefreshSelection();
        if (!Grab.Enabled || !Request.Enabled) throw new InvalidOperationException("Nearby target cannot be selected");
    }

    internal void GrabNearbyFixture()
    {
        Grab.PerformClick();
        if (pendingLook == null || Grab.Enabled || Request.Enabled) throw new InvalidOperationException("No exclusive makeup request");
        string request = Path.Combine(DirectoryPath, "makeup-request.txt");
        string[] fields = File.ReadAllLines(request);
        string result = Path.Combine(DirectoryPath, "makeup-result.json");
        string stamp = DateTimeOffset.UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", CultureInfo.InvariantCulture);
        var serializer = new JavaScriptSerializer();
        string[] kits = fields[1] == "NPC-000009" ? new[] { "0x7B8D470F", "0x86435511", "0xC71B5018" } :
            new[] { "0xA3BC770E", "0x8172DB00" };
        File.WriteAllText(result, serializer.Serialize(new {
            schema_version = 1, kind = "makeup", session_id = fields[0], npc_id = fields[1], model_key = fields[2],
            request_id = fields[3], mode = fields[4], observed_at = stamp, captured_at = stamp, appearance_status = "partial",
            appearance_source = "metaped_live", unverified_layers = false, appearance_items = kits.Select((x,i) => new {
                kind = "kit", kit = x, item_id = x, state = "0x44E21C90", state_status = "known", category = LookLayer.Categories[i]
            }).ToArray()
        }));
        RefreshView();
        File.Delete(request);
        File.Delete(result);
        File.Delete(Path.Combine(DirectoryPath, "nearby.json"));
    }

    internal void ChooseHistoryFixture(string key)
    {
        Tabs.SelectedIndex = 1;
        var match = HistoryGrid.Rows.Cast<DataGridViewRow>().Single(row => ((Person)row.Tag).Key == key);
        HistoryGrid.ClearSelection();
        HistoryGrid.CurrentCell = match.Cells[0];
        match.Selected = true;
        RefreshSelection();
    }

    internal void UseHistoryFixture() { UseSelection.PerformClick(); }
#endif

    private void SelectChanged(object sender, EventArgs args)
    {
        if (Updating || (sender is DataGridView && sender != SelectedGrid)) return;
        ShowCurrent = false;
        if (Pending == null && pendingLook == null) Notice = null;
        RefreshSelection();
    }

    private DataGridView SelectedGrid { get { return Tabs.SelectedIndex == 1 ? HistoryGrid : PeopleGrid; } }
    private static Person GridPerson(DataGridView grid)
    {
        return grid.SelectedRows.Count == 0 ? null : grid.SelectedRows[0].Tag as Person;
    }

    private bool LockIsLive(DateTimeOffset now)
    {
        return Latest != null && Latest.Live && Snapshots.Fresh(Latest.Observed, now) &&
            Latest.Source != "nearby_request" &&
            (Scan == null || !Snapshots.Fresh(Scan.Observed, now) || Scan.Session == Latest.Session);
    }

    private static string NameOf(Person person) { return person.Name ?? "未知"; }
    private static string DistanceOf(Person person) {
        return person.Distance.HasValue ? person.Distance.Value.ToString("0.0", CultureInfo.InvariantCulture) + " m" : "—";
    }

    private static string SourceOf(Person person)
    {
        switch (person.Source) {
            case "interaction_lock": return "互动锁定";
            case "aim_lock": return "瞄准锁定";
            case "free_aim": return "自由瞄准";
            case "nearby_request": return "附近列表手动采集";
            default: return "来源未知";
        }
    }

    private void RefreshView()
    {
        var now = DateTimeOffset.UtcNow;
        Person latest = Snapshots.Capture(Snapshots.Read(Path.Combine(DirectoryPath, "latest.json"), 1024 * 1024));
        if (latest != null) Latest = latest;
        Scan = Snapshots.Scan(Snapshots.Read(Path.Combine(DirectoryPath, "nearby.json"), 1024 * 1024));
        Nearby shown = Frozen ?? Scan;
        bool liveScan = Scan != null && Scan.Status == "ready" && Snapshots.Fresh(Scan.Observed, now);
        bool lockLive = LockIsLive(now);

        if (pendingLook != null) {
            string result;
            NpcLook look;
            if (pendingLook.Poll(DirectoryPath, now, out look, out result)) {
                pendingLook = null;
                SetNotice(result);
                if (look != null) onLook(look);
            }
        }
        if (Pending != null && Latest != null && Latest.RequestId == Pending) {
            Pending = null;
            SetNotice("所选人物的采集结果已更新。");
            FollowLatest();
        } else if (Pending != null && now - RequestTime > TimeSpan.FromSeconds(15)) {
            Pending = null;
            SetNotice("尚未收到采集结果。人物可能已走远，或游戏尚未恢复焦点。");
        }

        Status.Text = lockLive ? "当前锁定  " + Latest.Id :
            Latest != null ? "最近采集  " + Latest.Id : "等待人物数据";
        Status.ForeColor = lockLive ? StudioTheme.Accent : StudioTheme.Ink;
        string scanState = shown == null ? "暂无附近扫描" :
            (Frozen != null ? "列表已冻结" : liveScan ? "附近列表正在更新" : "最近的附近列表");
        if (shown != null && shown.Observed != DateTimeOffset.MinValue)
            scanState += "   ·   " + shown.Observed.ToLocalTime().ToString("HH:mm:ss");
        if (shown != null && shown.Radius.HasValue) scanState += "   ·   " + shown.Radius.Value.ToString("0") + " m 内";
        if (Scan == null || Scan.Radius != SavedRadius)
            scanState += "   ·   等待读取器采用 " + SavedRadius + " m";
        if (shown != null && shown.Limited) scanState += "   ·   扫描达到上限";
        Hint.Text = (now < NoticeUntil ? Notice : null) ??
            (pendingLook != null ? "正在读取 " + pendingLook.Id + " 的妆容，请切回游戏。" :
            Pending != null ? "已提交采集，切回游戏后读取目标。" : scanState);
        Freeze.Enabled = shown != null;

        string signature = shown == null ? "" : String.Join("\n", shown.People.Select(p =>
            p.Identity + "|" + NameOf(p) + "|" + DistanceOf(p)));
        signature += "|" + (lockLive ? Latest.Identity : "");
        if (InitialRead || signature != GridState) {
            GridState = signature;
            Fill(PeopleGrid, shown == null ? new List<Person>() : shown.People, lockLive, false);
        }
        RefreshHistory();
        InitialRead = false;
        RefreshSelection();
    }

    private void RefreshHistory()
    {
        try {
            string path = Path.Combine(DirectoryPath, "history.jsonl");
            var file = new FileInfo(path);
            if (!file.Exists || (!InitialRead && file.Length == LastHistorySize && file.LastWriteTimeUtc == LastHistory)) return;
            LastHistory = file.LastWriteTimeUtc;
            LastHistorySize = file.Length;
            Fill(HistoryGrid, Snapshots.History(path), false, true);
        } catch (IOException) { }
          catch (UnauthorizedAccessException) { }
    }

    private void Fill(DataGridView grid, List<Person> people, bool lockLive, bool history)
    {
        Person selected = GridPerson(grid);
        Updating = true;
        grid.SuspendLayout();
        try {
            grid.Rows.Clear();
            DataGridViewRow match = null;
            foreach (Person person in people) {
                bool locked = lockLive && person.Identity == Latest.Identity;
                string state = history ? person.Captured.ToLocalTime().ToString("MM-dd HH:mm:ss") : locked ? "当前锁定" : "附近";
                int index = grid.Rows.Add(state, person.Id, NameOf(person), DistanceOf(person),
                    history ? AppearanceOf(person) : person.Key);
                DataGridViewRow row = grid.Rows[index];
                row.Tag = person;
                row.Cells[2].ToolTipText = NameOf(person) + "  ·  " + person.Key;
                if (locked) {
                    row.DefaultCellStyle.ForeColor = StudioTheme.Accent;
                    row.Cells[0].Style.BackColor = StudioTheme.Tint;
                }
                if (selected != null && selected.Identity == person.Identity &&
                    (!history || selected.Captured == person.Captured)) match = row;
            }
            grid.ClearSelection();
            if (match != null) {
                grid.CurrentCell = match.Cells[0];
                match.Selected = true;
            }
        } finally {
            grid.ResumeLayout();
            Updating = false;
        }
    }

    private Person SelectedPerson()
    {
        if (ShowCurrent) return Latest;
        Person row = GridPerson(SelectedGrid);
        if (SelectedGrid == PeopleGrid && Latest != null && row != null && row.Identity == Latest.Identity)
            return Latest;
        return row;
    }

    private bool CanRequest(Person selected)
    {
        TimeSpan age = Scan == null ? TimeSpan.MaxValue : DateTimeOffset.UtcNow - Scan.Observed;
        return selected != null && Scan != null && Scan.Status == "ready" &&
            age.TotalSeconds >= -5 && age.TotalSeconds <= 90 &&
            Scan.People.Any(p => p.Identity == selected.Identity && p.Distance.HasValue && p.Distance.Value <= SavedRadius);
    }

    private Person LookTarget()
    {
        DateTimeOffset now = DateTimeOffset.UtcNow;
        if (!ShowCurrent) {
            Person row = SelectedGrid == PeopleGrid ? GridPerson(PeopleGrid) : null;
            return CanRequest(row) && Snapshots.Fresh(Scan.Observed, now) ? row : null;
        }
        if (Latest == null || (Latest.Source != "interaction_lock" &&
            Latest.Source != "aim_lock" && Latest.Source != "free_aim")) return null;
        if (LockIsLive(now)) return Latest;
        return Scan != null && Scan.MakeupLock != null && Scan.MakeupLock.Identity == Latest.Identity &&
            Snapshots.Fresh(Scan.MakeupLock.Observed, now) ? Latest : null;
    }

    private void GrabLook()
    {
        Person selected = LookTarget();
        if (pendingLook != null || Pending != null) return;
        if (selected == null) SetNotice("目标已失效，请重新选择附近人物。");
        else try {
            pendingLook = new LookRequest(DirectoryPath, selected, ShowCurrent ? "lock" : "nearby");
            Notice = null;
        } catch (Exception error) {
            if (!(error is IOException || error is InvalidDataException || error is UnauthorizedAccessException)) throw;
            SetNotice("无法提交抓妆请求，检查读取器和目标后重试。");
        }
        RefreshView();
    }

    private void RefreshSelection()
    {
        Person selected = SelectedPerson();
        Current.Enabled = Latest != null;
        Copy.Enabled = selected != null;
        CopyAll.Enabled = selected != null && selected.Captured != DateTimeOffset.MinValue;
        UseSelection.Enabled = CopyAll.Enabled;
        bool idle = Pending == null && pendingLook == null;
        Request.Enabled = idle && !ShowCurrent && SelectedGrid == PeopleGrid && CanRequest(GridPerson(PeopleGrid));
        Grab.Enabled = idle && onLook != null && LookTarget() != null;
        Details.Enabled = selected != null;
        if (selected == null) {
            Summary.Text = "尚未选择人物";
            Context.Text = SelectedGrid == PeopleGrid ? "游戏中按住 Z 再按右键锁定并采集外观。只抓妆容可直接选附近人物。" :
                "选择一条采集记录，即可查看模型 ID 和外观明细。";
            return;
        }
        string origin = ShowCurrent ? (LockIsLive(DateTimeOffset.UtcNow) ? "当前锁定" : "最近采集") : "已选择";
        Summary.Text = origin + "   " + selected.Id + "    ·    " + NameOf(selected) + "    ·    " + DistanceOf(selected);
        Context.Text = "模型 ID   " + selected.Key + (selected.Captured == DateTimeOffset.MinValue ? "    ·    尚未采集外观" :
            "    ·    " + selected.Captured.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss") +
            "    ·    " + SourceOf(selected) + "    ·    " + AppearanceOf(selected));
        if (onLook != null && (ShowCurrent || SelectedGrid == PeopleGrid))
            Context.Text += LookTarget() == null ? "    ·    目标已失效，请重新选择附近人物" :
                !ShowCurrent ? "    ·    只抓妆容无需右键" : LockIsLive(DateTimeOffset.UtcNow) ?
                "    ·    Z + 右键锁定采集" : "    ·    暂留锁定，限 5 秒内抓妆";
    }

    private static string AppearanceOf(Person person)
    {
        if (person.Kits.Count == 0) return "未取得外观";
        return person.Kits.Count + " 项" + (person.PartsIncomplete ? "（部分未读）" :
            person.Kits.Any(kit => kit.Category == "0x378AD10C") ? "，含头部" : "，未识别头部");
    }

    internal static string Describe(Person person)
    {
        var text = new StringBuilder();
        text.AppendLine("模型 ID  " + person.Key + "    模型名  " + NameOf(person));
        text.AppendLine("临时编号  " + person.Id + "    距离  " + DistanceOf(person) +
            (person.Captured != DateTimeOffset.MinValue ? "    来源  " + SourceOf(person) : ""));
        if (person.Captured == DateTimeOffset.MinValue) {
            text.AppendLine("外观       尚未采集，可提交当前选中人物。");
            return text.ToString();
        }
        text.AppendLine("采集时间  " + person.Captured.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss") +
            "    装备预设  " + (person.Outfit ?? (person.OutfitStatus == "none" ? "无已装备预设" : "未知")));
        if (person.AppearanceSource == "metaped_live")
            text.AppendLine("外观来源  目标实时衣柜" + (person.PartsIncomplete ? "    部分散件未读" : ""));
        else if (person.AppearanceStatus != null)
            text.AppendLine("外观来源  旧版采集记录");
        if (person.Kits.Count == 0) {
            text.AppendLine("外观套件   " + (person.AppearanceStatus == "captured" ? "无返回记录" : "未取得"));
            if (!String.IsNullOrEmpty(person.AppearanceMessage))
                text.AppendLine(person.AppearanceMessage);
            else if (person.AppearanceError != null)
                text.AppendLine("读取状态  " + person.AppearanceError);
            else if (person.AppearanceStatus == "unavailable" && person.AppearanceSource == null)
                text.AppendLine("旧记录只保存了模型和可用预设，可重新采集外观。");
            return text.ToString();
        }
        if (!person.Kits.Any(kit => kit.Category == "0x378AD10C")) text.AppendLine("头部套件   未识别");
        foreach (Kit kit in person.Kits.OrderBy(k => k.Category == "0x378AD10C" ? 0 : k.Name != null ? 1 : 2)) {
            string category = kit.Name ?? (kit.Kind == "part" ? "散件" : "套件");
            text.Append(category);
            if (kit.Key != null) text.Append("  Kit " + kit.Key);
            if (kit.ItemId != null) text.Append("  部件 " + kit.ItemId);
            text.Append("  状态 " + (kit.State ?? "未知"));
            if (kit.Category != null) text.Append("  类别 " + kit.Category);
            text.AppendLine();
            if (kit.Pack != null || kit.RawKey != null)
                text.AppendLine("    " + (kit.Pack == null ? "" : "Pack " + kit.Pack + "    ") +
                    (kit.RawKey == null ? "" : "12 字节键 " + kit.RawKey));
        }
        return text.ToString();
    }

    private void RequestSelection()
    {
        Person selected = GridPerson(PeopleGrid);
        if (!CanRequest(selected)) return;
        try {
            Pending = Snapshots.WriteRequest(DirectoryPath, selected);
            RequestTime = DateTimeOffset.UtcNow;
            Notice = null;
        } catch (IOException error) { SetNotice("无法提交采集：" + error.Message); }
          catch (UnauthorizedAccessException error) { SetNotice("无法提交采集：" + error.Message); }
        RefreshView();
    }

    private void SetNotice(string text)
    {
        Notice = text;
        NoticeUntil = DateTimeOffset.UtcNow.AddSeconds(6);
    }

    private void SaveRadius()
    {
        if (SettingRadius) return;
        int requested = (int)Radius.Value;
        if (requested == SavedRadius) return;
        try {
            Snapshots.WriteRadius(DirectoryPath, requested);
            SavedRadius = requested;
            Notice = null;
        } catch (IOException error) { SetNotice("无法保存范围：" + error.Message); }
          catch (UnauthorizedAccessException error) { SetNotice("无法保存范围：" + error.Message); }
        if (requested != SavedRadius) {
            SettingRadius = true;
            Radius.Value = SavedRadius;
            SettingRadius = false;
        }
        RefreshView();
    }

    private void CopySelection(bool all)
    {
        Person person = SelectedPerson();
        if (person == null) return;
        try {
            Clipboard.SetText(all ? Describe(person) : person.Key);
            SetNotice(all ? "已复制采集记录。" : "已复制 " + person.Key);
        } catch (System.Runtime.InteropServices.ExternalException) { SetNotice("剪贴板暂不可用，请重试。"); }
        RefreshView();
    }

    internal bool RenderFixture(string output)
    {
        Size = MinimumSize;
        CreateFixtureHandles(this);
        PerformLayout();
        var container = (FlowLayoutPanel)Radius.Parent;
        container.PerformLayout();
        if (container.Controls.Cast<Control>().Any(control => control.Right > container.ClientSize.Width))
            return false;
        if (PeopleGrid.Rows.Count < 2 || Latest == null || Latest.Kits.Count < 2)
            return false;
        using (var image = new Bitmap(Width, Height)) {
            DrawToBitmap(image, new Rectangle(Point.Empty, image.Size));
            image.Save(output, System.Drawing.Imaging.ImageFormat.Png);
        }
        return true;
    }

    private static void CreateFixtureHandles(Control control)
    {
        IntPtr handle = control.Handle;
        foreach (Control child in control.Controls) CreateFixtureHandles(child);
    }
}

internal static class Program
{
    [STAThread]
    private static int Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "--self-test") return Test() ? 0 : 1;
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        if (args.Length == 2 && args[0] == "--render-test") return Render(args[1]) ? 0 : 1;
        Application.Run(new MainWindow(args.Length == 0 ? AppDomain.CurrentDomain.BaseDirectory : Path.GetFullPath(args[0])));
        return 0;
    }

    private static bool Render(string output)
    {
        string fixture = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "viewer-render-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(fixture);
        string latest = Path.Combine(fixture, "latest.json"), nearby = Path.Combine(fixture, "nearby.json");
        string date = DateTimeOffset.UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", CultureInfo.InvariantCulture);
        string person = "{\"npc_id\":\"NPC-000001\",\"model_key\":\"0x95460BFDB3907738\",\"model_name\":\"cs_mandy\",\"distance_m\":1.9}";
        try {
            File.WriteAllText(nearby, "{\"schema_version\":1,\"session_id\":\"" + date + "\",\"observed_at\":\"" + date +
                "\",\"radius_m\":30,\"status\":\"ready\",\"npcs\":[" + person +
                ",{\"npc_id\":\"NPC-000002\",\"model_key\":\"0x95460BFDB3907738\",\"model_name\":\"cs_mandy\",\"distance_m\":4.2}" +
                ",{\"npc_id\":\"NPC-000003\",\"model_key\":\"0x2D01873C887F0976\",\"model_name\":\"cs_nicole\",\"distance_m\":12.8}]}");
            File.WriteAllText(latest, "{\"schema_version\":1,\"session_id\":\"" + date + "\",\"observed_at\":\"" + date +
                "\",\"captured_at\":\"" + date + "\",\"target_source\":\"aim_lock\",\"live\":true,\"outfit_status\":\"captured\"," +
                "\"outfit_id\":\"0x31979DC0\",\"appearance_status\":\"captured\",\"appearance_source\":\"metaped_live\",\"appearance_items\":[" +
                "{\"kit\":\"0xCC0BA891\",\"state\":null,\"category\":\"0x378AD10C\",\"pack\":\"0xAB010208\"," +
                "\"raw_key\":\"0x91A80BCC080201AB11040FFF\"}," +
                "{\"kit\":\"0x999E33C4\",\"state\":\"0x44E21C90\",\"category\":\"0x864B03AE\"}," +
                "{\"item_id\":\"0x6970846A\",\"state\":null,\"category\":null,\"kind\":\"part\"}]," + person.Substring(1));
            using (var window = new MainWindow(fixture)) return window.RenderFixture(output);
        } finally {
            File.Delete(latest);
            File.Delete(nearby);
            Directory.Delete(fixture);
        }
    }

    private static bool Test()
    {
        const string capture =
            "{\"schema_version\":1,\"session_id\":\"2026-12-13T14:01:01.100Z\",\"npc_id\":\"NPC-000001\",\"model_key\":\"0x95460bfdb3907738\"," +
            "\"captured_at\":\"2026-12-13T14:01:02Z\",\"observed_at\":\"2026-12-13T14:01:02Z\",\"live\":true,\"appearance_status\":\"captured\"," +
            "\"appearance_items\":[{\"kit\":\"0xCC0BA891\",\"state\":\"0x44E21C90\",\"category\":\"0x378AD10C\"}]}";
        Person first = Snapshots.Capture(capture);
        if (first == null || first.Key != "0x95460BFDB3907738" || !first.Live || first.Kits.Count != 1 ||
            first.Kits[0].Name != "头部套件" || !Snapshots.Fresh(first.Observed, first.Captured.AddSeconds(2)) ||
            Snapshots.Fresh(first.Observed, first.Captured.AddSeconds(6)) ||
            Snapshots.Capture(capture.Replace("0x95460bfdb3907738", "0xB3907738")) != null ||
            Snapshots.Capture("{broken") != null)
            return false;
        if (!MainWindow.Describe(first).Contains("旧版采集记录")) return false;
        const string newHead = "\"appearance_source\":\"metaped_live\",\"appearance_parts_complete\":false," +
            "\"appearance_items\":[{\"kit\":\"0xCC0BA891\",\"category\":\"0x378AD10C\",\"state\":null," +
            "\"pack\":\"0xAB010208\",\"raw_key\":\"0x91a80bcc080201ab11040fff\"}," +
            "{\"item_id\":\"0x00123456\",\"category\":null,\"kind\":\"part\"}]}";
        Person repaired = Snapshots.Capture(capture.Substring(0, capture.IndexOf("\"appearance_items\"", StringComparison.Ordinal)) + newHead);
        if (repaired == null || repaired.Kits.Count != 2 || repaired.Kits[0].State != null ||
            repaired.Kits[0].Pack != "0xAB010208" || repaired.Kits[0].RawKey != "0x91A80BCC080201AB11040FFF" ||
            repaired.Kits[1].ItemId != "0x00123456" || repaired.Kits[1].Key != null || !repaired.PartsIncomplete)
            return false;
        string detail = MainWindow.Describe(repaired);
        if (!detail.Contains("目标实时衣柜") || !detail.Contains("部分散件未读") || !detail.Contains("状态 未知") ||
            !detail.Contains("0x91A80BCC080201AB11040FFF") || !detail.Contains("0x00123456")) return false;
        Person failed = Snapshots.Capture(capture.Replace("\"captured\",\"appearance_items\"",
            "\"unavailable\",\"appearance_error\":\"target_changed\",\"appearance_message\":\"请重新锁定。\",\"appearance_items\""));
        if (failed == null || failed.Kits.Count != 0 || !MainWindow.Describe(failed).Contains("请重新锁定。")) return false;
        const string nearby =
            "{\"schema_version\":1,\"session_id\":\"test\",\"status\":\"ready\",\"npcs\":[" +
            "{\"npc_id\":\"NPC-000002\",\"model_key\":\"0x95460BFDB3907738\",\"distance_m\":10}," +
            "{\"npc_id\":\"NPC-000001\",\"model_key\":\"0x95460BFDB3907738\",\"distance_m\":3}]}";
        Nearby scan = Snapshots.Scan(nearby);
        if (scan == null || scan.People.Count != 2 || scan.People[0].Id != "NPC-000001" ||
            scan.People[0].Identity == scan.People[1].Identity) return false;
        string fixture = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "viewer-test-" + Guid.NewGuid().ToString("N"));
        string file = Path.Combine(fixture, "request.txt");
        string radius = Path.Combine(fixture, "radius.txt");
        Directory.CreateDirectory(fixture);
        try {
            string token = Snapshots.WriteRequest(fixture, first);
            string next = Snapshots.WriteRequest(fixture, first);
            string expected = String.Join("\n", new[] {first.Session, first.Id, first.Key, next, ""});
            if (token == next || next.Length != 32 ||
                !File.ReadAllBytes(file).SequenceEqual(Encoding.UTF8.GetBytes(expected)) ||
                Snapshots.ReadRadius(fixture) != Snapshots.DefaultRadius) return false;
            Snapshots.WriteRadius(fixture, Snapshots.MinRadius);
            if (Snapshots.ReadRadius(fixture) != 1 || File.ReadAllText(radius) != "1\n") return false;
            Snapshots.WriteRadius(fixture, Snapshots.MaxRadius);
            if (Snapshots.ReadRadius(fixture) != 100 || File.ReadAllText(radius) != "100\n") return false;
            foreach (int invalid in new[] {0, 101}) {
                try { Snapshots.WriteRadius(fixture, invalid); return false; }
                catch (ArgumentOutOfRangeException) { }
            }
            if (Snapshots.ReadRadius(fixture) != 100) return false;
            File.WriteAllText(radius, "01\n");
            return Snapshots.ReadRadius(fixture) == Snapshots.DefaultRadius;
        } finally {
            File.Delete(file);
            File.Delete(radius);
            Directory.Delete(fixture);
        }
    }
}
