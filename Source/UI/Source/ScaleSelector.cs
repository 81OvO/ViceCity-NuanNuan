// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace NuanNuanShape
{
    // Independent from the shape draft, presets and auto-preview timer.
    internal sealed class ScaleSelector : FlowLayoutPanel
    {
        internal const string FileName = "nuannuan-scale.cfg";
        private const decimal Minimum = 0.850m, Maximum = 1.150m, Step = 0.001m;
        private readonly string path, reader;
        // Preserve the entire paste (including line breaks) for validation. A single-line
        // edit or MaxLength=5 can silently turn an invalid paste into a valid prefix.
        private readonly TextBox target = new TextBox { AccessibleName = "整体倍率", Multiline = true,
            WordWrap = false, TextAlign = HorizontalAlignment.Center, Width = StudioTheme.Px(72), Height = StudioTheme.Px(22) };
        private readonly Button minus = new Button { Text = "−", AccessibleName = "减小 0.001", Width = StudioTheme.Px(28), Height = StudioTheme.Px(26) };
        private readonly Button plus = new Button { Text = "+", AccessibleName = "增大 0.001", Width = StudioTheme.Px(28), Height = StudioTheme.Px(26) };
        private readonly ComboBox list = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList,
            AccessibleName = "采集参考", Width = StudioTheme.Px(98), MaxDropDownItems = 10 };
        private readonly Button apply = new Button { Text = "应用倍率", AutoSize = true };
        private readonly Button restore = new Button { Text = "恢复原始", AutoSize = true };
        private readonly Label state = new Label { AutoSize = true, ForeColor = StudioTheme.Accent };
        private string expected, active;

        internal ScaleSelector(string root, ToolTip hints)
        {
            path = Path.GetFullPath(Path.Combine(root, "mods", FileName));
            reader = Path.Combine(root, "NuanNuanNpcReader");
            Dock = DockStyle.Top;
            AutoSize = true;
            AutoSizeMode = AutoSizeMode.GrowAndShrink;
            Padding = StudioTheme.Pad(0, 0, 0, 6);
            var range = new Label { Text = "0.850–1.150，步进 0.001", AutoSize = true, ForeColor = StudioTheme.Muted };
            var note = new Label { Text = "仅供参考　露西亚 0.942　瓦伦蒂娜 1.000　采集值", AutoSize = true, ForeColor = StudioTheme.Muted };
            Controls.AddRange(new Control[] { new Label { Text = "整体倍率", AutoSize = true },
                minus, target, plus, apply, restore, state, range, note, list });
            SetFlowBreak(range, true);
            foreach (Control c in Controls) {
                c.Anchor = AnchorStyles.Left;
                c.Margin = StudioTheme.Pad(0, 2, 10, 2);
            }
            minus.Margin = target.Margin = StudioTheme.Pad(0, 2, 4, 2);
            hints.SetToolTip(target, "输入整数或最多三位小数，例如 1 或 0.97。用 ↑ ↓ 微调，点「应用倍率」保存。");
            hints.SetToolTip(minus, "减小 0.001");
            hints.SetToolTip(plus, "增大 0.001");
            hints.SetToolTip(list, "展开刷新附近和历史采集到的模型倍率。选择参考值不会改变输入。");
            hints.SetToolTip(restore, "停用整体倍率，恢复角色原始尺度。不修改体型草稿和存档。");
            hints.SetToolTip(state, "仅显示已保存的设置。游戏内效果需另行确认。");
            list.DropDown += delegate { Populate(); };
            target.TextChanged += delegate { UpdateActions(); };
            minus.Click += delegate { Adjust(-Step); };
            plus.Click += delegate { Adjust(Step); };
            apply.Click += delegate {
                decimal value;
                if (!TryScale(target.Text, out value)) return;
                string formatted = FormatScale(value);
                if (formatted != active) Save(formatted);
            };
            restore.Click += delegate { Save(null); };
            Reload();
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (target.Focused) {
                if (keyData == Keys.Enter) return true; // The form's default button saves the separate shape draft.
                if (keyData == Keys.Up || keyData == Keys.Down) {
                    Adjust(keyData == Keys.Up ? Step : -Step);
                    return true;
                }
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        private void Populate()
        {
            var selection = list.SelectedItem as string;
            var values = new SortedSet<string>(StringComparer.Ordinal);
            var people = Snapshots.History(Path.Combine(reader, "history.jsonl"));
            var scan = Snapshots.Scan(Snapshots.Read(Path.Combine(reader, "nearby.json"), 1024 * 1024));
            if (scan != null && scan.Status == "ready" && Snapshots.Fresh(scan.Observed, DateTimeOffset.UtcNow))
                people.AddRange(scan.People);
            foreach (var person in people) {
                double? value = person.ModelScale;
                if (value >= (double)Minimum && value <= (double)Maximum)
                    values.Add(value.Value.ToString("0.000", CultureInfo.InvariantCulture));
            }
            list.BeginUpdate();
            try {
                list.Items.Clear();
                list.Items.AddRange(values.Cast<object>().ToArray());
                if (values.Count == 0) list.Items.Add("暂无记录");
                list.SelectedIndex = Math.Max(0, list.Items.IndexOf(selection ?? ""));
            } finally { list.EndUpdate(); }
        }

        private static bool TryScale(string text, out decimal value)
        {
            value = 0;
            if (text.Length != 1 && (text.Length < 3 || text.Length > 5 || text[1] != '.')) return false;
            for (int i = 0; i < text.Length; ++i)
                if (i != 1 && (text[i] < '0' || text[i] > '9')) return false;
            return decimal.TryParse(text, NumberStyles.AllowDecimalPoint, CultureInfo.InvariantCulture, out value) &&
                value >= Minimum && value <= Maximum;
        }

        private static string FormatScale(decimal value)
        {
            return value.ToString("0.000", CultureInfo.InvariantCulture);
        }

        private void Adjust(decimal delta)
        {
            decimal value;
            if (!target.Enabled || !TryScale(target.Text, out value)) return;
            value += delta;
            if (value >= Minimum && value <= Maximum)
                target.Text = FormatScale(value);
        }

        private void UpdateActions()
        {
            decimal value;
            bool valid = TryScale(target.Text, out value);
            minus.Enabled = target.Enabled && valid && value > Minimum;
            plus.Enabled = target.Enabled && valid && value < Maximum;
            apply.Enabled = target.Enabled && valid && FormatScale(value) != active;
            restore.Enabled = target.Enabled && active != null;
            if (target.Enabled)
                state.Text = !valid ? "检查数值与格式" : active == null ? "原始" : "已设 " + active;
        }

        private string Read()
        {
            if (!Directory.Exists(Path.GetDirectoryName(path))) throw new DirectoryNotFoundException();
            for (string p = path; p != null; p = Path.GetDirectoryName(p)) {
                try {
                    if ((File.GetAttributes(p) & FileAttributes.ReparsePoint) != 0) throw new IOException();
                } catch (FileNotFoundException) { if (p != path) throw; }
            }
            try {
                using (var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete)) {
                    var buffer = new byte[14];
                    int count = 0;
                    while (count < buffer.Length) {
                        int n = input.Read(buffer, count, buffer.Length - count);
                        if (n == 0) break;
                        count += n;
                    }
                    if (count == buffer.Length) throw new FormatException();
                    return Encoding.ASCII.GetString(buffer, 0, count);
                }
            } catch (FileNotFoundException) { return null; }
        }

        internal void Reload()
        {
            active = null;
            try {
                expected = Read();
                if (expected != null) {
                    string line = expected.Replace("\r\n", "\n");
                    if (!line.EndsWith("\n", StringComparison.Ordinal)) line += "\n";
                    if (line != "original\n") {
                        decimal v;
                        if (line.Length != 12 || !line.StartsWith("scale=", StringComparison.Ordinal) ||
                            !TryScale(line.Substring(6, 5), out v) || line != "scale=" + FormatScale(v) + "\n")
                            throw new FormatException();
                        active = line.Substring(6, 5);
                    }
                }
                target.Enabled = true;
                target.Text = active ?? "1.000";
            } catch (Exception ex) {
                if (!(ex is IOException || ex is UnauthorizedAccessException || ex is FormatException)) throw;
                target.Enabled = false;
                state.Text = "配置异常，请重读文件";
            }
            Populate();
            UpdateActions();
        }

        private void Save(string value)
        {
            if (!target.Enabled) return;
            try {
                using (var mutex = new Mutex(false, @"Local\NuanNuan-Scale-Config")) {
                    bool entered = false;
                    try {
                        try { entered = mutex.WaitOne(0); }
                        catch (AbandonedMutexException) { entered = true; }
                        if (!entered || Read() != expected) throw new IOException();
                        string stage = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                        try {
                            byte[] bytes = Encoding.ASCII.GetBytes(value == null ? "original\n" : "scale=" + value + "\n");
                            using (var file = new FileStream(stage, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                                file.Write(bytes, 0, bytes.Length);
                                file.Flush(true);
                            }
                            if (Read() != expected) throw new IOException();
                            if (expected == null) File.Move(stage, path);
                            else File.Replace(stage, path, null);
                        } finally { if (File.Exists(stage)) File.Delete(stage); }
                    } finally { if (entered) mutex.ReleaseMutex(); }
                }
                Reload();
            } catch (Exception ex) {
                if (!(ex is IOException || ex is UnauthorizedAccessException || ex is FormatException)) throw;
                target.Enabled = false;
                state.Text = "未写入，请重读文件";
                UpdateActions();
            }
        }
    }
}
