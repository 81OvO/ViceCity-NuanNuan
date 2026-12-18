using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Drawing;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Diagnostics;
using System.Security.Cryptography;

[assembly: System.Reflection.AssemblyTitle("NuanNuan")]
[assembly: System.Reflection.AssemblyProduct("NuanNuan")]
[assembly: System.Reflection.AssemblyVersion("1.0.2.0")]
[assembly: System.Reflection.AssemblyFileVersion("1.0.2.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("1.0.2")]
[assembly: System.Reflection.AssemblyDescription("罪城暖暖工作台 · 独立版 v1.0.2 管理器")]

class Mirror : Form {
 const string Game=Install.Game, Template=@"人物版本\Studio\NuanNuanRuntime.dll";
 const string Studio=@"人物工作台\NuanNuanStudio.exe", Runtime=@"mods\NuanNuanRuntime.dll";
 static string Home=AppDomain.CurrentDomain.BaseDirectory, Payload=P(Home,"Studio");
 static string P(string a,string b){return Path.Combine(a,b);}
 static bool Eq(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
 static bool Has(string d,string file){return !String.IsNullOrEmpty(d)&&File.Exists(P(d,file));}
 static string Hash(string file){
  if(!File.Exists(file))return "";
  using(var f=File.OpenRead(Install.CheckPath(file)))using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(f)).Replace("-","");
 }
 internal static bool ValidCommand(string[] args){
  return args!=null && args.Length==3 && new[]{"/check","/install","/open","/undo"}.Contains(args[0],StringComparer.OrdinalIgnoreCase)
   && args.Skip(1).All(x=>!String.IsNullOrWhiteSpace(x)&&System.Text.RegularExpressions.Regex.IsMatch(x.Trim().Trim('"'),@"\A[A-Za-z]:[\\/]"));
 }
 internal static string Input(string path,bool installation){
  if(String.IsNullOrWhiteSpace(path))return "";
  string raw=path.Trim().Trim('"');
  if(String.IsNullOrWhiteSpace(raw)||raw=="-")throw new IOException("请明确选择运行目录和游戏目录。");
  string p=Install.CheckPath(raw);
  if(Directory.Exists(p))return p;
  if(!installation&&Eq(Path.GetFileName(p),Game))return Path.GetDirectoryName(p);
  throw new IOException(installation?"请手动选择现有运行文件夹。":"请选择游戏目录或 "+Game+"。");
 }
 static void SafeRoot(string h){
  if(h.Length<=3||!Directory.Exists(Install.CheckPath(h)))throw new IOException("请选择具体的运行文件夹。");
  string packaged=Install.CheckPath(Payload);
  if((h+"\\").StartsWith(packaged+"\\",StringComparison.OrdinalIgnoreCase))
   throw new IOException("不能将工作台安装到发布包的 Studio 目录中。");
  for(var d=new DirectoryInfo(h);d!=null;d=d.Parent){
   if(Has(d.FullName,Game))throw new IOException("运行目录位于游戏源内，请重新选择工作台安装位置。");
   if(!Eq(d.FullName,h)&&Directory.Exists(P(d.FullName,Install.VaultName)))
    throw new IOException("运行目录嵌套在已有工作台安装中，请选择原来的运行目录。");
  }
 }
 static void Writable(string path){
  Install.CheckPath(path);
  if(File.Exists(path)&&Install.IsHardLinked(path))throw new Exception("可写文件是硬链接，请先改用独立副本："+path);
 }
 static bool PersonalFiles(string root,string path){
  Writable(path);
  if(!Directory.Exists(path))return File.Exists(path)&&!Manifest.Files.ContainsKey(@"Studio\"+path.Substring(root.Length+1));
  bool personal=false;
  foreach(var p in Directory.EnumerateFileSystemEntries(path))personal|=PersonalFiles(root,p);
  return personal;
 }
 internal static void Validate(string dest,string before,string after){
  string expected;
  Manifest.Files.TryGetValue(@"Studio\"+dest,out expected);
  if(expected==null||expected!=after)throw new IOException("载荷或安装记录不属于本版，请保留现场并使用对应管理器："+dest);
  if(before!=""&&before!=expected)throw new IOException("已有旧版或未知文件，不会覆盖。请先用对应的管理器核对原安装："+dest);
 }
 static void CheckLink(string h,string g){
  SafeRoot(h);
  if((h+"\\").StartsWith(g+"\\",StringComparison.OrdinalIgnoreCase))
   throw new IOException("运行目录不能位于游戏源内。");
  // Only workbench-owned metadata can associate a different installation.
  for(var d=new DirectoryInfo(g);d!=null&&d.Parent!=null;d=d.Parent){
   if(Eq(d.FullName,h))break;
   if(Directory.Exists(P(d.FullName,Install.VaultName)))
    throw new IOException("游戏目录位于另一份工作台安装内，请核对所选路径。");
  }
  Install.CheckGameRoots(h,g);
 }
 static bool CheckEnvironment(string h,string g,Install.Scope binding){
  CheckLink(h,g);
  CheckPendingEdits(h);
  if(Manifest.Files.Count!=9||Manifest.Files.Keys.Any(k=>!k.StartsWith(@"Studio\",StringComparison.Ordinal))||
     Manifest.Files[@"Studio\"+Runtime]!=Manifest.Files[@"Studio\人物版本\Studio\NuanNuanRuntime.dll"])
   throw new IOException("工作台组件清单不完整或版本不一致。");
  foreach(string name in new[]{".nuannuan-core.state",".nuannuan-core.pending",".nuannuan-studio-backups",".jinghui-backups"}){
   string path=Install.CheckPath(P(h,name));
   if(File.Exists(path)||Directory.Exists(path))throw new IOException("检测到其他版本记录 "+name+"，请使用原管理器核对。");
  }
  bool owned=Install.CheckHistory(h,binding,Manifest.Files.Count,Validate);
  foreach(var kv in Manifest.Files){
   string dst=kv.Key.Substring(7),target=Install.CheckPath(P(h,dst));
   Writable(target);
   if(Directory.Exists(target))throw new IOException("安装文件名已被目录占用："+target);
   string current=Hash(target);
   Validate(dst,current,kv.Value);
   if(!owned&&current!="")throw new IOException("发现没有对应安装记录的工作台文件，无法确认副本归属。请勿混装："+dst);
  }
  // Compatibility checks only. These legacy names never enter the install
  // allowlist. Only the nine Studio entries may be installed.
  foreach(string name in new[]{"shvi","ScriptHookVI.dll","dinput8.dll","viper_everyone_is_mandy.dll","MandyLarpRuntime.dll",
   "NuanNuanRuntime.dll",@"人物工作台\VodkaStudio.exe",@"人物版本\Studio\MandyLarpRuntime.dll",
   @"人物版本\Vodka038Palette.ps1",@"人物版本\VodkaRole.Common.ps1"}){
   string path=Install.CheckPath(P(h,name));
   if(File.Exists(path)||Directory.Exists(path))throw new IOException("运行目录已有其他组件或旧版数据，请先核对冲突："+name);
  }
  if(Directory.EnumerateFiles(h,"*.asi").Any())throw new IOException("运行目录已有 ASI，请先核对冲突。");
  bool personal=false;
  foreach(string folder in new[]{"人物工作台","人物版本","NuanNuanNpcReader"})personal|=PersonalFiles(h,P(h,folder));
  string mods=Install.CheckPath(P(h,"mods"));
  if(File.Exists(mods))throw new IOException("mods 目录名被文件占用。");
  if(Directory.Exists(mods))foreach(string entry in Directory.EnumerateFileSystemEntries(mods)){
   string path=Install.CheckPath(entry),name=Path.GetFileName(path);
   Writable(path);
   if(File.Exists(path)){
    if(Eq(path,P(h,Runtime))||new[]{"README","README.md","README.txt",".gitkeep"}.Any(x=>Eq(x,name)))continue;
    personal=true;
    if(new[]{"nuannuan-fitness.ref","nuannuan-shape.cfg","nuannuan-scale.cfg","nuannuan-palette.cfg","nuannuan-face.cfg"}.Any(x=>Eq(x,name)))continue;
    if(Eq(name,"nuannuan-face.log")){
     byte[] marker=Encoding.ASCII.GetBytes("[StudioCore/v1]\r\n");
     using(var input=new BinaryReader(File.OpenRead(path)))if(input.ReadBytes(marker.Length).SequenceEqual(marker))continue;
    }
   }
   throw new IOException("发现其他组件或旧版数据，请先核对冲突："+path);
  }
  if(personal&&!owned&&!Directory.Exists(Install.CheckPath(P(P(h,Install.VaultName),Install.Retained))))
   throw new IOException("已有个人资料但缺少可核实的归属记录。请保留原资料，核对安装记录。");
  return personal;
 }
 static Dictionary<string,string> Plan(string h,out string info,out int pending){
  var sources=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
  var list=new List<string>();
  foreach(var kv in Manifest.Files){
   string rel=kv.Key,dst=rel.Substring(7),target=Install.CheckPath(P(h,dst));
   string current=Hash(target);
   Validate(dst,current,kv.Value);
   string source=Install.CheckPath(P(Home,rel));
   if(Hash(source)!=kv.Value)throw new IOException("发布包文件缺失或校验失败，请重新解压："+rel);
   sources.Add(dst,source);
   if(current=="")list.Add("新增  "+dst);
  }
  CheckPackage(Payload);
  pending=list.Count;
  info=pending==0?"工作台已就绪，可以打开。":"待安装或修复 "+pending+" 项\r\n"+String.Join("\r\n",list);
  return sources;
 }
 static void CheckPackage(string d){
  Install.CheckPath(d);
  foreach(var f in Directory.EnumerateFileSystemEntries(d)){
   Install.CheckPath(f);if(Directory.Exists(f))CheckPackage(f);
   else if(!Manifest.Files.ContainsKey(f.Substring(Home.Length)))throw new Exception("安装载荷中有额外文件："+f);
  }
 }
 sealed class RuntimeBusy : IOException {
  internal RuntimeBusy(IOException cause):base("[BUSY] 工作台运行库被占用，禁止安装、修复和撤销。请在退出使用它的程序后重新检查。",cause){}
 }
 internal static void CheckRuntimeOccupancy(string fullPath){
  string path=Install.CheckPath(fullPath);
  if(!File.Exists(path))return;
  Writable(path);
  // A read-only handle can succeed while an image is mapped. Ask Windows
  // for exclusive read/write access, never create, truncate or write bytes.
  try{using(File.Open(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){}}
  catch(UnauthorizedAccessException e){throw new IOException("运行库为只读或权限不足，无法确认占用状态："+path,e);}
  catch(IOException e){
   int code=e.HResult&0xffff;
   if(code==32||code==33||code==1224)throw new RuntimeBusy(e);
   throw;
  }
 }
 static void CheckRuntimes(string h){
  CheckRuntimeOccupancy(P(h,Runtime));
  CheckRuntimeOccupancy(P(h,Template));
 }
 static void Idle(string h){
  CheckRuntimes(h);
  foreach(var proc in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(Studio)))using(proc){
   string path;
   try{path=proc.MainModule.FileName;}catch(InvalidOperationException){continue;}
   if(Eq(path,P(h,Studio)))throw new IOException("请先关闭此目录正在使用的工作台，再安装或撤销。");
  }
  foreach(string rel in Manifest.Files.Keys){
   if(Eq(rel.Substring(7),Runtime)||Eq(rel.Substring(7),Template))continue;
   string path=Install.CheckPath(P(h,rel.Substring(7)));
   if(!File.Exists(path))continue;
   try{using(File.Open(path,FileMode.Open,FileAccess.Read,FileShare.None)){}}
   catch(IOException e){throw new IOException("工作台文件正被占用，请关闭使用它的程序后再试："+path,e);}
  }
 }
 static void CheckPendingEdits(string h){
  foreach(var file in new[]{@"人物工作台\face-transaction.json",@"人物工作台\palette-transaction.json"}){
   string path=Install.CheckPath(P(h,file));
   if(File.Exists(path)||Directory.Exists(path))
    throw new IOException("检测到尚未完成的换脸或肤色操作："+file+"。请先用当前版本完成恢复，勿删除记录。");
  }
 }
 static string Execute(string op,string h,string g,out int pending){
  return Dispatch(op,h,g,null,out pending);
 }
 static string Dispatch(string op,string h,string g,Mirror form,out int pending){
  pending=0;
  if(!new[]{"/check","/install","/open","/undo"}.Contains(op))throw new IOException("未知命令。");

  string report="";
  try{
   using(var probe=new Versions.Probe(h,g)){
    report=probe.Report;
    if(probe.Binding==null){
     if(g=="")throw new IOException("仅可只读诊断。请同时指定运行目录和游戏目录。");
     throw new IOException("仅可只读诊断，未允许安装、修复、打开或撤销。");
    }
    CheckLink(h,g);
    var access=op=="/open"?Vise.Access.Open:op=="/check"?Vise.Access.Check:Vise.Access.Write;
    using(var external=new Vise.Snapshot(h,access)){
    report+=external.Report;
    string approval=probe.Approval+"|"+external.Stamp;
    if(form!=null&&op!="/check"&&form.lastChecked!=approval)
     throw new IOException("目录、游戏、外部组件或工作台文件已更改，或尚未通过检查。请点击“重新检查”。");
    bool busy=external.Busy;
    if(busy)report="[BUSY] VISE 组件正在使用，禁止安装、修复和撤销。\r\n"+report;
    if(op!="/open"){
     SafeRoot(h);
     try{CheckRuntimes(h);}
     catch(RuntimeBusy e){
      if(op!="/check")throw;
      busy=true;
      report=e.Message+"\r\n"+report;
     }
    }
    CheckEnvironment(h,g,probe.Binding);
    string info;
    var sources=Plan(h,out info,out pending);
    bool interrupted=Directory.Exists(Install.CheckPath(P(P(h,Install.VaultName),"pending")));
    if(interrupted){
     if(op=="/open")throw new IOException("上次操作中断。请先安装 / 修复，或撤销以恢复。");
     info="上次操作中断。请先使用“安装 / 修复”或“撤销 / 卸载”恢复。";
     pending=-1;
    }
    if(op=="/check"){
     if(busy&&pending!=0)throw new IOException("工作台尚未就绪，占用解除后再重新检查。");
     external.Recheck();
     if(form!=null)form.lastChecked=approval;
     return report+info+"\r\n"+Versions.Advice;
    }
    if(op=="/open"){
     if(pending!=0)throw new IOException(info);
     // Keep the verified installed set and game
     // read-locked through process creation. Never start the game.
     var locked=new List<FileStream>();
     try{
      foreach(var kv in Manifest.Files){
       string file=Install.CheckPath(P(h,kv.Key.Substring(7)));
       locked.Add(File.OpenRead(file));
       if(Hash(file)!=kv.Value)throw new IOException("工作台文件已变化，未启动。");
      }
      CheckEnvironment(h,g,probe.Binding);
      external.Recheck();
      var exe=Install.CheckPath(P(h,Studio));
      using(var child=Process.Start(new ProcessStartInfo(exe){UseShellExecute=false,WorkingDirectory=Path.GetDirectoryName(exe)}))
       if(child==null)throw new IOException("未能启动工作台。");
     }finally{foreach(var stream in locked)stream.Dispose();}
     return "已打开罪城暖暖人物工作台。\r\n"+report;
    }
    if(form!=null){
     string prompt=op=="/undo"?"撤销本副本最近一次安装或修复？个人资料会保留。":"在本副本安装或修复 9 个工作台文件？";
     if(MessageBox.Show(form,prompt+"\r\n\r\n"+Versions.GameName+"\r\n运行目录  "+h+"\r\n游戏  "+g+
      "\r\n请先关闭游戏、启动器和工作台。","罪城暖暖",MessageBoxButtons.OKCancel,MessageBoxIcon.Question)!=DialogResult.OK)return null;
    }

    Install.Context context=null;
    context=new Install.Context(probe.Binding,Validate,delegate{
     context.PreserveData=CheckEnvironment(h,g,probe.Binding);
     Idle(h);
     external.Recheck();
    });
    string result=op=="/undo"?Install.Undo(h,context):Install.Apply(h,sources,false,context);
    if(op=="/install"){
     Plan(h,out info,out pending);
     result+="\r\n"+info;
    }
    return result+"\r\n"+report;
    }
   }
  }catch(Exception ex){
   throw new IOException(ex.Message+"\r\n"+report+Versions.Advice,ex);
  }
 }
 TextBox runtime=new TextBox(),game=new TextBox(),log=new TextBox();
 Label state=new Label(),next=new Label();

 string lastChecked;
 void Status(string title,string hint,bool error=false){
  state.Text=title;next.Text=hint;
  state.BackColor=error?Color.FromArgb(158,52,72):Color.FromArgb(146,47,136);
  log.ForeColor=error?Color.FromArgb(160,52,32):ForeColor;
 }
 void Pending(int count){
  Status("待安装","请核对下方 "+count+" 项，关闭游戏、启动器和工作台后点击“安装 / 修复”。");
 }
 void Fail(string title,Exception e){
  Status(title,"请按下方提示处理，再点击“重新检查”。",true);
  log.Text=e.Message;
 }
 Button Btn(string label,int x,int y,int w,Action action,bool primary=false){
  var b=new Button{Text=label,Location=new Point(x,y),Size=new Size(w,36),BackColor=primary?Color.FromArgb(146,47,136):Color.White,ForeColor=primary?Color.White:ForeColor,FlatStyle=FlatStyle.Flat,Cursor=Cursors.Hand};
  b.FlatAppearance.BorderColor=primary?b.BackColor:Color.FromArgb(225,190,222);b.Click+=delegate{Try(action);};Controls.Add(b);return b;
 }
 void Try(Action a){try{a();}catch(Exception e){lastChecked=null;Fail("检查失败",e);}}
 void LabelAt(string text,int x,int y,float size){Controls.Add(new Label{Text=text,AutoSize=true,Location=new Point(x,y),Font=new Font(Font.FontFamily,size,FontStyle.Bold)});}
 void Pick(params string[] paths){
  lastChecked=null;
  string h=null,g=null;
  foreach(string path in paths){
   if(Eq(Path.GetFileName(path),Game)&&!Directory.Exists(path)){
    if(g!=null)throw new IOException("一次只能指定一份游戏。");
    g=Input(path,false);
   }else{
    if(h!=null)throw new IOException("拖入的文件夹仅用于运行目录。游戏目录请用下方按钮单独选择。");
    h=Input(path,true);
   }
  }
  if(h!=null)runtime.Text=h;
  if(g!=null)game.Text=g;
  CheckIfReady();
 }
 void CheckIfReady(){
  if(!String.IsNullOrWhiteSpace(runtime.Text)&&!String.IsNullOrWhiteSpace(game.Text))Run("/check");
 }
 void Row(TextBox t,string text,int y,int kind){
  LabelAt(text,24,y+6,10);t.SetBounds(125,y+4,kind==1?438:535,30);Controls.Add(t);
  if(kind==1)Btn("选 EXE",575,y,87,delegate{
   using(var f=new OpenFileDialog{RestoreDirectory=true,Filter="游戏原件|game_scarlett_master.exe"})
    if(f.ShowDialog()==DialogResult.OK)Pick(f.FileName);
  });
  Btn("文件夹",672,y,88,delegate{
   using(var f=new FolderBrowserDialog{ShowNewFolderButton=false})if(f.ShowDialog()==DialogResult.OK){
    t.Text=Input(f.SelectedPath,kind==0);
    CheckIfReady();
   }
  });
 }
 void Run(string op){
  if(op=="/check")lastChecked=null;
  string h=Input(runtime.Text,true),g=Input(game.Text,false);
  int pending=0;
  UseWaitCursor=true;try{
   string result=Dispatch(op,h,g,this,out pending);
   if(result==null)return;
   if(op=="/undo"){lastChecked=null;Status("撤销结果","请查看下方记录，点击“重新检查”确认当前状态。");}
   else if(op=="/open")Status("已打开","请在工作台窗口继续操作。");
   else if(result.StartsWith("[BUSY]",StringComparison.Ordinal))Status("组件占用","工作台可打开。退出占用程序后才能安装、修复或撤销。",true);
   else if(pending<0)Status("待恢复","请查看下方记录，按提示恢复上次操作。");
   else if(pending>0)Pending(pending);
   else Status("已就绪","点击“打开工作台”即可开始使用。");
   log.Text=result;

  }catch(Exception e){
   lastChecked=null;
   string diagnosis=e.Message.Contains("[BUSY]")?"组件占用":e.Message.Contains("[UNKNOWN]")?"游戏不符":
    e.Message.Contains("[MISSING]")?"缺少文件":"";
   if(diagnosis=="组件占用"){
    Status(diagnosis,"操作已停止。请关闭占用组件的程序，再点击“重新检查”。",true);
    log.Text=e.Message;
   }else if(op=="/check"&&diagnosis!=""){
    Status(diagnosis,"当前仅可查看诊断信息。请核对所选目录。",true);
    log.Text=e.Message;
   }else Fail(op=="/install"?"安装失败":op=="/undo"?"撤销失败":op=="/open"?"打开失败":"检查失败",e);
  }finally{UseWaitCursor=false;}
 }
 Mirror(string[] args){SuspendLayout();
  Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;AutoScaleDimensions=new SizeF(96,96);
  Text="罪城暖暖工作台 · 独立版 v1.0.2 管理器";Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);ClientSize=new Size(786,614);FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
  BackColor=Color.FromArgb(255,245,251);ForeColor=Color.FromArgb(67,33,77);
    var badge=new PictureBox{SizeMode=PictureBoxSizeMode.Zoom,Image=new Icon(Icon,48,48).ToBitmap()};badge.SetBounds(24,11,46,46);Controls.Add(badge);
  LabelAt("罪城暖暖工作台",78,16,18);
  LabelAt("NuanNuan   /   独立版 v1.0.2",520,25,10);LabelAt("仅限离线剧情。手选两个目录，或拖入运行文件夹和游戏主程序。",25,64,10);
  Row(runtime,"运行目录",96,0);Row(game,"游戏目录",143,1);
  LabelAt("独立功能",24,193,10);
  LabelAt("人物抓取、换脸、试妆、体型、倍率、肤色与防花妆",125,182,10);
  LabelAt("需兼容宿主加载运行库。检查通过后仍需在游戏中验证实际效果。",125,206,9);
  state.SetBounds(26,239,100,36);state.ForeColor=Color.White;state.Font=new Font(Font,FontStyle.Bold);state.TextAlign=ContentAlignment.MiddleCenter;Controls.Add(state);
  next.SetBounds(137,239,623,36);next.Font=Font;next.TextAlign=ContentAlignment.MiddleLeft;Controls.Add(next);
  Status("待检查","请选择运行目录和游戏目录，再点击“重新检查”。");
  foreach(var field in new[]{runtime,game})field.TextChanged+=(sender,e)=>{

   lastChecked=null;

   Status("待检查","路径已更改，请点击“重新检查”。");log.Clear();
  };
  log.AutoSize=false;log.Multiline=true;log.ReadOnly=true;log.ScrollBars=ScrollBars.Vertical;log.BackColor=Color.White;log.BorderStyle=BorderStyle.FixedSingle;log.Font=new Font("Consolas",10);log.SetBounds(26,286,734,249);log.Text=Versions.Support+"\r\n"+Versions.Advice;Controls.Add(log);
  var checkButton=Btn("重新检查",26,554,173,()=>Run("/check"));Btn("撤销 / 卸载",213,554,173,()=>Run("/undo"));Btn("安装 / 修复",400,554,173,()=>Run("/install"));Btn("打开工作台",587,554,173,()=>Run("/open"),true);
  ResumeLayout(true);
  next.SetBounds(next.Left,state.Top,log.Right-next.Left,state.Height);
  log.Height=checkButton.Top-log.Top-checkButton.Height/2;
  AutoScroll=true;var area=Screen.FromControl(this).WorkingArea;Size=new Size(Math.Min(Width,area.Width-16),Math.Min(Height,area.Height-16));AllowDrop=true;DragEnter+=(s,e)=>{if(e.Data.GetDataPresent(DataFormats.FileDrop))e.Effect=DragDropEffects.Copy;};
  DragDrop+=(s,e)=>Try(()=>Pick((string[])e.Data.GetData(DataFormats.FileDrop)));
  if(args.Length>0)Shown+=delegate{Try(()=>{
   if(args.Length!=2)throw new IOException("请明确指定运行目录和游戏目录的绝对路径，或手动选择。");
   runtime.Text=Input(args[0],true);
   game.Text=Input(args[1],false);
   CheckIfReady();
  });};
 }
 [STAThread]static int Main(string[] args){
  if(args.Length>0&&args[0].StartsWith("/")){
   try{
    Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false)){AutoFlush=true});
    if(!ValidCommand(args))throw new IOException("用法  /check、/install、/open、/undo <运行目录> <游戏目录或游戏主程序>。请填写本地盘符的绝对路径。");
    string op=args[0].ToLowerInvariant(),h=Input(args[1],true),g=Input(args[2],false);
    Console.WriteLine("Install="+h+"\r\nGame="+g);
    int pending;Console.WriteLine(Execute(op,h,g,out pending));return 0;
   }catch(Exception e){Console.WriteLine(e.Message);return 2;}
  }
  Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new Mirror(args));return 0;
 }
}
