using System;
using System.ComponentModel;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Security;
using System.Threading;
using System.Windows.Forms;
using NuanNuanShape;

internal sealed class MakeupGuardStatus
{
    internal readonly bool Active;
    internal readonly uint BlockedCount;
    internal MakeupGuardStatus(bool active, uint blockedCount)
    {
        Active = active;
        BlockedCount = blockedCount;
    }
}

internal sealed class MakeupGuardConnection : IDisposable
{
    private const int Magic = 0x32474D56;
    private const int Version = 2;
    private const int MapSize = 64;
    private const int Control = 20;
    private const int Enabled = 1;
    private const int Ready = 2;
    private const string Changed = "防花妆连接已变化，请确认最新状态后重试。";

    private readonly int processId;
    private readonly ulong created;
    private readonly GameProcess process;
    private readonly string gamePath;
    private readonly MemoryMappedFile mapping;
    private readonly MemoryMappedViewAccessor view;
    private int observed;

    internal static string MapName(int processId, ulong created)
    {
        return @"Local\NuanNuanMakeupGuardV2_" + processId.ToString(CultureInfo.InvariantCulture) + "_"
            + created.ToString("X16", CultureInfo.InvariantCulture);
    }

    internal static MakeupGuardConnection Open(string gamePath)
    {
        GameProcess process = GameProcess.FindUnique(gamePath);
        MemoryMappedFile map = null;
        try {
            ulong created = process.CreationFileTime;
            map = MemoryMappedFile.OpenExisting(MapName(process.Id, created), MemoryMappedFileRights.ReadWrite);
            return new MakeupGuardConnection(process.Id, created, map, process, gamePath);
        } catch {
            if (map != null) map.Dispose();
            process.Dispose();
            throw;
        }
    }

    internal MakeupGuardConnection(int processId, ulong created, MemoryMappedFile mapping, GameProcess process = null, string gamePath = null)
    {
        this.processId = processId;
        this.created = created;
        this.mapping = mapping;
        this.process = process;
        this.gamePath = gamePath;
        view = mapping.CreateViewAccessor(0, MapSize, MemoryMappedFileAccess.ReadWrite);
    }

    private void CheckIdentity()
    {
        if (process != null && process.HasExited) throw new IOException("原游戏进程已退出。");
        if (view.ReadInt32(0) != Magic || view.ReadInt32(4) != Version || view.ReadInt32(8) != processId ||
            view.ReadUInt32(12) != (uint)created || view.ReadUInt32(16) != (uint)(created >> 32))
            throw new IOException("游戏的防花妆接口版本或进程身份不匹配。");
    }

    internal unsafe MakeupGuardStatus ReadStatus()
    {
        observed = 0;
        CheckIdentity();
        byte* pointer = null;
        view.SafeMemoryMappedViewHandle.AcquirePointer(ref pointer);
        try {
            byte* start = pointer + view.PointerOffset;
            int word = Volatile.Read(ref *(int*)(start + Control));
            if ((word & Ready) == 0 || (word & ~3) == 0) throw new IOException(Changed);
            uint count = unchecked((uint)Volatile.Read(ref *(int*)(start + 24)));
            if (word != Volatile.Read(ref *(int*)(start + Control))) throw new IOException(Changed);
            observed = word;
            return new MakeupGuardStatus((word & Enabled) != 0, count);
        }
        finally { view.SafeMemoryMappedViewHandle.ReleasePointer(); }
    }

    internal unsafe void SetRequested(bool enabled)
    {
        if (process != null) {
            using (GameProcess running = GameProcess.FindUnique(gamePath)) {
                if (running.Id != processId || running.CreationFileTime != created) throw new IOException(Changed);
            }
        }
        CheckIdentity();
        int expected = observed;
        if ((expected & Ready) == 0) throw new IOException(Changed);
        int desired = (expected & ~Enabled) | (enabled ? Enabled : 0);
        byte* pointer = null;
        view.SafeMemoryMappedViewHandle.AcquirePointer(ref pointer);
        try {
            // The ready bit, the load generation and the switch share one word.
            // Never write an old click to a revoked or newly loaded runtime.
            if (Interlocked.CompareExchange(ref *(int*)(pointer + view.PointerOffset + Control), desired, expected) != expected)
                throw new IOException(Changed);
            observed = desired;
        }
        finally { view.SafeMemoryMappedViewHandle.ReleasePointer(); }
    }

    public void Dispose()
    {
        view.Dispose();
        mapping.Dispose();
        if (process != null) process.Dispose();
    }
}

internal sealed class MakeupGuardPanel : UserControl
{
    private readonly string gamePath;
    private readonly CheckBox toggle = new CheckBox { Text = "内置防花妆（实验）", Enabled = false, AutoSize = true, AutoCheck = false,
        Margin = StudioTheme.Pad(0, 0, 10, 0), Anchor = AnchorStyles.Left };
    private readonly Label feedback = MakeupPage.Caption("");
    private MakeupGuardConnection connection;
    private readonly System.Windows.Forms.Timer refresh = new System.Windows.Forms.Timer { Interval = 1000 };

    internal MakeupGuardPanel(string gamePath)
    {
        this.gamePath = gamePath;
        Dock = DockStyle.Fill;
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        Margin = Padding.Empty;
        refresh.Tick += delegate { RefreshGame(); };
        var layout = MakeupPage.Rows(1, 0, 55, 45);
        layout.Padding = StudioTheme.Pad(16, 8, 16, 8);
        layout.BackColor = StudioTheme.Tint;
        layout.Controls.Add(toggle, 0, 0);
        layout.Controls.Add(feedback, 1, 0);
        var help = MakeupPage.Caption("仅本次游戏有效。已花的妆需重新上妆。");
        help.Anchor = AnchorStyles.Right;
        help.Margin = Padding.Empty;
        layout.Controls.Add(help, 2, 0);
        Controls.Add(layout);
        toggle.Click += delegate { ChangeRequested(!toggle.Checked); };
    }

    internal void SetPageVisible(bool visible)
    {
        refresh.Enabled = visible;
        if (visible) RefreshGame();
        else Disconnect();
    }

    internal void RefreshGame()
    {
        if (!refresh.Enabled) return;
        try {
            if (connection == null) connection = MakeupGuardConnection.Open(gamePath);
            ShowStatus(connection.ReadStatus());
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            Disconnect();
            toggle.Enabled = toggle.Checked = false;
            feedback.Text = "尚未连接内置防花妆。";
        }
    }

    private void ShowStatus(MakeupGuardStatus status)
    {
        toggle.Checked = status.Active;
        feedback.Text = (status.Active ? "已开启" : "已关闭") + "  ·  已拦截 "
            + status.BlockedCount.ToString(CultureInfo.InvariantCulture) + " 次";
        toggle.Enabled = true;
    }

    private void ChangeRequested(bool enabled)
    {
        if (connection == null || !toggle.Enabled) return;
        try {
            connection.SetRequested(enabled);
            ShowStatus(connection.ReadStatus());
        } catch (Exception error) {
            if (!IsConnectionError(error)) throw;
            Disconnect();
            RefreshGame();
            if (toggle.Enabled) feedback.Text = "连接或开关已变化，请确认后重试。";
        }
    }

    private static bool IsConnectionError(Exception error)
    {
        return error is IOException || error is Win32Exception || error is UnauthorizedAccessException || error is SecurityException;
    }

    private void Disconnect()
    {
        if (connection != null) connection.Dispose();
        connection = null;
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) {
            refresh.Dispose();
            Disconnect();
        }
        base.Dispose(disposing);
    }

#if STUDIO_TEST
    internal void CheckStoppedFixture()
    {
        if (refresh.Enabled || connection != null)
            throw new InvalidOperationException("Leaving the makeup page did not release the guard.");
    }

    internal void ShowConnectionFixture(MakeupGuardConnection simulated)
    {
        Disconnect();
        connection = simulated;
        RefreshGame();
        if (!Visible || !refresh.Enabled || !toggle.Checked || !toggle.Enabled)
            throw new InvalidOperationException("Protection fixture did not expose an available, initially on control.");
        ChangeRequested(false);
        if (toggle.Checked) throw new InvalidOperationException("Cannot disable built-in protection.");
        ChangeRequested(true);
        if (!toggle.Checked) throw new InvalidOperationException("Cannot enable built-in protection.");
    }
#endif
}
