using System;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Security;
using System.Threading;
using System.Windows.Forms;

internal sealed class LiveMakeupPanel : UserControl
{
    private readonly string gamePath;
    private readonly Func<ulong> clock;
    private readonly NativeMakeupQueue nativeQueue = new NativeMakeupQueue();
    private readonly LookPanel looks;
    internal void AcceptLook(NpcLook look)
    {
        if (nativeQueue.Cancel()) notice = "已切换到抓取妆容，原生套妆排队已取消。";
        else if (connection == null || !connection.Waiting) notice = null;
        looks.AcceptLook(look);
        RefreshGame();
    }
    private readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer { Interval = 250 };
    private readonly ComboBox picker = new ComboBox { Width = 1, DropDownStyle = ComboBoxStyle.DropDownList,
        Anchor = AnchorStyles.Left | AnchorStyles.Right, MaxDropDownItems = 14, AccessibleName = "原生套妆", Margin = Padding.Empty };
    private readonly MakeupCatalogChoice[] catalog = MakeupCatalogChoice.Load();
    private readonly TextBox catalogSearch = new TextBox { AccessibleName = "搜索原生套妆",
        Dock = DockStyle.Fill, Width = 1, Margin = Padding.Empty };
    private readonly Button clearCatalogSearch = MakeupPage.ActionButton("清空搜索");
    private readonly Label catalogCount = MakeupPage.Caption("");
    private bool rebuildingCatalog;
    private readonly Button apply = MakeupPage.ActionButton("试用原生套妆");
    private readonly Button restore = MakeupPage.ActionButton("恢复试妆前妆容");
    private readonly Button cancelNative = MakeupPage.ActionButton("取消排队");
    private readonly Label feedback = MakeupPage.Caption("");
    private readonly ToolTip tips = new ToolTip();
    private LiveMakeupConnection connection;
    private LiveMakeupStatus observed;
    private readonly MakeupTrialGate trial = new MakeupTrialGate();
    private ulong reconnectAt;
    private string sentName;
    private string notice;
    private string failure;

    internal LiveMakeupPanel(string gamePath, string favorites, Func<ulong> clock = null)
    {
        this.gamePath = gamePath;
        this.clock = clock ?? LiveMakeupConnection.GetTickCount64;
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        Dock = DockStyle.Fill;
        Margin = Padding.Empty;
        var layout = MakeupPage.Rows(4, 100);
        layout.Padding = StudioTheme.Pad(16, 12, 16, 12);
        var heading = MakeupPage.Rows(1, 0, 100, 0);
        heading.Controls.Add(MakeupPage.Heading("游戏内试妆"), 0, 0);
        feedback.AccessibleName = "实时试妆状态";
        feedback.Margin = StudioTheme.Pad(0, 3, 0, 4);
        feedback.AutoSize = false;
        feedback.Dock = DockStyle.Fill;
        feedback.TextAlign = ContentAlignment.TopLeft;
        feedback.MinimumSize = new Size(0, StudioTheme.Px(64));
        feedback.Height = feedback.MinimumSize.Height;
        heading.Controls.Add(restore, 2, 0);
        tips.SetToolTip(restore, "还原本轮首次试妆前的妆容。抓取妆层和原生套妆共用此恢复入口。");
        layout.Controls.Add(heading, 0, 0);
        layout.RowStyles[1] = new RowStyle(SizeType.Absolute, StudioTheme.Px(71));
        layout.Controls.Add(feedback, 0, 1);

        looks = new LookPanel(favorites, SendLook);
        layout.Controls.Add(looks, 0, 2);
        var native = MakeupPage.Rows(3, 100);
        native.AccessibleName = "原生套妆目录";
        native.BackColor = StudioTheme.Canvas;
        native.Margin = StudioTheme.Pad(0, 10, 0, 0);
        native.Padding = StudioTheme.Pad(10, 7, 10, 7);
        native.Controls.Add(MakeupPage.Heading("原生套妆"), 0, 0);
        var search = MakeupPage.Rows(1, 0, 100, 0, 0);
        search.Margin = StudioTheme.Pad(0, 4, 0, 5);
        search.Controls.Add(MakeupPage.Caption("搜索名称／编号"), 0, 0);
        search.Controls.Add(catalogSearch, 1, 0);
        search.Controls.Add(clearCatalogSearch, 2, 0);
        search.Controls.Add(catalogCount, 3, 0);
        native.Controls.Add(search, 0, 1);
        var actions = MakeupPage.Rows(1, 0, 100, 0, 0);
        apply.Tag = "primary";
        actions.Controls.Add(MakeupPage.Caption("试妆套装"), 0, 0);
        actions.Controls.Add(picker, 1, 0);
        actions.Controls.Add(apply, 2, 0);
        actions.Controls.Add(cancelNative, 3, 0);
        native.Controls.Add(actions, 0, 2);
        tips.SetToolTip(apply, "此按钮只试用原生目录中的一整套妆，不应用上方抓取的 NPC 妆层。");
        layout.Controls.Add(native, 0, 3);
        ReserveButtonCaption(apply, "排队试用原生套妆");
        Controls.Add(layout);

        picker.FormattingEnabled = true;
        picker.Format += delegate(object sender, ListControlConvertEventArgs args) {
            var choice = args.ListItem as MakeupCatalogChoice;
            if (choice != null) args.Value = choice.Number.ToString("D2") + "  " + NativeName(choice);
        };
        picker.SelectedIndexChanged += delegate {
            if (rebuildingCatalog) return;
            tips.SetToolTip(picker, picker.SelectedItem == null ? null : picker.SelectedItem.ToString());
            UpdateButtons();
        };
        catalogSearch.TextChanged += delegate { RebuildCatalog(); };
        clearCatalogSearch.Click += delegate { catalogSearch.Clear(); catalogSearch.Focus(); };
        RebuildCatalog();
        picker.DropDown += delegate {
            int textWidth = picker.Items.Cast<object>().Max(choice => TextRenderer.MeasureText(picker.GetItemText(choice), picker.Font).Width);
            picker.DropDownWidth = Math.Min(Screen.FromControl(this).WorkingArea.Width, Math.Max(picker.Width, textWidth + StudioTheme.Px(32)));
        };
        apply.Click += delegate { QueueNative(picker.SelectedItem as MakeupCatalogChoice); };
        restore.Click += delegate { SendRestore(); };
        cancelNative.Click += delegate {
            if (nativeQueue.Cancel()) notice = "已取消本地排队，未向游戏发送试妆请求。";
            RefreshGame();
        };
        timer.Tick += delegate { RefreshGame(); };
        feedback.Text = "可先选妆。连接游戏后再点试妆。";
        UpdateButtons();
    }

    internal static void ReserveButtonCaption(Button button, string longest)
    {
        string current = button.Text;
        button.Text = longest;
        Size preferred = button.GetPreferredSize(Size.Empty);
        button.Text = current;
        button.MinimumSize = preferred;
    }

    private static string NativeName(MakeupCatalogChoice choice)
    {
        return choice.EnglishName.Length == 0 ? "未命名 · 0x" + choice.Hash.ToString("X8") : choice.Name;
    }

    private void RebuildCatalog()
    {
        string query = catalogSearch.Text.Trim();
        var selected = picker.SelectedItem as MakeupCatalogChoice;
        var visible = catalog.Where(choice => query.Length == 0 ||
            choice.Number.ToString("D2").IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0 ||
            NativeName(choice).IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0 ||
            choice.EnglishName.IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0 ||
            ("0x" + choice.Hash.ToString("X8")).IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0).ToArray();
        rebuildingCatalog = true;
        picker.BeginUpdate();
        try {
            picker.Items.Clear();
            picker.Items.Add(visible.Length == 0 ? "没有匹配的套妆" : "选择原生套妆…");
            picker.Items.AddRange(visible);
            picker.SelectedIndex = selected != null && visible.Contains(selected) ? picker.Items.IndexOf(selected) : 0;
        } finally {
            picker.EndUpdate();
            rebuildingCatalog = false;
        }
        tips.SetToolTip(picker, picker.SelectedItem == null ? null : picker.SelectedItem.ToString());
        catalogCount.Text = visible.Length + " / " + catalog.Length + " 套";
        UpdateButtons();
    }

    internal void SetPageVisible(bool visible)
    {
        if (visible) {
            timer.Start();
            RefreshGame();
        } else {
            if (nativeQueue.Cancel()) {
                notice = "已离开妆容页，原生套妆排队已取消。";
                UpdateButtons();
            }
            if (connection == null || !connection.Waiting) timer.Stop();
        }
    }

    private void RefreshGame()
    {
        ulong now = clock();
        if (connection == null && now < reconnectAt) return;
        LiveMakeupResult? completed = null;
        try {
            if (connection == null) connection = LiveMakeupConnection.Open(gamePath);
            completed = connection.Poll(now);
            LiveMakeupStatus current = connection.ReadStatus(now, observed);
            if (observed != null && observed.Ready) {
                if (!current.Ready) notice = null;
                else if (!observed.SameTarget(current)) notice = "试妆对象已变化。请确认当前角色再试妆。";
                else if (observed.RequestMarker != current.RequestMarker && !connection.Waiting)
                    notice = "试妆请求已变化，请核对当前妆容。";
                else if (observed.CanRestore && !current.CanRestore && !connection.Waiting)
                    notice = "游戏内当前妆容已接管。";
            }
            trial.Observe(current, completed);
            observed = current;
            if (completed.HasValue) RecordResult(completed.Value, trial.Confirmed, current.Ready && current.CanRestore);
            AdvanceNative(current, clock());
            if (nativeQueue.Waiting) {
                string progress = current.QueueOnly || (now > current.HeartbeatStamp && now - current.HeartbeatStamp > NativeMakeupQueue.MaxSampleGap)
                    ? "请切回游戏，恢复操控。" : "正在确认角色可持续操控。";
                feedback.Text = "「" + nativeQueue.Name + "」尚未发给游戏。" + progress + "稳定 1.1 秒后提交，最多等 15 秒。状态停更超过 5 秒需重新确认。";
            } else if (connection.Waiting) {
                string action = sentName == null ? "已提交还原请求。" : "已提交「" + sentName + "」。";
                feedback.Text = action + "请切回游戏等待确认。接收等待上限为 15 秒，状态停更超过 5 秒需重新确认。";
            } else {
                string status = DescribeAvailability(current);
                string message = notice == null ? status : current.Ready && !current.QueueOnly ? notice : notice + " " + status;
                if (failure != null) message = failure + (current.Ready && !current.QueueOnly ? "" : " " + status);
                if (current.Ready && trial.Guidance != null) message += " " + trial.Guidance;
                if (feedback.Text != message) feedback.Text = message;
                if (!Visible) timer.Stop();
            }
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            bool waiting = connection != null && connection.Waiting;
            bool canceled = nativeQueue.Cancel();
            trial.Lost();
            Disconnect();
            reconnectAt = now + 1000;
            if (canceled) failure = "连接中断，已取消本地排队；未发送。";
            else if (completed.HasValue) RecordResult(completed.Value, false, false);
            else if (waiting) failure = "无法确认本次试妆结果。";
            else if (observed != null) notice = null;
            observed = null;
            string reason = error.Message == "未找到从当前目录启动的游戏。"
                ? "未连接游戏。可先选妆，进入游戏后再点试妆。" : error.Message;
            feedback.Text = (failure ?? notice) == null ? reason : (failure ?? notice) + " " + reason;
            if (!Visible) timer.Stop();
        }
        if (tips.GetToolTip(feedback) != feedback.Text) tips.SetToolTip(feedback, feedback.Text);
        UpdateButtons();
    }

    private void RecordResult(LiveMakeupResult result, bool confirmed, bool canRestore)
    {
        bool positive = result == LiveMakeupResult.Applied || result == LiveMakeupResult.Restored ||
            result == LiveMakeupResult.AlreadySelected;
        notice = positive && !confirmed ? "回执与当前角色或恢复状态不符，无法确认本次结果。" :
            Describe(result, sentName, canRestore);
        failure = positive && confirmed ? null : notice;
    }

    private void SendLook(NpcLook look, bool stepping)
    {
        if (connection == null || observed == null || !observed.Ready || connection.Waiting || nativeQueue.Waiting) return;
        try {
            ulong now = clock();
            MakeupTrialMode kind = look.Overlay ? MakeupTrialMode.Pieces : MakeupTrialMode.Whole;
            if (!CheckTrial(kind, false, now)) return;
            connection.SendLook(observed, look, now, stepping, true);
            trial.Submitted(kind, connection.PendingMarker);
            sentName = look.Name + " · " + (look.Overlay ? String.Join("、", look.Layers.Select(x => x.Label)) : "整妆");
            notice = null;
            RefreshGame();
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            failure = notice = error.Message;
            feedback.Text = notice;
            UpdateButtons();
        }
    }

    private void QueueNative(MakeupCatalogChoice choice)
    {
        if (choice == null || nativeQueue.Waiting || connection == null || observed == null || !observed.Ready) return;
        try {
            ulong now = clock();
            if (!CheckTrial(MakeupTrialMode.Whole, false, now) || !nativeQueue.Start(choice, observed, now)) return;
            notice = null;
            timer.Start();
            RefreshGame();
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            nativeQueue.Cancel();
            failure = notice = error.Message;
            feedback.Text = notice;
            UpdateButtons();
        }
    }

    private void AdvanceNative(LiveMakeupStatus current, ulong now)
    {
        if (!nativeQueue.Waiting) return;
        MakeupCatalogChoice choice;
        switch (nativeQueue.Advance(current, trial.CanPreview(MakeupTrialMode.Whole, current),
                                    connection.Waiting, now, out choice)) {
            case NativeWait.Expired:
                failure = notice = "本地排队已满 15 秒，未向游戏发送试妆请求。";
                return;
            case NativeWait.TargetChanged:
                failure = notice = "对象或会话已变化，本地排队已取消，未发送。";
                return;
            case NativeWait.Blocked:
                failure = notice = "角色状态中断或试妆条件已变，已取消排队。确认角色后请重新点击试用。";
                return;
            case NativeWait.Pending: return;
        }
        try {
            // Existing stepping/strict checks still refuse a pause or state change under the writer lock.
            connection.Send(current, LiveMakeupOperation.Apply, choice.Hash, now, null, true, true);
            trial.Submitted(MakeupTrialMode.Whole, connection.PendingMarker);
            sentName = NativeName(choice) + "（" + choice.Number.ToString("D2") + "）";
            notice = null;
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            failure = notice = "已取消本地排队，不会自动重试。 " + error.Message;
        }
    }

    private void SendRestore()
    {
        if (nativeQueue.Cancel()) notice = "已为恢复取消本地排队，套妆未发送。";
        if (connection == null || observed == null || !observed.Ready) return;
        try {
            ulong now = clock();
            if (!CheckTrial(MakeupTrialMode.Whole, true, now)) return;
            connection.Send(observed, LiveMakeupOperation.Restore, 0, now, null, false, true);
            trial.Submitted(MakeupTrialMode.Whole, connection.PendingMarker, true);
            sentName = null;
            notice = null;
            RefreshGame();
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            failure = notice = error.Message;
            feedback.Text = notice;
            UpdateButtons();
        }
    }

    private bool CheckTrial(MakeupTrialMode requested, bool restoring, ulong now)
    {
        if (connection == null || connection.Waiting) return false;
        failure = null;
        var latest = connection.ReadStatus(now, observed);
        bool same = latest.SameTarget(observed);
        bool unchanged = latest.RequestMarker == observed.RequestMarker && latest.CanRestore == observed.CanRestore;
        trial.Observe(latest);
        observed = latest;
        if (same && unchanged && (restoring ? trial.CanRestore(latest) : trial.CanPreview(requested, latest))) return true;
        failure = notice = "未提交。" + (!same ? "试妆对象已变化，请重新确认角色。" :
            !unchanged ? "试妆状态已变化，请确认后重试。" : trial.Guidance ?? "当前无法开始试妆。");
        feedback.Text = notice;
        UpdateButtons();
        return false;
    }

    private void UpdateButtons()
    {
        bool waiting = connection != null && connection.Waiting;
        bool ready = connection != null && observed != null && observed.Ready && !waiting;
        bool queueOnly = ready && observed.QueueOnly;
        bool partsReady = ready && trial.CanPreview(MakeupTrialMode.Pieces, observed);
        bool wholeReady = ready && trial.CanPreview(MakeupTrialMode.Whole, observed);
        bool localWaiting = nativeQueue.Waiting;
        looks.SetReady(ready && !localWaiting, waiting || localWaiting, queueOnly, partsReady, wholeReady);
        picker.Enabled = !waiting && !localWaiting;
        catalogSearch.Enabled = !waiting && !localWaiting;
        clearCatalogSearch.Enabled = !waiting && !localWaiting && catalogSearch.Text.Length != 0;
        apply.Text = localWaiting ? "等待稳定中…" : queueOnly ? "排队试用原生套妆" : "试用原生套妆";
        apply.Enabled = !localWaiting && wholeReady && picker.SelectedItem is MakeupCatalogChoice;
        cancelNative.Enabled = localWaiting;
        restore.Enabled = ready && trial.CanRestore(observed);
    }

    internal bool CanClose()
    {
        nativeQueue.Cancel();
        UpdateButtons();
        if (connection == null) return true;
        bool waiting = connection.Waiting;
        if (connection.CancelBeforeClose()) {
            if (waiting) trial.Lost();
            return true;
        }
        feedback.Text = "游戏正在确认试妆操作。收到结果后即可关闭工作台。";
        return false;
    }

    private static string DescribeAvailability(LiveMakeupStatus status)
    {
        switch (status.Capability) {
            case -1: return "游戏的当前版本无法提供原生试妆接口。";
            case -2: return "独立运行库暂不能试妆，请检查版本和运行状态。";
            case 0: return "实时换妆组件正在初始化。";
            case 1:
                if (status.QueueOnly) return "请切回游戏恢复操控。等待上限为 15 秒，状态停更超过 5 秒需重新确认角色。";
                if (status.Ready) return "已连接。使用镜子或在店内换妆后，以游戏内的选择为准。";
                switch (status.Reason) {
                    case 0: return "可先选妆。请切回游戏，确认已能操控露西亚。";
                    case 1: return "尚未找到玩家。可先选妆，请等游戏载入。";
                    case 2: return "角色尚未载入。可先选妆。";
                    case 3: return "当前未识别到露西亚。可先选妆，操控露西亚后再试。";
                    case 4: return "未找到当前角色的衣柜。可先选妆。";
                    case 5: return "正在切换角色。可先选妆，切换完成后再试。";
                    case 6: return "游戏画面正在淡出。请等画面恢复后再试妆。";
                    case 7: return "游戏正在加载。可先选妆。";
                    case 8: return "无法确认玩家身份。请切回游戏操控露西亚。";
                    case 9: return "当前不在游玩中。可先选妆，进入游戏后再试。";
                    case 10: return "角色暂不可控。可先选妆，请切回游戏恢复操控。";
                    case 11: return "角色已死亡。可先选妆，重生后再试。";
                    case 12: return "衣柜尚未就绪。可先选妆。";
                    case 13: return "未能读取角色衣柜。请切回游戏稍后再试。";
                    case 14: return "外观组件尚未就绪。可先选妆。";
                    case 15: return "游戏返回的角色数据无效。请切回游戏后再试。";
                    case 16: return "当前游戏版本或角色组件不支持试妆。";
                    case 17: return "游戏正在处理另一条试妆请求。";
                    case 18: return "剧情镜头正在播放。可先选妆，结束后再试。";
                    default: return "未识别的角色状态。可先选妆，请检查试妆组件版本。";
                }
            default: return "游戏返回了未知的实时换妆状态。";
        }
    }

    internal static string Describe(LiveMakeupResult result, string name, bool canRestore = false)
    {
        switch (result) {
            case LiveMakeupResult.Applied: return "游戏返回已应用「" + name + "」。仅确认衣柜数据，请在画面中核对。";
            case LiveMakeupResult.Restored: return "游戏返回已恢复试妆前妆容；请在画面中核对。";
            case LiveMakeupResult.AlreadySelected: return "「" + name + "」与当前妆层一致，未重写妆层。" +
                (canRestore ? "可恢复试妆前显示。" : "");
            case LiveMakeupResult.NoRestorePoint: return "当前没有可用的试妆前状态。";
            case LiveMakeupResult.NotReady: return "游戏暂无法换妆。可在角色可操控时重试。";
            case LiveMakeupResult.TargetChanged: return "试妆对象已变化。请确认当前角色后重试。";
            case LiveMakeupResult.Expired: return "游戏确认试妆请求已过期，未应用。请重新确认角色后再试。";
            case LiveMakeupResult.LocalTimeout: return "工作台等待超时，已撤回未接收的请求。未收到游戏回执。";
            case LiveMakeupResult.Duplicate: return "游戏已处理过这次试妆请求。";
            case LiveMakeupResult.Invalid: return "游戏拒绝了本次请求，未应用。请重新抓取或改选妆容。";
            case LiveMakeupResult.MissingLayer: return "所选妆层不可用，未应用。可改为勾选单个部位再试。";
            case LiveMakeupResult.MissingDonor: return "来源角色资源未能加载，未应用。请靠近来源角色后重试。";
            case LiveMakeupResult.LoadFailed: return "试妆资源加载失败，未应用。请等角色载入后再试。";
            case LiveMakeupResult.WardrobeChanged: return "游戏衣柜已接管当前妆容。";
            case LiveMakeupResult.Reverted: return "游戏未确认套妆，已恢复尝试前的妆容。";
            case LiveMakeupResult.Unconfirmed: return canRestore
                ? "游戏未确认试妆，可恢复试妆前妆容。"
                : "游戏未能确认当前妆容，可在游戏中检查。";
            default: return "当前角色的原生换妆接口不可用。";
        }
    }

    private static bool IsConnectionError(Exception error)
    {
        return error is IOException || error is Win32Exception || error is UnauthorizedAccessException ||
            error is SecurityException || error is WaitHandleCannotBeOpenedException;
    }

    private void Disconnect()
    {
        if (connection != null) connection.Dispose();
        connection = null;
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) {
            timer.Dispose();
            tips.Dispose();
            Disconnect();
        }
        base.Dispose(disposing);
    }

#if STUDIO_TEST
    internal string RefreshFixture()
    {
        RefreshGame();
        return feedback.Text;
    }

    internal void ShowConnectionFixture(LiveMakeupConnection simulated)
    {
        Disconnect();
        reconnectAt = 0;
        connection = simulated;
        RefreshGame();
        picker.SelectedIndex = 2;
        if (!apply.Enabled || picker.Items.Count != 70 || restore.Enabled)
            throw new InvalidOperationException("Online live makeup fixture did not expose 69 choices and the correct actions.");
    }
#endif
}
