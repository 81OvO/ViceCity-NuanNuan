using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace NuanNuanShape
{
    internal sealed class Setting
    {
        internal readonly string Key;
        internal readonly string Label;
        internal readonly int Minimum;
        internal readonly int Maximum;
        internal readonly int Reference;

        private Setting(string key, string label, int minimum, int maximum, int reference)
        {
            Key = key;
            Label = label;
            Minimum = minimum;
            Maximum = maximum;
            Reference = reference;
        }

        internal static readonly Setting[] All =
        {
            new Setting("thigh", "大腿外形", -100, 150, -25),
            new Setting("calf", "小腿外形", -100, 150, -25),
            new Setting("size", "胸型大小", -100, 150, 10),
            new Setting("spacing", "胸型间距", -100, 150, 10),
            new Setting("height", "胸型高度", -50, 50, 20),
            new Setting("belly", "腹部", -50, 150, 0),
            new Setting("loveHandles", "腰侧", -50, 150, -25),
            new Setting("buttocks", "臀部", -50, 150, 5),
            new Setting("thighsMuscle", "大腿肌肉", -50, 150, 0),
            new Setting("calvesMuscle", "小腿肌肉", -50, 150, 0),
            new Setting("shoulders", "肩部", -50, 150, 0),
            new Setting("upperArms", "上臂", -50, 150, -15),
            new Setting("triceps", "肱三头肌", -50, 150, -50),
            new Setting("forearms", "前臂", -50, 150, -50),
            new Setting("back", "背部", -50, 150, 0),
            new Setting("neck", "颈部", -50, 150, -20)
        };
    }

    internal static class ShapeProtocol
    {
        internal const int MaximumBytes = 255;
        internal const string FileName = "nuannuan-shape.cfg";

        internal static int?[] Parse(byte[] contents)
        {
            bool lockMuscles;
            return Parse(contents, out lockMuscles);
        }

        internal static int?[] Parse(byte[] contents, out bool lockMuscles)
        {
            if (contents.Length == 0 || contents.Length > MaximumBytes || contents.Any(b => b > 127))
                throw new FormatException("配置必须是无 BOM 的 ASCII 单行文本。");

            string line = Encoding.ASCII.GetString(contents);
            if (line.EndsWith("\r\n", StringComparison.Ordinal))
                line = line.Substring(0, line.Length - 2);
            if ((!line.StartsWith("PRICE1 ", StringComparison.Ordinal) && !line.StartsWith("PRICE2 ", StringComparison.Ordinal)) ||
                line.EndsWith(" ", StringComparison.Ordinal) ||
                line.IndexOfAny(new[] { '\r', '\n', '\t' }) >= 0)
                throw new FormatException("配置必须为一行，字段用空格分隔。");

            string[] tokens = line.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            var values = new int?[Setting.All.Length];
            int offset = tokens[0] == "PRICE1" ? 1 : 2;
            if (tokens.Length != values.Length + offset ||
                (offset == 2 && tokens[1] != "0" && tokens[1] != "1"))
                throw new FormatException("配置应为 PRICE1 加 16 项权重，或 PRICE2 加固定开关与 16 项权重。");
            lockMuscles = offset == 1 || tokens[1] == "1";

            for (int index = 0; index < values.Length; index++)
            {
                string token = tokens[index + offset];
                if (token == "x")
                    continue;

                // Int32.TryParse accepts terminal NUL characters, which the configuration does not.
                int value;
                if (token.IndexOf('\0') >= 0 ||
                    !int.TryParse(token, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out value) ||
                    value < Setting.All[index].Minimum || value > Setting.All[index].Maximum)
                    throw new FormatException(Setting.All[index].Label + "的配置超出范围或格式不正确。");

                values[index] = value;
            }
            return values;
        }

        internal static byte[] Format(int?[] values, bool lockMuscles = true)
        {
            if (values.Length != Setting.All.Length)
                throw new ArgumentException("配置应含 16 项权重。", "values");

            var line = new StringBuilder(lockMuscles ? "PRICE1" : "PRICE2 0");
            for (int index = 0; index < values.Length; index++)
            {
                int? value = values[index];
                if (value.HasValue && (value.Value < Setting.All[index].Minimum || value.Value > Setting.All[index].Maximum))
                    throw new ArgumentOutOfRangeException("values", Setting.All[index].Label + "的权重超出范围。");

                line.Append(' ');
                line.Append(value.HasValue ? value.Value.ToString(CultureInfo.InvariantCulture) : "x");
            }
            return Encoding.ASCII.GetBytes(line.Append("\r\n").ToString());
        }
    }

    internal sealed class ShapeValues
    {
        internal readonly bool LockMuscles;
        private readonly int?[] values;

        internal ShapeValues(bool lockMuscles, int?[] values)
        {
            LockMuscles = lockMuscles;
            this.values = (int?[])values.Clone();
        }

        internal int? Get(int index) { return values[index]; }
        internal int?[] CopyValues() { return (int?[])values.Clone(); }
        internal byte[] Format() { return ShapeProtocol.Format(values, LockMuscles); }

        internal static ShapeValues Parse(byte[] contents)
        {
            bool lockMuscles;
            int?[] values = ShapeProtocol.Parse(contents, out lockMuscles);
            return new ShapeValues(lockMuscles, values);
        }
    }

    internal sealed class ShapeSnapshot
    {
        internal readonly ShapeValues Values;
        private readonly byte[] contents;

        internal ShapeSnapshot(byte[] contents)
        {
            this.contents = contents;
            Values = contents == null ? new ShapeValues(true, new int?[Setting.All.Length]) : ShapeValues.Parse(contents);
        }

        internal bool Exists { get { return contents != null; } }
        internal bool IsLegacyCompatible { get { return !Exists || contents[5] == (byte)'1'; } }

        internal int?[] CopyValues()
        {
            return Values.CopyValues();
        }

        internal bool SameFileContents(ShapeSnapshot other)
        {
            if (!Exists || !other.Exists)
                return Exists == other.Exists;
            return contents.SequenceEqual(other.contents);
        }
    }

    internal sealed class ShapeStore
    {
        private readonly string path;
        private readonly string directory;
        private readonly string mutexName;

        internal ShapeStore(string path)
        {
            this.path = Path.GetFullPath(path);
            directory = Path.GetDirectoryName(this.path);
            if (!string.Equals(Path.GetFileName(this.path), ShapeProtocol.FileName, StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("配置文件名不符合预期。", "path");

            using (SHA256 sha = SHA256.Create())
            {
                byte[] key = sha.ComputeHash(Encoding.UTF8.GetBytes(this.path.ToUpperInvariant()));
                mutexName = "Local\\NuanNuanShape-" + BitConverter.ToString(key).Replace("-", "");
            }
        }

        internal ShapeSnapshot Read()
        {
            AssertPlainPath();
            try
            {
                using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    var buffer = new byte[ShapeProtocol.MaximumBytes + 1];
                    int count = 0;
                    while (count < buffer.Length)
                    {
                        int read = file.Read(buffer, count, buffer.Length - count);
                        if (read == 0)
                            break;
                        count += read;
                    }
                    Array.Resize(ref buffer, count);
                    return new ShapeSnapshot(buffer);
                }
            }
            catch (FileNotFoundException)
            {
                return new ShapeSnapshot(null);
            }
        }

        internal ShapeSnapshot Save(ShapeSnapshot expected, ShapeValues values)
        {
            byte[] bytes = values.Format();
            using (var mutex = new Mutex(false, mutexName))
            {
                bool locked = false;
                try
                {
                    try { locked = mutex.WaitOne(0); }
                    catch (AbandonedMutexException) { locked = true; }
                    if (!locked)
                        throw new IOException("另一个外观工具正在应用配置，请稍后重试。");

                    RequireUnchanged(expected);
                    string stage = Path.Combine(directory, ".nuannuan-shape-" + Guid.NewGuid().ToString("N") + ".tmp");
                    try
                    {
                        using (var file = new FileStream(stage, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                        {
                            file.Write(bytes, 0, bytes.Length);
                            file.Flush(true);
                        }
                        RequireUnchanged(expected);
                        if (expected.Exists)
                            File.Replace(stage, path, null);
                        else
                            File.Move(stage, path);
                    }
                    finally
                    {
                        if (File.Exists(stage))
                            File.Delete(stage);
                    }
                    return new ShapeSnapshot(bytes);
                }
                finally
                {
                    if (locked)
                        mutex.ReleaseMutex();
                }
            }
        }

        private void RequireUnchanged(ShapeSnapshot expected)
        {
            if (!expected.SameFileContents(Read()))
                throw new IOException("配置已被其他程序修改。请重读文件后再应用。");
        }

        private void AssertPlainPath()
        {
            if (!Directory.Exists(directory))
                throw new DirectoryNotFoundException("找不到 mods 文件夹。请在暖暖管理器中检查运行目录，再打开工作台。");

            for (string current = path; current != null; current = Path.GetDirectoryName(current))
            {
                FileAttributes attributes;
                try { attributes = File.GetAttributes(current); }
                catch (FileNotFoundException) { continue; }
                if ((attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("配置路径含链接或重解析点。");
            }
        }
    }

    internal sealed class ShapeEditSession
    {
        private readonly ShapeStore store;
        private ShapeSnapshot saved;
        private int?[] draft;
        private ShapeValues undo;
        private ShapeValues redo;
        internal bool LockMuscles { get; set; }

        internal ShapeEditSession(ShapeStore store)
        {
            this.store = store;
            Reload();
        }

        internal bool HasChanges
        {
            get
            {
                return LockMuscles != saved.Values.LockMuscles || (LockMuscles && !saved.IsLegacyCompatible) ||
                    !draft.SequenceEqual(saved.Values.CopyValues());
            }
        }
        internal bool CanUndo { get { return undo != null; } }
        internal bool CanRedo { get { return redo != null; } }

        internal int? Get(int index) { return draft[index]; }
        internal void Set(int index, int? value) { draft[index] = value; }
        internal void ResetAll()
        {
            SetDraft(new ShapeValues(true, new int?[Setting.All.Length]));
        }

        internal ShapeValues CopyDraft() { return new ShapeValues(LockMuscles, draft); }

        internal void SetDraft(ShapeValues values)
        {
            LockMuscles = values.LockMuscles;
            draft = values.CopyValues();
        }

        internal void Reload()
        {
            Update(store.Read());
            undo = null;
            redo = null;
        }

        internal void Apply()
        {
            if (!HasChanges)
                return;
            ShapeValues before = saved.Values;
            Update(store.Save(saved, CopyDraft()));
            undo = before;
            redo = null;
        }

        internal void Undo()
        {
            if (!CanUndo)
                return;
            ShapeValues before = saved.Values;
            Update(store.Save(saved, undo));
            undo = null;
            redo = before;
        }

        internal void Redo()
        {
            if (!CanRedo)
                return;
            ShapeValues before = saved.Values;
            Update(store.Save(saved, redo));
            undo = before;
            redo = null;
        }

        private void Update(ShapeSnapshot snapshot)
        {
            saved = snapshot;
            SetDraft(saved.Values);
        }
    }
}
