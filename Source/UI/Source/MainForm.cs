using System;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace NuanNuanShape
{
    internal sealed class MainForm : NuanNuanWindow
    {
        private const int FirstMuscle = 5;
        // Keep the built-in entry out of the user's name-keyed store.
        private sealed class AuthorShape
        {
            internal const string Name = "作者预设 · 暖白短发";
            internal readonly ShapeValues Values = ShapeValues.Parse(System.Text.Encoding.ASCII.GetBytes(
                "PRICE1 -7 -1 31 107 x 150 -50 35 -50 -50 x x x x x x"));
            public override string ToString() { return Name; }
        }
        private static readonly AuthorShape authorShape = new AuthorShape();
        private readonly ShapeStore store;
        private readonly PresetStore presetStore;
        private readonly string deploymentRoot;
        private readonly Field[] fields = new Field[Setting.All.Length];
        private readonly Timer previewTimer = new Timer { Interval = 350 };
        private readonly Timer gameTimer = new Timer { Interval = 100 };
        private readonly ToolTip hints = new ToolTip();
        private readonly CheckBox preview = new CheckBox { Text = "实时预览并保存", AutoSize = true };
        private readonly CheckBox lockMuscles = new CheckBox { Text = "健身外观固定", AutoSize = true };
        private readonly Label status = MakeLabel("", true);
        private readonly Label readingStatus = MakeLabel("尚未读取", true);
        private readonly ComboBox presetNames = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 212, Anchor = AnchorStyles.Left };
        private readonly Button storePreset = MakeButton("存为…");
        private readonly Button loadPreset = MakeButton("载入草稿");
        private readonly Button readGame = MakeButton("读取游戏");
        private readonly Button importGame = MakeButton("导入实际值");
        private readonly Button clearReading = MakeButton("清除实际值");
        private readonly Button apply = MakeButton("应用并保存");
        private readonly Button undo = MakeButton("撤销上次应用");
        private readonly Button redo = MakeButton("恢复上次应用");
        private readonly Button resetAll = MakeButton("全部还原");
        private readonly Button reload = MakeButton("重读文件");
        private readonly TabControl pages = new TabControl { Dock = DockStyle.Fill };
        private readonly ScaleSelector scales;
        private ShapeEditSession session;
        private GameReadRequest gameRequest;
        private GameReading reading;
        private GameProcess readingProcess;
        private DateTime readingTime;
        private bool updating;
        private bool previewInitialized;

        internal MainForm(ShapeStore store, PresetStore presetStore, string deploymentRoot)
        {
            this.store = store;
            this.presetStore = presetStore;
            this.deploymentRoot = deploymentRoot;
            Text = NuanNuanWindow.Brand + " · 体型调整";
            StartPosition = FormStartPosition.CenterScreen;
            AutoScaleMode = AutoScaleMode.None;
            Font = new Font("Microsoft YaHei UI", 9F);
            BackColor = StudioTheme.Canvas;
            ClientSize = new Size(StudioTheme.Px(1030), StudioTheme.Px(750));
            MinimumSize = new Size(StudioTheme.Px(735), StudioTheme.Px(590));

            var layout = new TableLayoutPanel
            {
                ColumnCount = 1,
                RowCount = 4,
                Dock = DockStyle.Fill,
                Padding = StudioTheme.Pad(14),
            };
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            Controls.Add(layout);

            var playback = Toolbar();
            playback.BackColor = Color.White;
            playback.Padding = StudioTheme.Pad(14, 10, 14, 10);
            playback.Margin = StudioTheme.Pad(0, 0, 0, 8);
            lockMuscles.Margin = preview.Margin = StudioTheme.Pad(0, 0, 18, 0);
            lockMuscles.Anchor = preview.Anchor = AnchorStyles.Left;
            var help = MakeLabel("游戏中按 PageUp 开关角色 6 体型，应用后约 0.5 秒生效。", true);
            help.ForeColor = StudioTheme.Muted;
            playback.Controls.Add(lockMuscles);
            playback.Controls.Add(preview);
            playback.Controls.Add(help);
            layout.Controls.Add(playback, 0, 0);
            hints.SetToolTip(lockMuscles, "关闭后肌肉回到游戏原生逻辑，11 项自定权重仍保留。");

            var tools = new TableLayoutPanel { ColumnCount = 2, RowCount = 1, Dock = DockStyle.Fill,
                AutoSize = true, Margin = StudioTheme.Pad(0, 0, 0, 10) };
            tools.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            tools.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            var gameBar = Toolbar();
            gameBar.Controls.AddRange(new Control[] { readGame, importGame, clearReading });
            readingStatus.ForeColor = StudioTheme.Muted;
            var gameBlock = ToolBlock("游戏实际值", gameBar, readingStatus);
            gameBlock.Margin = StudioTheme.Pad(0, 0, 4, 0);
            tools.Controls.Add(gameBlock, 0, 0);
            var presetBar = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, RowCount = 1,
                ColumnCount = 3, Margin = Padding.Empty };
            presetBar.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            presetBar.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            presetBar.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            presetNames.AccessibleName = "外观存档名称";
            presetNames.FormattingEnabled = true;
            presetNames.Format += delegate(object sender, ListControlConvertEventArgs e)
            {
                if (e.ListItem as string == AuthorShape.Name)
                    e.Value = AuthorShape.Name + "（个人）";
            };
            presetNames.Anchor = AnchorStyles.Left | AnchorStyles.Right;
            presetNames.Margin = StudioTheme.Pad(0, 0, 8, 0);
            presetNames.DropDownWidth = StudioTheme.Px(340);
            presetBar.Controls.Add(presetNames);
            presetBar.Controls.Add(loadPreset);
            presetBar.Controls.Add(storePreset);
            var presetHint = MakeLabel("独立于游戏存档", true);
            presetHint.ForeColor = StudioTheme.Muted;
            var presetBlock = ToolBlock("外观存档", presetBar, presetHint);
            presetBlock.Margin = StudioTheme.Pad(4, 0, 0, 0);
            tools.Controls.Add(presetBlock, 1, 0);
            layout.Controls.Add(tools, 0, 1);
            hints.SetToolTip(storePreset, "保存当前草稿。外观存档独立于游戏存档。");

            pages.Padding = new Point(StudioTheme.Px(12), StudioTheme.Px(5));
            pages.Margin = Padding.Empty;
            pages.TabPages.Add(BuildPage("体型", 0, FirstMuscle));
            pages.TabPages.Add(BuildPage("肌肉", FirstMuscle, fields.Length));
            scales = new ScaleSelector(deploymentRoot, hints);
            pages.TabPages[0].Controls.Add(scales);
            layout.Controls.Add(pages, 0, 2);
            foreach (Field field in fields)
            {
                field.Number.FontChanged += delegate { SizeWeightField(field.Number); };
                SizeWeightField(field.Number);
            }

            var actions = Toolbar();
            apply.Tag = "primary";
            resetAll.Margin = StudioTheme.Pad(14, 1, 7, 1);
            foreach (Button button in new[] { apply, undo, redo, resetAll, reload })
                actions.Controls.Add(button);
            var footer = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 2,
                Margin = StudioTheme.Pad(0, 10, 0, 0), Padding = StudioTheme.Pad(14, 9, 14, 9), BackColor = Color.White };
            footer.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            footer.Controls.Add(actions);
            status.Margin = StudioTheme.Pad(0, 5, 0, 0);
            status.ForeColor = StudioTheme.Muted;
            footer.Controls.Add(status);
            layout.Controls.Add(footer, 0, 3);
            layout.SizeChanged += delegate
            {
                int width = Math.Max(100, layout.ClientSize.Width - layout.Padding.Horizontal - footer.Padding.Horizontal);
                status.MaximumSize = new Size(width, 0);
                readingStatus.MaximumSize = new Size(Math.Max(100, width / 2 - StudioTheme.Px(100)), 0);
            };

            preview.CheckedChanged += delegate { if (!preview.Checked) previewTimer.Stop(); };
            previewTimer.Tick += delegate { if (preview.Checked) SaveDraft(true); };
            gameTimer.Tick += delegate { PollGame(); };
            lockMuscles.CheckedChanged += delegate
            {
                if (updating || session == null) return;
                session.LockMuscles = lockMuscles.Checked;
                RenderFields();
                MarkEdited();
            };
            readGame.Click += delegate { ReadGame(() => GameReadRequest.Open(deploymentRoot)); };
            importGame.Click += delegate { ImportActual(); };
            clearReading.Click += delegate { ClearActual(); };
            storePreset.Click += delegate { StorePreset(); };
            loadPreset.Click += delegate { LoadPreset(); };
            presetNames.SelectedIndexChanged += delegate
            {
                bool builtIn = presetNames.SelectedItem == authorShape;
                presetHint.Text = builtIn ? "内置只读 · 仅体型" : "独立于游戏存档";
                hints.SetToolTip(loadPreset, builtIn ? "只载入体型草稿，关闭实时预览。脸型和肤色保持不变。" : "将个人存档载入草稿，关闭实时预览。");
                UpdateButtons();
            };
            presetNames.DropDown += delegate { RefreshPresets(); };
            apply.Click += delegate { SaveDraft(false); };
            undo.Click += delegate { SaveHistory(false); };
            redo.Click += delegate { SaveHistory(true); };
            resetAll.Click += delegate { ResetDraft((message, focus) => MessageBox.Show(this, message, "确认全部还原",
                MessageBoxButtons.YesNo, MessageBoxIcon.Warning, focus)); };
            reload.Click += delegate { LoadConfig(); scales.Reload(); };
            AcceptButton = apply;
            LoadConfig();
            RefreshPresets();
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                previewTimer.Dispose();
                gameTimer.Dispose();
                hints.Dispose();
                if (gameRequest != null) gameRequest.Dispose();
                if (readingProcess != null) readingProcess.Dispose();
            }
            base.Dispose(disposing);
        }

        private static FlowLayoutPanel Toolbar()
        {
            return new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, WrapContents = false, Margin = Padding.Empty };
        }

        private TableLayoutPanel ToolBlock(string title, Control bar, Label note)
        {
            var block = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2, AutoSize = true,
                BackColor = Color.White, Padding = StudioTheme.Pad(14, 9, 10, 9) };
            block.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            block.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            var heading = MakeLabel(title, true);
            heading.Font = new Font(Font, FontStyle.Bold);
            heading.Margin = StudioTheme.Pad(0, 0, 10, 5);
            block.Controls.Add(heading, 0, 0);
            note.Margin = StudioTheme.Pad(0, 0, 0, 5);
            block.Controls.Add(note, 1, 0);
            block.Controls.Add(bar, 0, 1);
            block.SetColumnSpan(bar, 2);
            return block;
        }

        private TabPage BuildPage(string label, int start, int end)
        {
            var page = new TabPage(label) { BackColor = Color.White, Padding = StudioTheme.Pad(12, 10, 12, 6) };
            var tip = MakeLabel(start == 0 ? "默认值仅供参考，修改后每次增减 0.01。腿围负值收细，正值增粗。" :
                "关闭「健身外观固定」后，肌肉由游戏控制，已调数值会保留。", true);
            tip.Dock = DockStyle.Top;
            tip.Padding = StudioTheme.Pad(0, 0, 0, 5);
            tip.ForeColor = StudioTheme.Muted;
            var viewport = new Panel { Dock = DockStyle.Fill, AutoScroll = true, BackColor = Color.White };
            var table = new TableLayoutPanel
            {
                ColumnCount = 6,
                RowCount = end - start,
                Dock = DockStyle.Top,
                BackColor = Color.White, Margin = Padding.Empty
            };
            int minHeight = StudioTheme.Px(start == 0 ? 35 : 38) * (end - start);
            viewport.SizeChanged += delegate { table.Height = Math.Max(minHeight, viewport.ClientSize.Height); };
            table.Height = minHeight;
            table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            for (int index = start; index < end; index++)
            {
                int fieldIndex = index;
                Setting value = Setting.All[index];
                var field = new Field(value);
                fields[index] = field;
                int row = index - start;
                table.RowStyles.Add(new RowStyle(SizeType.Percent, 100F / (end - start)));
                table.Controls.Add(MakeLabel(value.Label, true), 0, row);
                table.Controls.Add(field.Slider, 1, row);
                table.Controls.Add(field.Number, 2, row);
                table.Controls.Add(field.Origin, 3, row);
                table.Controls.Add(field.Reset, 4, row);
                table.Controls.Add(field.Actual, 5, row);

                if (value.Key == "height")
                {
                    const string heightHint = "正值减少下移，减到零即止。负值增加下移，零不修正。";
                    hints.SetToolTip(field.Slider, heightHint);
                    hints.SetToolTip(field.Number, heightHint);
                }
                if (value.Key == "spacing")
                {
                    hints.SetToolTip(field.Slider, "间距方向以游戏内为准。");
                    hints.SetToolTip(field.Number, "间距方向以游戏内为准。");
                }

                field.Slider.ValueChanged += delegate { EditField(fieldIndex, field.Slider.Value); };
                field.Number.ValueChanged += delegate
                {
                    int number = (int)decimal.Round(field.Number.Value * 100, 0, MidpointRounding.AwayFromZero);
                    EditField(fieldIndex, number);
                };
                field.Reset.Click += delegate { EditField(fieldIndex, null); };
            }
            viewport.Controls.Add(table);
            page.Controls.Add(viewport);
            page.Controls.Add(tip);
            return page;
        }

        private void EditField(int index, int? value)
        {
            if (updating || session == null)
                return;
            session.Set(index, value);
            updating = true;
            try { fields[index].Render(value, index < FirstMuscle || session.LockMuscles); }
            finally { updating = false; }
            MarkEdited();
        }

        internal void ResetDraft(Func<string, MessageBoxDefaultButton, DialogResult> confirm)
        {
            if (session == null) return;
            bool pending = previewTimer.Enabled;
            previewTimer.Stop();
            if (confirm("还原全部体型参数并开启健身外观固定？当前草稿会被替换。\r\n" +
                "实时预览将关闭，点击“应用并保存”才会改写当前体型配置。整体倍率和个人预设库不变。",
                MessageBoxDefaultButton.Button2) != DialogResult.Yes)
            {
                if (pending && preview.Checked) previewTimer.Start();
                return;
            }
            preview.Checked = false;
            session.ResetAll();
            RenderFields();
            UpdateButtons();
            status.Text = session.HasChanges ? "已还原体型草稿，实时预览已关闭。点击“应用并保存”后生效。" :
                "当前配置已是还原值，实时预览已关闭。";
        }

        private void MarkEdited()
        {
            UpdateButtons();
            previewTimer.Stop();
            if (session.HasChanges)
            {
                status.Text = "有未应用的修改。";
                if (preview.Checked)
                    previewTimer.Start();
            }
            else
                status.Text = "与已保存的配置一致。";
        }

        internal void LoadConfig()
        {
            previewTimer.Stop();
            try
            {
                session = new ShapeEditSession(store);
                RenderFields();
                if (!previewInitialized)
                {
                    previewInitialized = true;
                    preview.Checked = true;
                }
                status.Text = "已读取配置。";
            }
            catch (Exception error)
            {
                if (!IsConfigError(error))
                    throw;
                session = null;
                status.Text = "读取失败。" + error.Message;
            }
            UpdateButtons();
        }

        private void SaveDraft(bool realtime)
        {
            previewTimer.Stop();
            if (session == null || !session.HasChanges)
                return;
            try
            {
                session.Apply();
                status.Text = realtime ? "预览已应用并保存。" : "已应用并保存。";
            }
            catch (Exception error)
            {
                if (!IsConfigError(error))
                    throw;
                preview.Checked = false;
                status.Text = "保存失败。" + error.Message;
            }
            UpdateButtons();
        }

        private void SaveHistory(bool restoring)
        {
            previewTimer.Stop();
            try
            {
                if (restoring)
                    session.Redo();
                else
                    session.Undo();
                RenderFields();
                status.Text = restoring ? "已恢复上次应用。" : "已撤销上次应用。";
            }
            catch (Exception error)
            {
                if (!IsConfigError(error))
                    throw;
                preview.Checked = false;
                status.Text = "保存失败。" + error.Message;
            }
            UpdateButtons();
        }

        private void RenderFields()
        {
            updating = true;
            try
            {
                lockMuscles.Checked = session.LockMuscles;
                for (int index = 0; index < fields.Length; index++)
                    fields[index].Render(session.Get(index), index < FirstMuscle || session.LockMuscles);
            }
            finally { updating = false; }
        }

        private void UpdateButtons()
        {
            bool loaded = session != null;
            pages.Enabled = loaded;
            apply.Enabled = loaded && session.HasChanges;
            undo.Enabled = loaded && session.CanUndo;
            redo.Enabled = loaded && session.CanRedo;
            resetAll.Enabled = loaded;
            lockMuscles.Enabled = loaded;
            preview.Enabled = loaded;
            readGame.Enabled = gameRequest == null;
            importGame.Enabled = loaded && reading != null && reading.Result == 0 && readingProcess != null;
            clearReading.Enabled = reading != null || gameRequest != null;
            storePreset.Enabled = loaded;
            loadPreset.Enabled = loaded && presetNames.SelectedIndex >= 0;
        }

        internal void ReadGame(Func<GameReadRequest> open)
        {
            if (gameRequest != null) return;
            ReleaseReadingProcess();
            reading = null;
            RenderActual();
            try
            {
                gameRequest = open();
                readingStatus.Text = "正在读取角色 6 的实际值…";
                gameTimer.Start();
            }
            catch (Exception error)
            {
                if (!IsReadError(error)) throw;
                readingStatus.Text = error.Message;
            }
            UpdateButtons();
        }

        private void PollGame()
        {
            if (gameRequest == null)
            {
                CheckReadingProcess();
                return;
            }
            try
            {
                GameReading result = gameRequest.Poll();
                if (result == null) return;
                GameProcess completedProcess = result.Result == 0 ? gameRequest.TakeProcess() : null;
                CloseGameRequest();
                ShowGameReading(result,completedProcess);
            }
            catch (Exception error)
            {
                if (!IsReadError(error)) throw;
                CloseGameRequest();
                reading = null;
                RenderActual();
                readingStatus.Text = error.Message;
            }
            UpdateButtons();
        }

        internal void ShowGameReading(GameReading result, GameProcess completedProcess)
        {
            ReleaseReadingProcess();
            reading = result;
            readingTime = DateTime.Now;
            readingProcess = completedProcess;
            RenderActual();
            if (readingProcess != null) gameTimer.Start();
            UpdateButtons();
        }

        private void CloseGameRequest()
        {
            gameTimer.Stop();
            if (gameRequest == null) return;
            gameRequest.Dispose();
            gameRequest = null;
        }

        internal void ClearActual()
        {
            CloseGameRequest();
            ReleaseReadingProcess();
            reading = null;
            RenderActual();
            UpdateButtons();
        }

        private void RenderActual()
        {
            bool resolved = reading != null && reading.Result == 0;
            for (int index = 0; index < fields.Length; index++)
            {
                int? value = resolved ? reading.Get(index) : null;
                Label shown = fields[index].Actual;
                shown.Visible = resolved;
                shown.Text = !value.HasValue ? "实际 不可用" : "实际 " + WeightText(value.Value) +
                    (reading.IsImportable(index) ? "" : "（超范围）");
            }
            if (!resolved)
            {
                readingStatus.Text = reading == null ? "尚未读取" : reading.ResultMessage();
                return;
            }
            string height = reading.RawHeight.HasValue ? WeightText(reading.RawHeight.Value) : "不可用";
            string time = readingTime.ToString("HH:mm:ss", System.Globalization.CultureInfo.InvariantCulture);
            readingStatus.Text = "快照 " + time + "。固定" + (reading.LockMuscles ? "开" : "关") + "。高度原值 " + height + "。" +
                (readingProcess == null ? "游戏已退出或无法确认，重新读取后可导入。" : "");
        }

        private void ReleaseReadingProcess()
        {
            if (readingProcess == null) return;
            readingProcess.Dispose();
            readingProcess = null;
            if (gameRequest == null) gameTimer.Stop();
        }

        internal bool CheckReadingProcess()
        {
            if (readingProcess == null) return false;
            try { if (!readingProcess.HasExited) return true; }
            catch (System.ComponentModel.Win32Exception) { }
            ReleaseReadingProcess();
            RenderActual();
            UpdateButtons();
            return false;
        }

        private static string WeightText(int value)
        {
            return (value / 100m).ToString("+0.00;-0.00;0.00", System.Globalization.CultureInfo.InvariantCulture);
        }

        internal void ImportActual()
        {
            if (session == null || reading == null || reading.Result != 0 || !CheckReadingProcess()) return;
            LoadDraft(reading.Import(session.CopyDraft()), "已导入可用的实际值。未知或超范围的项目保留草稿值。");
        }

        private void RefreshPresets(string preferred = null)
        {
            object chosen = preferred ?? presetNames.SelectedItem;
            presetNames.Items.Clear();
            int index = -1;
            try
            {
                PresetSnapshot snapshot = presetStore.Read();
                foreach (string name in snapshot.Entries.Keys)
                {
                    int added = presetNames.Items.Add(name);
                    if (String.Equals(name, chosen as string, StringComparison.OrdinalIgnoreCase)) index = added;
                }
            }
            catch (Exception error)
            {
                if (!IsConfigError(error)) throw;
                status.Text = error.Message;
            }
            int builtIn = presetNames.Items.Add(authorShape);
            presetNames.SelectedIndex = chosen == authorShape ? builtIn : Math.Max(index, 0);
            UpdateButtons();
        }

        private void StorePreset()
        {
            string name;
            using (var prompt = new PresetNameDialog(presetNames.SelectedItem as string))
            {
                if (prompt.ShowDialog(this) != DialogResult.OK) return;
                name = prompt.PresetName;
            }
            try
            {
                name = PresetStore.ValidateName(name);
                PresetSnapshot snapshot = presetStore.Read();
                bool existing = snapshot.Entries.ContainsKey(name);
                if (existing && MessageBox.Show(this, "覆盖外观存档“" + name + "”？", "确认覆盖",
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
                    return;
                presetStore.Save(snapshot, name, session.CopyDraft(), existing);
                RefreshPresets(name);
                status.Text = "已保存外观存档“" + name + "”。";
            }
            catch (Exception error)
            {
                if (!IsConfigError(error) && !(error is ArgumentException)) throw;
                status.Text = error.Message;
            }
        }

        internal void LoadPreset()
        {
            if (session == null) return;
            if (presetNames.SelectedItem == authorShape)
            {
                preview.Checked = false;
                LoadDraft(authorShape.Values, "已载入作者体型草稿。实时预览已关闭，脸型和肤色不变。");
                if (!session.HasChanges) status.Text = "当前体型已与作者预设一致。实时预览已关闭。";
                return;
            }
            string name = presetNames.SelectedItem as string;
            if (name == null) return;
            try
            {
                ShapeValues saved;
                if (!presetStore.Read().Entries.TryGetValue(name, out saved))
                    throw new IOException("找不到这份外观存档。请重新打开名称列表。");
                preview.Checked = false;
                LoadDraft(saved, "已载入“" + name + "”到草稿。实时预览已关闭。");
            }
            catch (Exception error)
            {
                if (!IsConfigError(error)) throw;
                status.Text = error.Message;
            }
        }

        private void LoadDraft(ShapeValues draft, string message)
        {
            previewTimer.Stop();
            session.SetDraft(draft);
            RenderFields();
            UpdateButtons();
            status.Text = message + (preview.Checked
                ? "继续手动编辑会实时保存整个草稿，也可点击“应用并保存”。"
                : "点击“应用并保存”后生效。");
        }

        private static bool IsConfigError(Exception error)
        {
            return error is IOException || error is UnauthorizedAccessException || error is FormatException;
        }

        private static bool IsReadError(Exception error)
        {
            return IsConfigError(error) || error is System.ComponentModel.Win32Exception || error is InvalidOperationException;
        }

        private static Label MakeLabel(string text, bool autoSize)
        {
            return new Label { AutoSize = autoSize, Anchor = AnchorStyles.Left, Text = text, UseMnemonic = false };
        }

        private static void SizeWeightField(NumericUpDown number)
        {
            int signedWidth = Math.Max(
                TextRenderer.MeasureText("+1.50", number.Font).Width,
                TextRenderer.MeasureText("-1.00", number.Font).Width);
            number.Width = signedWidth + SystemInformation.VerticalScrollBarWidth + 16;
        }

        private static Button MakeButton(string text)
        {
            return new Button { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Text = text,
                Padding = StudioTheme.Pad(7, 3, 7, 3), Margin = StudioTheme.Pad(0, 1, 7, 1) };
        }

        private sealed class Field
        {
            internal readonly TrackBar Slider;
            internal readonly NumericUpDown Number;
            internal readonly Label Origin;
            internal readonly Label Actual;
            internal readonly Button Reset;
            private readonly Setting setting;

            internal Field(Setting setting)
            {
                this.setting = setting;
                Slider = new TrackBar
                {
                    Name = setting.Key + "Slider",
                    AccessibleName = setting.Label + "滑杆",
                    TickStyle = TickStyle.None,
                    Minimum = setting.Minimum,
                    Maximum = setting.Maximum,
                    SmallChange = 1,
                    LargeChange = 10,
                    AutoSize = false,
                    Height = StudioTheme.Px(23),
                    Anchor = AnchorStyles.Left | AnchorStyles.Right,
                    Margin = StudioTheme.Pad(12, 2, 12, 2),
                };
                Number = new SignedWeightInput
                {
                    Name = setting.Key + "Number",
                    AccessibleName = setting.Label + "权重",
                    DecimalPlaces = 2,
                    Increment = 0.01m,
                    Minimum = setting.Minimum / 100m,
                    Maximum = setting.Maximum / 100m,
                    Width = 118,
                    Anchor = AnchorStyles.Left,
                    TextAlign = HorizontalAlignment.Right,
                };
                Origin = MakeLabel("默认", true);
                Origin.ForeColor = StudioTheme.Muted;
                Origin.Margin = StudioTheme.Pad(12, 0, 12, 0);
                Actual = MakeLabel("", true);
                Actual.Margin = StudioTheme.Pad(8, 0, 0, 0);
                Actual.Visible = false;
                Reset = MakeButton("还原");
                Reset.Padding = StudioTheme.Pad(6, 1, 6, 1);
                Reset.AccessibleName = "还原" + setting.Label;
                Reset.Anchor = AnchorStyles.Left;
            }

            internal void Render(int? custom, bool editable)
            {
                int shown = custom ?? setting.Reference;
                Slider.Value = shown;
                Number.Value = shown / 100m;
                Origin.Text = custom.HasValue ? "自定" : "默认";
                Origin.ForeColor = custom.HasValue ? StudioTheme.Accent : StudioTheme.Muted;
                Slider.Enabled = editable;
                Number.Enabled = editable;
                Reset.Enabled = editable && custom.HasValue;
            }
        }

        private sealed class SignedWeightInput : NumericUpDown
        {
            protected override void UpdateEditText()
            {
                base.UpdateEditText();
                if (Text.Length > 0 && Text[0] != '+' && Text[0] != '-' && Value > 0)
                {
                    ChangingText = true;
                    Text = "+" + Text;
                }
            }
        }

        private sealed class PresetNameDialog : NuanNuanWindow
        {
            private readonly TextBox input = new TextBox { MaxLength = 40, Dock = DockStyle.Fill };
            internal string PresetName { get { return input.Text; } }

            internal PresetNameDialog(string initial)
            {
                Text = "存为外观存档";
                FormBorderStyle = FormBorderStyle.FixedDialog;
                MinimizeBox = false;
                MaximizeBox = false;
                ShowInTaskbar = false;
                StartPosition = FormStartPosition.CenterParent;
                AutoScaleMode = AutoScaleMode.None;
                Font = new Font("Microsoft YaHei UI", 9F);
                ClientSize = new Size(StudioTheme.Px(420), StudioTheme.Px(130));
                input.AccessibleName = "外观存档名称";
                input.Text = initial ?? "";
                var grid = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = StudioTheme.Pad(12), AutoSize = true,
                    BackColor = Color.White, ColumnCount = 1, RowCount = 3 };
                grid.Controls.Add(MakeLabel("输入名称", true));
                grid.Controls.Add(input);
                var buttons = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.RightToLeft, Dock = DockStyle.Fill };
                Button cancel = MakeButton("取消");
                Button accept = MakeButton("保存草稿");
                accept.Tag = "primary";
                cancel.DialogResult = DialogResult.Cancel;
                accept.DialogResult = DialogResult.OK;
                buttons.Controls.Add(cancel);
                buttons.Controls.Add(accept);
                grid.Controls.Add(buttons);
                Controls.Add(grid);
                AcceptButton = accept;
                CancelButton = cancel;
                StudioTheme.Apply(this);
                Shown += delegate { input.SelectAll(); };
            }
        }
    }
}
