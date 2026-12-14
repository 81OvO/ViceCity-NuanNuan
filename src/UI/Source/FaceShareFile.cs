using System;
using System.IO;
using System.Linq;
using System.Text;

internal static class FaceShareFile
{
    internal const int MaxBytes = 65536;
    private static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);

    private static string CheckPath(string path)
    {
        if (!String.Equals(Path.GetExtension(path), ".txt", StringComparison.OrdinalIgnoreCase) ||
            path.IndexOf(':', Path.GetPathRoot(path).Length) >= 0)
            throw new InvalidDataException("请选择 .txt 格式的脸模文件。");
        return Path.GetFullPath(path);
    }

    internal static FaceImport Read(string path)
    {
        byte[] data;
        using (var input = new FileStream(CheckPath(path), FileMode.Open, FileAccess.Read, FileShare.Read)) {
            if (input.Length == 0 || input.Length > MaxBytes)
                throw new InvalidDataException("脸模文件不能为空，大小上限为 64 KiB。");
            data = new byte[(int)input.Length];
            for (int offset = 0; offset < data.Length; ) {
                int count = input.Read(data, offset, data.Length - offset);
                if (count == 0) throw new EndOfStreamException("脸模文件读取不完整。");
                offset += count;
            }
        }
        string text;
        try { text = Utf8.GetString(data); }
        catch (DecoderFallbackException) { throw new InvalidDataException("脸模文件必须使用 UTF-8 编码。"); }
        if (text.Length > 0 && text[0] == '\uFEFF') text = text.Substring(1);
        text = text.Replace("\r\n", "\n");
        if (!text.EndsWith("\n", StringComparison.Ordinal)) text += "\n";

        // The clipboard also accepts raw captures and partial lists. A share
        // file must round-trip exactly, including all three makeup slots.
        if (!text.StartsWith("model=", StringComparison.Ordinal) || text.Any(c => c != '\n' && (c < '!' || c > '~')))
            throw new InvalidDataException("请选择通过“导出另存为…”生成的脸模文件。");
        FaceImport face = FaceImport.Parse(text);
        if (face.Config() != text)
            throw new InvalidDataException("脸模文件不完整或格式不符。请让分享者重新导出。");
        return face;
    }

    internal static void Write(string path, FaceImport face, bool overwrite)
    {
        path = CheckPath(path);
        if (face == null) throw new InvalidDataException("请选择有效的脸模草稿。");
        byte[] content = Utf8.GetBytes(FaceImport.Parse(face.Config()).Config());
        bool replace = overwrite && File.Exists(path);
        if (replace) {
            const string warning = "只能覆盖已导出的脸模文件。请选择其他文件名。";
            try { Read(path); }
            catch (InvalidDataException) { throw new InvalidDataException(warning); }
            catch (FormatException) { throw new InvalidDataException(warning); }
        }
        string temp = Path.Combine(Path.GetDirectoryName(path), ".face-" + Guid.NewGuid().ToString("N") + ".tmp");
        bool created = false;
        try {
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                created = true;
                output.Write(content, 0, content.Length);
                output.Flush(true);
            }
            if (replace) File.Replace(temp, path, null);
            else File.Move(temp, path);
            created = false;
        } finally {
            if (created) File.Delete(temp);
        }
    }
}
