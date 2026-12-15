using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace NuanNuanShape
{
    internal sealed class PresetSnapshot
    {
        internal readonly SortedDictionary<string, ShapeValues> Entries;
        internal readonly byte[] Contents;

        internal PresetSnapshot(SortedDictionary<string, ShapeValues> entries, byte[] contents)
        {
            Entries = entries;
            Contents = contents;
        }

        internal bool Matches(PresetSnapshot other)
        {
            if (Contents == null || other.Contents == null)
                return Contents == other.Contents;
            return Contents.SequenceEqual(other.Contents);
        }
    }

    internal sealed class PresetStore
    {
        private const string Header = "NUANNUAN-PRESETS1";
        private const string LegacyHeader = "PRICILLA-PRESETS1";
        private const int MaximumBytes = 128 * 1024;
        private const int MaximumEntries = 128;
        private static readonly Encoding Utf8 = new UTF8Encoding(false, true);
        private readonly string file;
        private readonly string directory;
        private readonly string mutexName;

        internal PresetStore(string file)
        {
            this.file = Path.GetFullPath(file);
            directory = Path.GetDirectoryName(this.file);
            using (SHA256 sha = SHA256.Create())
            {
                byte[] key = sha.ComputeHash(Encoding.UTF8.GetBytes(this.file.ToUpperInvariant()));
                mutexName = @"Local\NuanNuanPresets-" + BitConverter.ToString(key).Replace("-", "");
            }
        }

        internal static string ValidateName(string name)
        {
            name = (name ?? "").Trim().Normalize(NormalizationForm.FormC);
            if (name.Length == 0 || name.Length > 40 || name == "." || name == ".." ||
                name.Any(char.IsControl) || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
                throw new ArgumentException("请输入 1–40 个字符的名称，避免斜线或其他路径符号。");
            return name;
        }

        internal PresetSnapshot Read()
        {
            var entries = new SortedDictionary<string, ShapeValues>(StringComparer.OrdinalIgnoreCase);
            AssertPlainPath();
            byte[] bytes;
            try
            {
                using (var input = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    if (input.Length > MaximumBytes)
                        throw new FormatException("外观存档文件太大。");
                    bytes = new byte[(int)input.Length];
                    int offset = 0;
                    while (offset < bytes.Length)
                    {
                        int count = input.Read(bytes, offset, bytes.Length - offset);
                        if (count == 0)
                            throw new IOException("外观存档文件正在变动。");
                        offset += count;
                    }
                    if (input.ReadByte() != -1)
                        throw new IOException("外观存档文件正在变动。");
                }
            }
            catch (FileNotFoundException) { return new PresetSnapshot(entries, null); }
            catch (DirectoryNotFoundException) { return new PresetSnapshot(entries, null); }

            try
            {
                using (var reader = new StringReader(Utf8.GetString(bytes)))
                {
                    string header = reader.ReadLine();
                    if (header != Header && header != LegacyHeader)
                        throw new FormatException();
                    string line;
                    while ((line = reader.ReadLine()) != null)
                    {
                        string[] fields = line.Split('\t');
                        if (fields.Length != 2 || entries.Count == MaximumEntries)
                            throw new FormatException();
                        string name = ValidateName(Utf8.GetString(Convert.FromBase64String(fields[0])));
                        entries.Add(name, ShapeValues.Parse(Convert.FromBase64String(fields[1])));
                    }
                }
            }
            catch (FormatException) { throw new FormatException("外观存档格式不正确，原文件已保留。"); }
            catch (ArgumentException) { throw new FormatException("外观存档含无效或重复名称，原文件已保留。"); }

            return new PresetSnapshot(entries, bytes);
        }

        internal void Save(PresetSnapshot expected, string proposedName, ShapeValues draft, bool replace)
        {
            string name = ValidateName(proposedName);
            using (var mutex = new Mutex(false, mutexName))
            {
                bool locked = false;
                try
                {
                    try { locked = mutex.WaitOne(0); }
                    catch (AbandonedMutexException) { locked = true; }
                    if (!locked)
                        throw new IOException("另一个外观工具正在保存预设，请稍后重试。");

                    PresetSnapshot current = Read();
                    if (!current.Matches(expected))
                        throw new IOException("外观存档已被其他程序修改，请重新查看名称列表。");
                    bool exists = current.Entries.ContainsKey(name);
                    if (exists && !replace)
                        throw new IOException("同名外观存档需要确认后才能覆盖。");
                    if (!exists && current.Entries.Count == MaximumEntries)
                        throw new IOException("最多保存 128 份外观存档。");

                    current.Entries[name] = draft;
                    byte[] bytes = Serialize(current.Entries);
                    Directory.CreateDirectory(directory);
                    AssertPlainPath();
                    string staged = Path.Combine(directory, ".nuannuan-presets-" + Guid.NewGuid().ToString("N") + ".tmp");
                    try
                    {
                        using (var output = new FileStream(staged, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                        {
                            output.Write(bytes, 0, bytes.Length);
                            output.Flush(true);
                        }
                        if (!Read().Matches(expected))
                            throw new IOException("外观存档已被其他程序修改，请重新查看名称列表。");
                        if (expected.Contents == null)
                            File.Move(staged, file);
                        else
                            File.Replace(staged, file, null);
                    }
                    finally
                    {
                        if (File.Exists(staged)) File.Delete(staged);
                    }
                }
                finally
                {
                    if (locked) mutex.ReleaseMutex();
                }
            }
        }

        private static byte[] Serialize(SortedDictionary<string, ShapeValues> entries)
        {
            var text = new StringBuilder(Header).Append("\r\n");
            foreach (var entry in entries)
            {
                text.Append(Convert.ToBase64String(Utf8.GetBytes(entry.Key))).Append('\t')
                    .Append(Convert.ToBase64String(entry.Value.Format())).Append("\r\n");
            }
            byte[] bytes = Utf8.GetBytes(text.ToString());
            if (bytes.Length > MaximumBytes)
                throw new IOException("外观存档文件太大。");
            return bytes;
        }

        private void AssertPlainPath()
        {
            for (string current = file; current != null; current = Path.GetDirectoryName(current))
            {
                FileAttributes attributes;
                try { attributes = File.GetAttributes(current); }
                catch (FileNotFoundException) { continue; }
                catch (DirectoryNotFoundException) { continue; }
                if ((attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("外观存档路径含链接或重解析点。");
            }
        }
    }
}
