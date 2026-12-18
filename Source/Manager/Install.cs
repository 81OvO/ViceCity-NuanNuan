using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

// All journal entries use paths relative to the checked installation directory.
// Creation and deletion are both transactions. A pending transaction is
// reversed on the next call unless the corresponding history rename committed it.
public static class Install
{
    public sealed class Conflict : IOException
    {
        internal Conflict(string message) : base(message) { }
    }

    // NN3 records belong only to the selected paths and workbench payload.
    // A verified legacy record is read in place and never rewritten as NN3.
    internal sealed class Scope
    {
        internal readonly string Current;
        readonly Func<string,bool> legacy;
        internal readonly Scope PreviousRetained;
        internal readonly Dictionary<string,string> RetainedFiles;
        internal Scope(string current, Func<string,bool> legacy, Scope previousRetained = null, Dictionary<string,string> retainedFiles = null)
        {
            if (current == null || !Regex.IsMatch(current, @"\A[A-F0-9]{64}\z"))
                throw new ArgumentException("工作台安装记录指纹无效。");
            Current = current;
            this.legacy = legacy;
            PreviousRetained = previousRetained;
            RetainedFiles = retainedFiles ?? Manifest.Files;
        }

        internal bool Accepts(string header)
        {
            if (header == null || !Regex.IsMatch(header, @"\ANN[23][+-]\|(?!00000000)[0-9]{8}\|") )
                return false;
            var stored = header.Substring(14);
            if (header[2]=='3') return stored == Current;
            return legacy != null && Regex.IsMatch(stored,@"\A[a-z0-9][a-z0-9._-]{0,47}\|[A-F0-9]{64}\z")
                && legacy(stored);
        }
    }

    // The caller keeps the checked game read-locked. Recheck runs under
    // a named lock for the selected installation directory.
    internal sealed class Context
    {
        internal readonly Scope Binding;
        internal readonly Action<string,string,string> Validate;
        internal readonly Action Recheck;
        internal bool PreserveData = false;
        internal Context(Scope scope, Action<string,string,string> validate, Action recheck)
        {
            if (scope == null || recheck == null)
                throw new ArgumentException("缺少工作台安装记录指纹或复核步骤。");
            Binding = scope; Validate = validate; Recheck = recheck;
        }
    }
    internal const string Retained = "retained";
    const string Missing = "-";
    internal const string VaultName = ".nuannuan-independent-backups";
    internal const string Game = "game_scarlett_master.exe";
    static readonly StringComparer IgnoreCase = StringComparer.OrdinalIgnoreCase;
    static readonly Encoding Utf8 = new UTF8Encoding(false, true);
    static readonly Regex Allowed = new Regex(
        @"\A(?:mods\\(?:NuanNuanRuntime\.dll|nuannuan-(?:palette|shape|face)\.cfg)" +
        @"|人物工作台\\(?:NuanNuanStudio\.exe|(?:Apply|Palette|Studio\.Common)\.ps1)" +
        @"|人物版本\\(?:roles\.json|NuanNuan(?:038Palette|Role\.Common)\.ps1|Studio\\NuanNuanRuntime\.dll))\z",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

    static FileAttributes? Attributes(string path)
    {
        try
        {
            var attr = File.GetAttributes(path);
            if ((attr & FileAttributes.ReparsePoint) != 0)
                throw new IOException("不接受符号链接、目录联接或其他重解析点：" + path);
            return attr;
        }
        catch (FileNotFoundException) { return null; }
        catch (DirectoryNotFoundException) { return null; }
    }

    // Check existing ancestors as well as the leaf. Allow missing children.
    public static string CheckPath(string path)
    {
        if (String.IsNullOrEmpty(path) || !Regex.IsMatch(path, @"\A[A-Za-z]:[\\/]"))
            throw new IOException("请选择本地盘符下的绝对路径：" + path);
        string full = Path.GetFullPath(path);
        string cur = Path.GetPathRoot(full);
        foreach (string part in full.Substring(cur.Length).Split(new char[] {'\\'}, StringSplitOptions.RemoveEmptyEntries))
        {
            if (part.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 || part.EndsWith(".") || part.EndsWith(" ") ||
                Regex.IsMatch(part, @"\A(?:CON|AUX|PRN|NUL|COM[1-9]|LPT[1-9]) *(?:\.|\z)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant))
                throw new IOException("不支持的文件名：" + part);
            cur = Path.Combine(cur, part);
            var a = Attributes(cur);
            if (a.HasValue && cur.Length < full.TrimEnd('\\').Length && (a.Value & FileAttributes.Directory) == 0)
                throw new IOException("目录名被文件占用：" + cur);
        }
        return cur;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct HandleInfo
    {
        public uint Attr, CreatedLo, CreatedHi, ReadLo, ReadHi, WriteLo, WriteHi;
        public uint Volume, LengthHi, LengthLo, Links, IdHi, IdLo;
    }

    [DllImport("kernel32.dll",SetLastError=true)]
    static extern bool GetFileInformationByHandle(SafeFileHandle file, out HandleInfo info);

    public static bool IsHardLinked(string path)
    {
        path = CheckPath(path);
        if (!Attributes(path).HasValue) return false;
        using (var stream = File.Open(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
        {
            HandleInfo info;
            if (!GetFileInformationByHandle(stream.SafeFileHandle,out info))
                throw new IOException("无法验证文件的硬链接状态：" + path, new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error()));
            return info.Links>1;
        }
    }

    static string Target(string root, string rel)
    {
        if (!Allowed.IsMatch(rel)) throw new IOException("不允许安装或恢复此文件：" + rel);
        return CheckPath(Path.Combine(root, rel));
    }

    static string Digest(Stream input)
    {
        using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(input)).Replace("-", "");
    }

    static string Hash(string file)
    {
        var a = Attributes(CheckPath(file));
        if (!a.HasValue) return Missing;
        if ((a.Value & FileAttributes.Directory) != 0) throw new IOException("文件名被目录占用：" + file);
        using (var f = File.OpenRead(file)) return Digest(f);
    }

    static void Match(string file, string expected)
    {
        if (Hash(file) != expected) throw new IOException("文件已改变或校验失败，请先检查：" + file);
    }

    static void Stage(string source, string dest, string expected)
    {
        // Copy to a new private file, never open an existing file for writing.
        using (var src = File.OpenRead(CheckPath(source)))
        using (var dst = new FileStream(dest, FileMode.CreateNew, FileAccess.Write, FileShare.None))
        {
            src.CopyTo(dst);
            dst.Flush(true);
        }
        Match(dest, expected);
    }

    internal sealed class Change
    {
        internal string Rel, Before, After, Source;
    }

    internal sealed class Plan
    {
        internal int Id;
        internal bool Undo;
        internal List<Change> Files = new List<Change>();
        internal HashSet<string> Dirs = new HashSet<string>(IgnoreCase);

        internal string Name { get { return Id.ToString("D8", CultureInfo.InvariantCulture); } }

        internal void Save(string dir, string binding)
        {
            var text = new StringBuilder();
            text.Append(Undo ? "NN3-|":"NN3+|").Append(Name).Append('|').Append(binding).Append('\n');
            foreach (string folder in Dirs) text.Append("D|").Append(folder).Append('\n');
            foreach (Change f in Files)
                text.Append(f.Rel).Append('|').Append(f.Before).Append('|').Append(f.After).Append('\n');
            var bytes = Utf8.GetBytes(text.ToString());
            using (var stream = new FileStream(Path.Combine(dir,"plan.txt"),FileMode.CreateNew,FileAccess.Write,FileShare.None))
            using (var input = new MemoryStream(bytes))
            {
                stream.Write(bytes, 0, bytes.Length);
                var stamp = Utf8.GetBytes(Digest(input));
                stream.Write(stamp, 0, stamp.Length);
                stream.Flush(true);
            }
        }

        internal static Plan Load(string root, string dir, Scope scope, bool retained = false)
        {
            string file = CheckPath(Path.Combine(dir,"plan.txt"));
            if (new FileInfo(file).Length > 262144) throw new IOException("备份清单过大：" + file);
            var text = File.ReadAllText(file, Utf8);
            var plan = retained ? ParseRetained(text,scope) : Parse(text,scope);
            foreach (var change in plan.Files) Target(root,change.Rel);
            return plan;
        }

        // Only a completed first-install receipt may carry ownership of data.
        // It never enters recovery, undo, or the current installation chain.
        internal static Plan ParseRetained(string all, Scope scope)
        {
            int pos = all.IndexOf('\n');
            string header = pos < 0 ? "" : all.Substring(0,pos);
            var matched = scope;
            while (matched.PreviousRetained != null && !matched.Accepts(header))
                matched = matched.PreviousRetained;
            var plan = Parse(all, matched);
            var manifest = matched.RetainedFiles;
            if (plan.Undo || plan.Id != 1 || plan.Files.Count != 9 || manifest.Count != 9)
                throw new IOException("保留资料的安装记录不完整，请使用原版管理器核对。");
            foreach (var row in plan.Files)
            {
                string expected;
                if (row.Before != Missing || !manifest.TryGetValue(@"Studio\"+row.Rel, out expected) || row.After != expected)
                    throw new IOException("保留资料的安装记录与对应版本不符。");
            }
            return plan;
        }

        internal static Plan Parse(string all, Scope scope)
        {
            var bad = new IOException("罪城暖暖备份清单不完整或已损坏，请保留备份并检查。");
            if (String.IsNullOrEmpty(all) || all.Length > 262144) throw bad;
            int pos = all.LastIndexOf('\n');
            if (pos < 0) throw bad;
            using (var data = new MemoryStream(Utf8.GetBytes(all.Substring(0,pos+1))))
                if (Digest(data) != all.Substring(pos+1)) throw bad;
            string[] lines = all.Substring(0,pos).Split('\n');
            if (lines[0].StartsWith("NN1", StringComparison.Ordinal))
                throw new IOException("旧版 NN1 记录缺少工作台和目录信息。请在原目录核对后用原管理器处理，勿复制记录。");
            if (!scope.Accepts(lines[0]))
                throw new IOException("无法确认记录归属。请核对原工作台包、运行目录、游戏目录和记录格式。");
            var p = new Plan { Id = Int32.Parse(lines[0].Substring(5,8), CultureInfo.InvariantCulture), Undo = lines[0][3]=='-' };
            if (p.Id == 0 || (!p.Undo && lines.Length < 2)) throw bad;
            var seen = new HashSet<string>(IgnoreCase);
            for (int i=1; i<lines.Length; i++)
            {
                var fields = lines[i].Split('|');
                if (fields.Length==2 && fields[0]=="D") { p.Dirs.Add(fields[1]); continue; }
                if (fields.Length!=3 || !seen.Add(fields[0])) throw bad;
                if (!Allowed.IsMatch(fields[0])) throw bad;
                for (int j=1;j<=2;j++) if (!Regex.IsMatch(fields[j], @"\A(?:-|[0-9A-F]{64})\z")) throw bad;
                if (fields[1]==fields[2] || (!p.Undo && fields[2]==Missing)) throw bad;
                p.Files.Add(new Change { Rel=fields[0], Before=fields[1], After=fields[2] });
            }
            foreach (string folder in p.Dirs)
            {
                bool known = false;
                foreach (Change c in p.Files)
                    if (c.Rel.StartsWith(folder+"\\",StringComparison.OrdinalIgnoreCase)) { known=true; break; }
                if (!known) throw bad;
            }
            return p;
        }
    }

    static string Part(string dir, int i, string suffix)
    {
        return CheckPath(Path.Combine(dir, i.ToString(CultureInfo.InvariantCulture) + suffix));
    }

    static void RemoveEmpty(string dir)
    {
        try { if (Directory.Exists(CheckPath(dir))) Directory.Delete(dir, false); }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }

    static void TrimDirs(string root, Plan p)
    {
        var dirs = new List<string>(p.Dirs);
        dirs.Sort(delegate(string a,string b) { return b.Length.CompareTo(a.Length); });
        foreach (string d in dirs) RemoveEmpty(Path.Combine(root,d));
    }

    // Only discard known files. Never recursively remove a user directory.
    static void Clean(string dir, Plan p, bool keep)
    {
        try
        {
            for (int i=0;i<p.Files.Count;i++)
            {
                File.Delete(Part(dir,i,".old"));
                if (!keep)
                {
                    File.Delete(Part(dir,i,".new"));
                    File.Delete(Part(dir,i,".bak"));
                }
            }
            if (!keep)
            {
                File.Delete(CheckPath(Path.Combine(dir,"plan.txt")));
                RemoveEmpty(dir);
            }
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }

    static string Temp(string vault)
    {
        return Path.Combine(vault, "tmp-" + Guid.NewGuid().ToString("N"));
    }

    static void Discard(string dir, Plan p)
    {
        string tmp = Temp(Path.GetDirectoryName(dir));
        Directory.Move(dir, tmp);
        Clean(tmp,p,false);
    }

    // The portable preview installs only explicit, known files. Its journal
    // must pass the same allowlist before interrupted work can be recovered.
    internal static void CheckPlan(Plan p, Action<string,string,string> validate)
    {
        if (validate == null) return;
        foreach (var c in p.Files)
        {
            string before = p.Undo ? c.After : c.Before;
            string after = p.Undo ? c.Before : c.After;
            validate(c.Rel, before == Missing ? "" : before, after);
        }
    }

    static bool Recover(string root, string vault, Context context)
    {
        string pending = CheckPath(Path.Combine(vault, "pending"));
        if (!Directory.Exists(pending)) return false;
        Plan p = Plan.Load(root,pending,context.Binding);
        CheckPlan(p,context.Validate);
        string history = CheckPath(Path.Combine(vault,p.Name));
        if (p.Undo && !Directory.Exists(history))
        {
            // Undo already committed by the history rename.
            Discard(pending,p);
            return true;
        }
        for (int i=p.Files.Count-1;i>=0;i--)
        {
            Change c = p.Files[i];
            string target = Target(root,c.Rel);
            string next = Part(pending,i,".new"), old = Part(pending,i,".old");
            if (c.After!=Missing && !File.Exists(next))
            {
                Match(target,c.After);
                File.Move(target,next);
            }
            if (File.Exists(old))
            {
                Match(old,c.Before);
                Match(target,Missing);
                File.Move(old,target);
            }
        }
        TrimDirs(root,p);
        Discard(pending,p);
        return true;
    }

    static void Execute(string root, string vault, Plan p, Plan prior, Context context)
    {
        string stage = Temp(vault), pending = Path.Combine(vault,"pending");
        string history = Path.Combine(vault,p.Name);
        // A final undo can atomically retain the original metadata-only plan
        // when personal data remains. This is not an undoable history layer.
        string retained = CheckPath(Path.Combine(vault, Retained));
        bool keep = p.Undo && p.Id == 1 && context.PreserveData && !Directory.Exists(retained);
        string retired = keep ? retained : Temp(vault);
        Directory.CreateDirectory(stage);
        try
        {
            for (int i=0;i<p.Files.Count;i++)
            {
                Change c = p.Files[i];
                string target = Target(root,c.Rel);
                if (c.Before!=Missing && (File.GetAttributes(target)&FileAttributes.ReadOnly)!=0)
                    throw new IOException("目标为只读文件。请自行备份并移走后再试，勿修改共享硬链接的属性：" + c.Rel);
                for (string rel = Path.GetDirectoryName(c.Rel); !String.IsNullOrEmpty(rel); rel=Path.GetDirectoryName(rel))
                    if (!Directory.Exists(Path.Combine(root,rel))) p.Dirs.Add(rel);
                if (c.After!=Missing) Stage(c.Source,Part(stage,i,".new"),c.After);
                if (!p.Undo && c.Before!=Missing) Stage(target,Part(stage,i,".bak"),c.Before);
            }
            p.Save(stage,context.Binding.Current);
            Directory.Move(stage,pending);
        }
        catch { Clean(stage,p,false); throw; }

        try
        {
            for (int i=0;i<p.Files.Count;i++)
            {
                Change c = p.Files[i];
                string target = Target(root,c.Rel);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                Match(target,c.Before);
                if (c.Before!=Missing)
                {
                    File.Move(target, Part(pending,i,".old"));
                    Match(Part(pending,i,".old"),c.Before);
                }
                if (c.After!=Missing) File.Move(Part(pending,i,".new"),target);
                Match(target,c.After);
            }
            if (p.Undo) Directory.Move(history,retired);
            else Directory.Move(pending,history);
        }
        catch (Exception e)
        {
            try { Recover(root,vault,context); }
            catch (Exception r)
            {
                throw new IOException("变更失败：" + e.Message + "\r\n恢复尚未完成：" + r.Message +
                    "\r\n请保留 " + VaultName + "，排除占用或权限问题后重试。", e);
            }
            throw new IOException("变更失败，已回滚：" + e.Message,e);
        }
        if (!p.Undo) { Clean(history,p,true); return; }
        TrimDirs(root,prior);
        if (!keep) Clean(retired,prior,false);
        // If final cleanup fails, Recover notices the committed undo next time.
        try { Discard(pending,p); }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }

    static int Last(string vault)
    {
        if (!Directory.Exists(vault)) return 0;
        int max = 0;
        foreach (string path in Directory.GetDirectories(vault))
        {
            string name = Path.GetFileName(path);
            if (!Regex.IsMatch(name,@"\A[0-9]{8}\z")) continue;
            CheckPath(path);
            max = Math.Max(max,Int32.Parse(name,CultureInfo.InvariantCulture));
        }
        return max;
    }

    // Never append to an incompatible chain, even after a manual removal.
    internal static bool CheckHistory(string root, Scope scope, int count, Action<string,string,string> validate)
    {
        string vault = CheckPath(Path.Combine(root,VaultName));
        if (File.Exists(vault)) throw new IOException("备份目录名被文件占用：" + vault);
        if (!Directory.Exists(vault)) return false;
        int layers = 0, last = Last(vault);
        bool pending = false;
        foreach (string path in Directory.GetFileSystemEntries(vault))
        {
            string name = Path.GetFileName(CheckPath(path));
            if (!Directory.Exists(path)) throw new IOException("备份目录中有未知文件，请保留并检查：" + name);
            if (Regex.IsMatch(name,@"\Atmp-[a-f0-9]{32}\z")) continue;
            if (name != "pending" && name != Retained && !Regex.IsMatch(name,@"\A[0-9]{8}\z"))
                throw new IOException("检测到未知的安装记录目录：" + name);
            var p = Plan.Load(root,path,scope,name == Retained);
            if (name != Retained) CheckPlan(p,validate);
            if (!p.Undo && p.Id == 1 && p.Files.Count != count)
                throw new IOException("首次安装记录缺少组件，无法核实来源。");
            if (name == "pending")
            {
                if (p.Id != last+1 && !(p.Undo && p.Id == last))
                    throw new IOException("待恢复记录与安装历史不一致。");
                pending = true;
            }
            else if (p.Undo || (name == Retained ? p.Id != 1 : p.Name != name))
                throw new IOException("工作台安装记录编号或类型不正确。");
            else if (name != Retained) layers++;
        }
        if (layers != last) throw new IOException("安装历史不连续，请保留记录并检查。");
        return layers > 0 || pending;
    }

    // Check the actual subtrees too, including other game sources.
    // Never follow a junction.
    internal static void CheckGameRoots(string root, string game)
    {
        var dirs = new Stack<string>();
        foreach (var name in new[] {"mods","NuanNuanNpcReader","人物工作台","人物版本",VaultName}) {
            string dir = CheckPath(Path.Combine(root,name));
            if (!String.IsNullOrEmpty(game) && (game+"\\").StartsWith(dir+"\\",StringComparison.OrdinalIgnoreCase))
                throw new IOException("游戏源位于工作台管理目录内。请核对游戏路径：" + dir);
            if (Directory.Exists(dir)) dirs.Push(dir);
        }
        while (dirs.Count > 0) {
            string dir = CheckPath(dirs.Pop());
            if (File.Exists(CheckPath(Path.Combine(dir,Game))))
                throw new IOException("工作台管理目录内发现游戏源，已停止操作：" + dir);
            foreach (string child in Directory.EnumerateDirectories(dir)) dirs.Push(child);
        }
    }

    // Prevent simultaneous writes to the same directory, even when two
    // managers have different payloads. No file is created by this gate.
    sealed class WriteGate : IDisposable
    {
        readonly System.Threading.Mutex gate;
        internal WriteGate(string root)
        {
            if (!Directory.Exists(root)) throw new IOException("运行目录不存在。");
            string name;
            using (var data = new MemoryStream(Utf8.GetBytes(root.ToUpperInvariant())))
                name = @"Global\NuanNuan.Install." + Digest(data);
            gate = new System.Threading.Mutex(false,name);
            bool acquired = false;
            try
            {
                try { acquired = gate.WaitOne(0); }
                catch (System.Threading.AbandonedMutexException) { acquired = true; }
                if (!acquired) throw new IOException("此目录正由另一管理器操作，请稍后重试。");
                CheckGameRoots(root,null);
            }
            catch
            {
                if (acquired) gate.ReleaseMutex();
                gate.Dispose();
                throw;
            }
        }

        public void Dispose() { gate.ReleaseMutex(); gate.Dispose(); }
    }
    static string Start(string root, string vault, Context context)
    {
        if (File.Exists(vault)) throw new IOException("备份目录名被文件占用：" + vault);
        context.Recheck();
        if (!Recover(root,vault,context)) return "";
        context.Recheck();
        return "已处理上次中断的操作。\r\n";
    }

    internal static string Apply(string root, IDictionary<string,string> sources, bool replace, Context context)
    {
        root = CheckPath(root);
        if (root.Length<=3) throw new IOException("请选择具体的程序文件夹。");
        using (new WriteGate(root))
        {
            string vault = CheckPath(Path.Combine(root,VaultName));
            string status = Start(root,vault,context);
            if (sources.Count==0) throw new IOException("缺少安装文件。");
            var p = new Plan();
            var conflicts = new List<string>();
            int kept = 0;
            foreach (var item in new SortedDictionary<string,string>(sources, IgnoreCase))
            {
                string path = Target(root,item.Key);
                string before = Hash(path), after = Hash(item.Value);
                if (after==Missing) throw new IOException("找不到安装来源：" + item.Key);
                if (context.Validate != null) context.Validate(item.Key, before == Missing ? "" : before, after);
                if (before==after) continue;
                if (before!=Missing)
                {
                    if (item.Key.EndsWith(".cfg",StringComparison.OrdinalIgnoreCase)) { kept++; continue; }
                    conflicts.Add(item.Key);
                }
                p.Files.Add(new Change { Rel=item.Key, Before=before, After=after, Source=item.Value });
            }
            if (!replace && conflicts.Count>0) throw new Conflict("检测到同名文件冲突，尚未替换。\r\n" + String.Join("\r\n",conflicts));
            if (p.Files.Count==0) return status + "安装文件均已就绪，保留现有配置，未新增备份。";
            p.Id = checked(Last(vault)+1);
            if (p.Id>99999999) throw new IOException("备份次数超出范围。");
            try { Execute(root,vault,p,null,context); }
            finally { RemoveEmpty(vault); }
            return status+"安装完成，写入 "+p.Files.Count+" 个文件，备份替换 "+conflicts.Count+" 个，保留已有配置 "+kept+" 个。\r\n恢复记录位于 "+VaultName+"\\"+p.Name+"。";
        }
    }

    internal static string Undo(string root, Context context)
    {
        root = CheckPath(root);
        if (root.Length<=3) throw new IOException("请选择具体的程序文件夹。");
        using (new WriteGate(root))
        {
            string vault = CheckPath(Path.Combine(root,VaultName));
            string status = Start(root,vault,context);
            if (status.Length != 0) return status+"请重新检查后再决定是否继续撤销。";
            var p = new Plan { Id=Last(vault), Undo=true };
            if (p.Id==0) return status+"未找到可撤销的罪城暖暖安装记录，未删除任何文件。";
            string history = Path.Combine(vault,p.Name);
            Plan prior = Plan.Load(root, history, context.Binding);
            CheckPlan(prior,context.Validate);
            if (prior.Id!=p.Id || prior.Undo) throw new IOException("备份编号或类型不正确。");
            int kept = 0;
            for (int i=0;i<prior.Files.Count;i++)
            {
                Change c = prior.Files[i];
                string path = Target(root,c.Rel);
                string before = Hash(path);
                if (before==c.Before) continue;
                if (before!=Missing && before!=c.After)
                {
                    if (c.Rel.EndsWith(".cfg",StringComparison.OrdinalIgnoreCase)) { kept++; continue; }
                    throw new IOException("安装后文件已被更改，已停止撤销。请先另存并移走该文件，再重试：" + c.Rel);
                }
                string source = Part(history,i,".bak");
                if (c.Before!=Missing) Match(source,c.Before);
                p.Files.Add(new Change { Rel=c.Rel, Before=before, After=c.Before, Source=source });
            }
            Execute(root,vault,p,prior,context);
            RemoveEmpty(vault);
            return status+"已撤销安装记录 "+p.Name+"，恢复或移除 "+p.Files.Count+" 个文件，保留已修改配置 "+kept+" 个。\r\n"+
                (Last(vault)==0 ? "已无更早记录。个人资料如有保留，其归属记录也会保留。" : "仍有更早记录，可继续逐次撤销。");
        }
    }
}
