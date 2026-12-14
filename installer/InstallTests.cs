using System;
using System.IO;
using System.Collections.Generic;
using System.Runtime.InteropServices;
class InstallTests
{
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern bool CreateHardLink(string dest, string src, IntPtr sec);
    static void Write(string path,string data)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        File.WriteAllText(path,data);
    }
    static int count;
    static void OK(bool b, string name)
    {
        if(!b)throw new Exception(name);
        Console.WriteLine("PASS "+(++count)+" "+name);
    }
    static void Fails(Action action,string name,string phrase)
    {
        try { action(); }
        catch(IOException e)
        {
            OK(e.Message.Contains(phrase),name+" ["+e.GetType().Name+"]");
            return;
        }
        throw new Exception("Unexpected success "+name);
    }
    public static void Main(string[] args)
    {
        string w = Path.GetFullPath(args[0]);
        string root=w+@"\测试 环境", pkg=w+@"\镜绘 测试包", vault=@"\.jinghui-backups";
        string gui=@"\人物工作台\VodkaStudio.exe", cfg=@"\mods\vodka-face.cfg", lib=@"\mods\MandyLarpRuntime.dll", prev=@"\人物工作台\palette-undo.json";
        Write(root+@"\vodka.exe","host");
        Write(root+prev,"private");
        Write(root+cfg,"old settings");
        Write(w+@"\original","shared");
        Directory.CreateDirectory(Path.GetDirectoryName(root+lib));
        if (!CreateHardLink(root+lib,w+@"\original",IntPtr.Zero)) throw new Exception("link creation");
        Write(pkg+gui,"version1");
        Write(pkg+cfg,"default");
        Write(pkg+lib,"release");
        Write(pkg+@"\人物版本\Studio\MandyLarpRuntime.dll","release");
        Write(pkg+@"\人物版本\roles.json","manifest");
        Write(pkg+@"\shvi\plugins\NpcTargetReader.asi","reader");
        Write(w+@"\dep","framework");
        var origins=new Dictionary<string,string>();
        origins.Add("shvi/shvi_crash.exe",w+@"\dep");
        OK(Install.IsHardLinked(root+lib) && !Install.IsHardLinked(root+gui),"Detect hard link and missing file");
        Fails(delegate { Install.Apply(root,pkg,origins,false); },"Conflict requires confirmation","同名文件冲突");
        OK(!Directory.Exists(root+vault) && !File.Exists(root+gui),"No preflight writes");
        origins.Add(@"..\evil.dll",w+@"\dep");
        Fails(delegate { Install.Apply(root,pkg,origins,true); },"Traversal blocked","不允许");
        origins.Remove(@"..\evil.dll");
        origins.Add(@"game-input\game_scarlett_master.exe",w+@"\dep");
        Fails(delegate { Install.Apply(root,pkg,origins,true); },"Game file blocked","不允许");
        origins.Remove(@"game-input\game_scarlett_master.exe");
        using (File.OpenRead(root+@"\vodka.exe"))
            Fails(delegate { Install.Apply(root,pkg,origins,true); },"Host exclusion","占用");
        Fails(delegate { Install.CheckPath(w+@"\junction\absent\file"); },"Ancestor junction blocked","重解析");
        Write(root+gui,"preceding");
        File.SetAttributes(root+gui,FileAttributes.ReadOnly);
        Fails(delegate { Install.Apply(root,pkg,origins,true); },"Read-only target blocked","只读");
        File.SetAttributes(root+gui,FileAttributes.Normal);
        using (File.OpenRead(root+gui))
            Fails(delegate { Install.Apply(root,pkg,origins,true); },"Mid-apply lock rollback","已回滚");
        OK(Install.IsHardLinked(root+lib) && File.ReadAllText(root+lib)=="shared" && !Directory.Exists(root+vault) && !Directory.Exists(root+@"\shvi"),"Pre-install files, links, directories restored");
        Console.WriteLine(Install.Apply(root,pkg,origins,true));
        OK(!Install.IsHardLinked(root+lib) && File.ReadAllText(root+lib)=="release" && File.ReadAllText(w+@"\original")=="shared","Private replacement");
        OK(File.ReadAllText(root+cfg)=="old settings" && File.ReadAllText(root+prev)=="private","Existing defaults and user records preserved");
        OK(File.ReadAllText(root+@"\shvi\shvi_crash.exe")=="framework","Separate import");
        OK(Install.Apply(root,pkg,origins,false).Contains("未新增"),"Idempotent");
        Write(pkg+gui,"version2");
        Console.WriteLine(Install.Apply(root,pkg,origins,true));
        OK(!File.ReadAllText(root+vault+@"\00000002\plan.txt").Contains(w),"No absolute paths in journal");
        string relocated=w+@"\移动后的 新目录";
        Directory.Move(root,relocated);
        root=relocated;
        string backup=root+vault+@"\00000002\0.bak";
        Write(backup,"tamper");
        Fails(delegate { Install.Undo(root); },"Corrupt backup blocked","校验失败");
        Write(backup,"version1");
        Write(root+gui,"user change");
        Fails(delegate { Install.Undo(root); },"Drift protected","已被更改");
        Write(root+gui,"version2");
        Console.WriteLine(Install.Undo(root));
        OK(File.ReadAllText(root+gui)=="version1","Relocated upgrade undo");
        using (File.OpenRead(root+gui))
            Fails(delegate { Install.Undo(root); },"Mid-undo lock rollback","已回滚");
        OK(File.ReadAllText(root+lib)=="release" && File.Exists(root+@"\shvi\shvi_crash.exe") && File.Exists(root+vault+@"\00000001\plan.txt"),"Rollback retained prior history");
        Console.WriteLine(Install.Undo(root));
        OK(File.ReadAllText(root+gui)=="preceding" && File.ReadAllText(root+lib)=="shared" && !Install.IsHardLinked(root+lib) && !Directory.Exists(root+vault) && !Directory.Exists(root+@"\shvi"),"Undo restores private file copies and removes managed directories");
        OK(File.ReadAllText(root+cfg)=="old settings" && File.ReadAllText(root+prev)=="private","Undo preserves data");
        OK(Install.Undo(root).Contains("未找到"),"No history");
        root=w+@"\clean";Write(root+@"\vodka.exe","host");
        Console.WriteLine(Install.Apply(root,pkg,origins,false));
        OK(File.ReadAllText(root+cfg)=="default","Default seeded on clean install");
        Write(root+cfg,"my settings");
        Console.WriteLine(Install.Undo(root));
        OK(File.ReadAllText(root+cfg)=="my settings" && !Directory.Exists(root+@"\人物工作台"),"Altered defaults retained on uninstall");
    }
}
