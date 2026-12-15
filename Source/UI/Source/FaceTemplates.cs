using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

internal static class BuiltInFaceTemplates
{
    internal static readonly FaceTemplate[] All = {
        new FaceTemplate { Name = "038", BuiltIn = true, Config =
            "model=8050969BEB47098F\nstate=44E21C90\npreset=E6B50A84\nhead=A392AAD2\neyes=9489247F\n" +
            "brows=A6506F23\nlashes=DA4D2C04\nhair=9B192BF8\nbrowColor=534012C7\nhairColor=308D35FE\n" +
            "lashColor=72C83830\nskinKit=C132B33B\nteeth=9A20772D\neyeMask=ADB206B7\n" },
        new FaceTemplate { Name = "短发造型师", BuiltIn = true, Config =
            "model=A91C77914AB32D95\nstate=44E21C90\npreset=13B56228\nhead=EDD4EE2E\neyes=0247D7BB\n" +
            "brows=ED030E9A\nlashes=B5D23A86\nhair=64478C1F\nbrowColor=00000000\nhairColor=B5256ED9\n" +
            "lashColor=72C83830\nskinKit=00000000\nteeth=9A20772D\neyeMask=ADB206B7\n" },
        new FaceTemplate { Name = "Pricilla", BuiltIn = true, Config =
            "model=60C2ED33168CA0AB\nstate=44E21C90\npreset=FBC7C9A2\nhead=E4BD82D4\neyes=E56F0FF0\n" +
            "brows=00000000\nlashes=00000000\nhair=9E2DD625\nbrowColor=00000000\nhairColor=00000000\n" +
            "lashColor=00000000\nskinKit=00000000\nteeth=00000000\neyeMask=00000000\n" }
    };
}

internal sealed class FaceTemplate
{
    public string Name { get; set; }
    public string Config { get; set; }
    [ScriptIgnore]
    public bool BuiltIn { get; set; }

    public override string ToString() { return Name + (BuiltIn ? "（内置）" : ""); }
}

internal sealed class FaceTemplateStore
{
    private const int Limit = 96;
    private const int FileLimit = 65536;
    internal const int NameLimit = 40;
    private readonly string path;
    private readonly string mutexName;
    private readonly JavaScriptSerializer json = new JavaScriptSerializer { MaxJsonLength = FileLimit, RecursionLimit = 8 };

    internal FaceTemplateStore(string path)
    {
        this.path = Path.GetFullPath(path);
        using (SHA256 hash = SHA256.Create())
            mutexName = "Local\\NuanNuanFaceTemplates-" + BitConverter.ToString(hash.ComputeHash(Encoding.UTF8.GetBytes(this.path.ToUpperInvariant())));
    }

    internal List<FaceTemplate> Read()
    {
        string content;
        try {
            using (var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) {
                if (input.Length > FileLimit) throw new InvalidDataException("自定义模板文件超过允许大小。");
                using (var reader = new StreamReader(input, new UTF8Encoding(false, true))) content = reader.ReadToEnd();
            }
        } catch (FileNotFoundException) {
            return new List<FaceTemplate>();
        } catch (DirectoryNotFoundException) {
            return new List<FaceTemplate>();
        } catch (DecoderFallbackException) {
            throw new InvalidDataException("自定义模板文件的编码有误。");
        }
        List<FaceTemplate> templates;
        try { templates = json.Deserialize<List<FaceTemplate>>(content); }
        catch (ArgumentException) { throw new InvalidDataException("自定义模板文件的格式有误。"); }
        catch (InvalidOperationException) { throw new InvalidDataException("自定义模板文件的格式有误。"); }

        if (templates == null || templates.Count > Limit) throw new InvalidDataException("自定义模板文件的格式或数量有误。");
        // A user could already have saved a template called Pricilla before
        // it became built in. Keep that entire personal library readable.
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (FaceTemplate template in templates) {
            if (template == null || !ValidName(template.Name) || !names.Add(template.Name))
                throw new InvalidDataException("自定义模板文件含无效或重复名称。");
            try { template.Config = FaceImport.Parse(template.Config).Config(); }
            catch (FormatException) { throw new InvalidDataException("自定义模板文件含无效的换脸数据。"); }
        }
        return templates;
    }

    internal void Add(string name, FaceImport face)
    {
        name = name.Trim();
        if (!ValidName(name)) throw new InvalidDataException("模板名称需要 1–40 个字符。");
        Change(templates => {
            if (BuiltInFaceTemplates.All.Concat(templates).Any(item => SameName(item, name)))
                throw new InvalidDataException("同名模板已存在，请使用其他名称。");
            if (templates.Count >= Limit) throw new InvalidDataException("自定义模板已达到 96 项上限。");
            templates.Add(new FaceTemplate { Name = name, Config = face.Config() });
        });
    }

    internal void Remove(string name)
    {
        Change(templates => {
            if (templates.RemoveAll(item => SameName(item, name)) == 0)
                throw new InvalidDataException("这个自定义模板已不存在。");
        });
    }

    private static bool ValidName(string name)
    {
        return !String.IsNullOrWhiteSpace(name) && name.Length <= NameLimit &&
            name == name.Trim() && !name.Any(Char.IsControl);
    }

    private static bool SameName(FaceTemplate item, string name)
    {
        return String.Equals(item.Name, name, StringComparison.OrdinalIgnoreCase);
    }

    private void Change(Action<List<FaceTemplate>> change)
    {
        using (var mutex = new Mutex(false, mutexName)) {
            bool locked;
            try { locked = mutex.WaitOne(0); }
            catch (AbandonedMutexException) { locked = true; }
            if (!locked) throw new IOException("另一个工作台正在编辑模板，请重试。");
            try {
                List<FaceTemplate> templates = Read();
                change(templates);
                string directory = Path.GetDirectoryName(path);
                Directory.CreateDirectory(directory);
                string temporary = Path.Combine(directory, ".templates-" + Guid.NewGuid().ToString("N") + ".tmp");
                try {
                    byte[] content = Encoding.UTF8.GetBytes(json.Serialize(templates));
                    if (content.Length > FileLimit) throw new IOException("自定义模板文件超过允许大小。");
                    using (var output = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                        output.Write(content, 0, content.Length);
                        output.Flush(true);
                    }
                    if (File.Exists(path)) File.Replace(temporary, path, null);
                    else File.Move(temporary, path);
                } finally {
                    if (File.Exists(temporary)) File.Delete(temporary);
                }
            } finally { mutex.ReleaseMutex(); }
        }
    }
}
