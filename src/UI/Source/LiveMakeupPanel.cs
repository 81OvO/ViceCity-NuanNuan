#if !STUDIO_PROTECTION_ONLY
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
    internal event Action AvailabilityChanged;
    private readonly LookPanel looks;
    internal void AcceptLook(NpcLook look)
    {
        looks.AcceptLook(look);
        if (connection == null || !connection.Waiting) notice = null;
        RefreshGame();
    }
    private readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer { Interval = 250 };
    private readonly ComboBox picker = new ComboBox { Width = 1, DropDownStyle = ComboBoxStyle.DropDownList,
        Anchor = AnchorStyles.Left | AnchorStyles.Right, MaxDropDownItems = 14, AccessibleName = "原生套妆", Margin = Padding.Empty };
    private readonly Button apply = MakeupPage.ActionButton("立即试妆");
    private readonly Button restore = MakeupPage.ActionButton("恢复试妆前妆容");
    private readonly Label feedback = MakeupPage.Caption("");
    private readonly ToolTip tips = new ToolTip();
    private LiveMakeupConnection connection;
    private LiveMakeupStatus observed;
    private ulong reconnectAt;
    private string sentName;
    private string notice;

    internal LiveMakeupPanel(string gamePath)
    {
        this.gamePath = gamePath;
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        Dock = DockStyle.Fill;
        Margin = Padding.Empty;
        var layout = MakeupPage.Rows(3, 100);
        layout.Padding = StudioTheme.Pad(16, 12, 16, 12);
        var heading = MakeupPage.Rows(1, 0, 100);
        heading.Controls.Add(MakeupPage.Heading("游戏内试妆"), 0, 0);
        feedback.Margin = Padding.Empty;
        heading.Controls.Add(feedback, 1, 0);
        layout.Controls.Add(heading, 0, 0);

        looks = new LookPanel(Path.Combine(Path.GetDirectoryName(gamePath), "人物工作台", "妆容收藏"), SendLook);
        layout.Controls.Add(looks, 0, 1);
        var actions = MakeupPage.Rows(1, 0, 100, 0, 0);
        actions.Margin = StudioTheme.Pad(0, 8, 0, 0);
        apply.Tag = "primary";
        actions.Controls.Add(MakeupPage.Caption("原生套妆"), 0, 0);
        actions.Controls.Add(picker, 1, 0);
        actions.Controls.Add(apply, 2, 0);
        actions.Controls.Add(restore, 3, 0);
        layout.Controls.Add(actions, 0, 2);
        SizeChanged += delegate { feedback.MaximumSize = new Size(Math.Max(StudioTheme.Px(125), Width - StudioTheme.Px(160)), 0); };
        Controls.Add(layout);

        picker.FormattingEnabled = true;
        picker.Format += delegate(object sender, ListControlConvertEventArgs args) {
            var choice = args.ListItem as LiveMakeupChoice;
            if (choice != null) args.Value = choice.Number.ToString("D2") + "  " + choice.Name;
        };
        picker.Items.Add("选择原生套妆…");
        picker.Items.AddRange(LiveMakeupChoice.Load());
        picker.SelectedIndex = 0;
        picker.SelectedIndexChanged += delegate {
            tips.SetToolTip(picker, picker.SelectedItem.ToString());
            UpdateButtons();
        };
        picker.DropDown += delegate {
            int textWidth = picker.Items.Cast<object>().Max(choice => TextRenderer.MeasureText(picker.GetItemText(choice), picker.Font).Width);
            picker.DropDownWidth = Math.Min(Screen.FromControl(this).WorkingArea.Width, Math.Max(picker.Width, textWidth + StudioTheme.Px(32)));
        };
        apply.Click += delegate { Send(LiveMakeupOperation.Apply, picker.SelectedItem as LiveMakeupChoice); };
        restore.Click += delegate { Send(LiveMakeupOperation.Restore, null); };
        timer.Tick += delegate { RefreshGame(); };
        VisibleChanged += delegate { UpdateTimer(); };
        feedback.Text = "可先选妆。连接游戏后再点试妆。";
        UpdateButtons();
    }

    private void UpdateTimer()
    {
        if (Visible) {
            timer.Start();
            RefreshGame();
        } else if (connection == null || !connection.Waiting) timer.Stop();
    }

    private void RefreshGame()
    {
        ulong now = LiveMakeupConnection.GetTickCount64();
        if (connection == null && now < reconnectAt) return;
        LiveMakeupStatus before = observed;
        LiveMakeupResult? completed = null;
        try {
            if (connection == null) connection = LiveMakeupConnection.Open(gamePath);
            completed = connection.Poll(now);
            LiveMakeupStatus current = connection.ReadStatus(now, observed);
            if (observed != null && observed.Ready) {
                if (!current.Ready) notice = null;
                else if (!observed.SameTarget(current)) notice = "试妆对象已变化。请确认当前角色再试妆。";
                else if (observed.CanRestore && !current.CanRestore && !connection.Waiting)
                    notice = "游戏内当前妆容已接管。";
            }
            observed = current;
            if (completed.HasValue) notice = Describe(completed.Value, sentName, current.Ready && current.CanRestore);
            if (connection.Waiting) {
                string action = sentName == null ? "已提交还原请求。" : "已提交「" + sentName + "」。";
                feedback.Text = action + "请切回游戏等待确认。";
            } else {
                string status = DescribeAvailability(current);
                feedback.Text = notice == null ? status : current.Ready && !current.QueueOnly ? notice : notice + " " + status;
                if (!Visible) timer.Stop();
            }
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            bool waiting = connection != null && connection.Waiting;
            Disconnect();
            reconnectAt = now + 1000;
            if (completed.HasValue) notice = Describe(completed.Value, sentName);
            else if (waiting) notice = "无法确认本次试妆结果。";
            else if (observed != null) notice = null;
            observed = null;
            string reason = error.Message == "未找到从当前目录启动的游戏。"
                ? "未连接游戏。可先选妆，进入游戏后再点试妆。" : error.Message;
            feedback.Text = notice == null ? reason : notice + " " + reason;
            if (!Visible) timer.Stop();
        }
        UpdateButtons();
        if (before == null ? observed != null : observed == null || before.Session != observed.Session || before.Ready != observed.Ready) {
            Action changed = AvailabilityChanged;
            if (changed != null) changed();
        }
    }

    private void SendLook(NpcLook look, bool stepping)
    {
        if (connection == null || observed == null || !observed.Ready || connection.Waiting) return;
        try {
            connection.SendLook(observed, look, LiveMakeupConnection.GetTickCount64(), stepping);
            sentName = look.Name + " · " + look.Scope;
            notice = null;
            RefreshGame();
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            notice = error.Message;
            feedback.Text = notice;
            UpdateButtons();
        }
    }

    private void Send(LiveMakeupOperation operation, LiveMakeupChoice choice)
    {
        if (connection == null || observed == null || !observed.Ready ||
            (operation == LiveMakeupOperation.Apply && choice == null)) return;
        try {
            connection.Send(observed, operation, choice == null ? 0 : choice.Hash, LiveMakeupConnection.GetTickCount64());
            sentName = choice == null ? null : choice.Name + "（" + choice.Number.ToString("D2") + "）";
            notice = null;
            RefreshGame();
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            notice = error.Message;
            feedback.Text = notice;
            UpdateButtons();
        }
    }

    private void UpdateButtons()
    {
        bool waiting = connection != null && connection.Waiting;
        bool ready = connection != null && observed != null && observed.Ready && !waiting;
        bool queueOnly = ready && observed.QueueOnly;
        looks.SetReady(ready, waiting, queueOnly);
        picker.Enabled = !waiting;
        apply.Text = queueOnly ? "提交试妆" : "立即试妆";
        apply.Enabled = ready && picker.SelectedItem is LiveMakeupChoice;
        restore.Enabled = ready && observed.CanRestore;
    }

    internal bool CanClose()
    {
        if (connection == null || connection.CancelBeforeClose()) return true;
        feedback.Text = "游戏正在确认试妆操作。收到结果后即可关闭工作台。";
        return false;
    }

    private static string DescribeAvailability(LiveMakeupStatus status)
    {
        switch (status.Capability) {
            case -1: return "游戏的当前版本无法提供原生试妆接口。";
            case -2: return "实时试妆需要 Studio。请检查工作台组件是否安装完整。";
            case 0: return "实时换妆组件正在初始化。";
            case 1:
                if (status.QueueOnly) return "可先选妆。提交后请在 15 秒内切回游戏并恢复操控。";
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
            case LiveMakeupResult.Applied: return "已在游戏中应用「" + name + "」。";
            case LiveMakeupResult.Restored: return "已在游戏中还原试妆前的妆容。";
            case LiveMakeupResult.AlreadySelected: return "游戏内已是「" + name + "」。";
            case LiveMakeupResult.NoRestorePoint: return "当前没有可用的试妆前状态。";
            case LiveMakeupResult.NotReady: return "游戏暂无法换妆。可在角色可操控时重试。";
            case LiveMakeupResult.TargetChanged: return "试妆对象已变化。请确认当前角色后重试。";
            case LiveMakeupResult.Expired: return "本次试妆请求已过期。";
            case LiveMakeupResult.Duplicate: return "游戏已处理过这次试妆请求。";
            case LiveMakeupResult.Invalid: return "游戏未接受该套妆或试妆请求。";
            case LiveMakeupResult.MissingLayer: return "所选妆层在当前角色上不可用。";
            case LiveMakeupResult.MissingDonor: return "妆容来源资源未能加载。";
            case LiveMakeupResult.LoadFailed: return "套妆加载失败。游戏保留尝试前的妆容。";
            case LiveMakeupResult.WardrobeChanged: return "游戏衣柜已接管当前妆容。";
            case LiveMakeupResult.Reverted: return "游戏未确认套妆，已恢复尝试前的妆容。";
            case LiveMakeupResult.Unconfirmed: return name != null && canRestore
                ? "衣柜有变化，可尝试恢复试妆前妆容。"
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
#endif
