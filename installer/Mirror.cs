using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Drawing;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using System.Net;
using System.Threading.Tasks;

class Mirror : Form {
 const string Game="game_scarlett_master.exe", Host="vodka.exe", Launcher="vodka-launcher.exe";
 const string Viper=@"mods\everyone-is-mandy\viper_everyone_is_mandy.dll", Studio=@"人物工作台\VodkaStudio.exe";
 const string VH="6C773AFD0B17542A17F3A4DBDE92BD96FE7AD88EEC1B0CB2C7ADD9DD60C1E231";
 const string OfficialHash="B20694FC48E4ED8D14CB02A888986C21D353CCF01E03AB414A5DEE4BE54D8408";
 const string OfficialUrl="https://viper-mods.com/mods/viper_everyone_is_mandy.dll";
 const string OfficialLabel="Everyone Is Mandy  ·  官网版已校验（本次使用）";
 const int OfficialSize=328704, DownloadTimeout=20000;
 byte[] downloaded;
 const string GH="E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993";
 const string HH="F2B06D8BCC588EC130666E1B19244B726EBD2D172A4820AAA7F4288450E1C41D";
 static string Home=AppDomain.CurrentDomain.BaseDirectory, Payload=P(Home,"Studio"), Pref=P(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),@"ViceCityNuanNuan\locations.txt");
 static string P(string a,string b){return Path.Combine(a,b);}
 static bool Eq(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
 static bool Has(string d,string file){return !String.IsNullOrEmpty(d)&&File.Exists(P(d,file));}
 static string Hash(string file){
  if(!File.Exists(file))return "";
  using(var f=File.OpenRead(Install.CheckPath(file)))using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(f)).Replace("-","");
 }
 static bool KnownPlugin(string file){
  if(String.IsNullOrEmpty(file)||!File.Exists(file))return false;
  long size=new FileInfo(Install.CheckPath(file)).Length;
  return size==OfficialSize?Hash(file)==OfficialHash:size==493056&&Hash(file)==VH;
 }
 static byte[] ReadOfficial(Stream source,long length){
  if(length>=0&&length!=OfficialSize)throw new InvalidDataException("官网文件大小已变化，未导入。");
  var bytes=new byte[OfficialSize];int pos=0;
  while(pos<bytes.Length){
   int n=source.Read(bytes,pos,bytes.Length-pos);
   if(n==0)throw new InvalidDataException("下载不完整，未导入。");
   pos+=n;
  }
  if(source.ReadByte()!=-1)throw new InvalidDataException("官网文件超过预期大小，未导入。");
  using(var sha=SHA256.Create())
   if(BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","")!=OfficialHash)
    throw new InvalidDataException("官网文件的 SHA-256 不匹配，未导入。请检查版本或更新安装工具。");
  return bytes;
 }
 static byte[] DownloadOfficial(){
  // The inbox C# compiler can target a framework with pre-TLS 1.2 defaults.
  ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
  var req=(HttpWebRequest)WebRequest.Create(OfficialUrl);
  req.AllowAutoRedirect=false;req.Timeout=DownloadTimeout;req.ReadWriteTimeout=DownloadTimeout;
  req.UserAgent="ViceCityNuanNuan/1.0";req.CachePolicy=new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
  using(var timer=new System.Threading.Timer(_=>req.Abort(),null,DownloadTimeout,System.Threading.Timeout.Infinite))
  using(var response=(HttpWebResponse)req.GetResponse()){
   if(response.StatusCode!=HttpStatusCode.OK)throw new IOException("官网未直接返回插件文件，未导入。");
   using(var stream=response.GetResponseStream())return ReadOfficial(stream,response.ContentLength);
  }
 }
 async void GetOfficial(){
  if(MessageBox.Show(this,"从作者网站下载 Everyone Is Mandy？\r\n"+OfficialUrl+
    "\r\n\r\n大小 328704 字节，超时 20 秒。\r\nSHA-256  "+OfficialHash+
    "\r\n\r\n仅在本次会话中缓存。安装前再次校验，不执行 DLL，不覆盖已有插件。离线时可用“选 DLL”。",
    "罪城暖暖 · 官网下载",MessageBoxButtons.OKCancel,MessageBoxIcon.Information)!=DialogResult.OK)return;
  Enabled=false;UseWaitCursor=true;Status("下载中","正在校验官网插件，请稍候。");log.Text="正在从 viper-mods.com 下载并校验 Everyone Is Mandy…";
  try{
   var data=await Task.Run(new Func<byte[]>(DownloadOfficial));
   if(IsDisposed)return;
   downloaded=data;vip.Text=OfficialLabel;
   Try(()=>Run("/check"));
   log.AppendText("\r\n官网下载完成，大小及 SHA-256 校验通过。");
   log.Select(0,0);log.ScrollToCaret();
  }catch(Exception e){
   if(!IsDisposed){
    Status("下载失败","请检查网络，或通过“选 DLL”离线导入插件。",true);
    log.Text="官网下载失败。"+e.Message+"\r\n请检查网络，或使用“选 DLL”离线导入已支持的版本。\r\n"+OfficialUrl;
   }
  }finally{if(!IsDisposed){UseWaitCursor=false;Enabled=true;}}
 }
 // Only materialize the validated bytes while the file-based installer needs them.
 static string WithCache(byte[] bytes,Func<string,string> use){
  string path=Install.CheckPath(P(Path.GetTempPath(),"nuannuan-"+Guid.NewGuid().ToString("N")+".tmp"));
  bool created=false;
  try{
   using(var f=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
    created=true;f.Write(bytes,0,bytes.Length);
   }
   using(File.OpenRead(path)){
    if(Hash(path)!=OfficialHash)throw new InvalidDataException("临时文件校验失败，未导入。");
    return use(path);
   }
  }finally{if(created)File.Delete(Install.CheckPath(path));}
 }
 static string Dir(string path){
  if(String.IsNullOrWhiteSpace(path))return "";
  string p=Install.CheckPath(Path.GetFullPath(path.Trim().Trim('"')));
  if(File.Exists(p)){string n=Path.GetFileName(p);if(!Eq(n,Host)&&!Eq(n,Launcher)&&!Eq(n,Game))throw new Exception("请选择 VODKA、启动器或游戏主 EXE。");return Path.GetDirectoryName(p);}
  if(!Directory.Exists(p))throw new Exception("目录不存在，请重新选择。");
  return new DirectoryInfo(p).FullName.TrimEnd('\\');
 }
 static string Config(string d){
  if(!Has(d,"launcher-config.json"))return "";
  string f=Install.CheckPath(P(d,"launcher-config.json"));
  if(new FileInfo(f).Length>1048576)throw new Exception("启动器配置过大。");
  var o=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(File.ReadAllText(f));
  if(o==null)throw new Exception("启动器配置无效。");
  object v;if(!o.TryGetValue("gameDir",out v)||v==null)return "";
  string s=(v as string);if(s==null)throw new Exception("gameDir 格式无效。");
  if(String.IsNullOrWhiteSpace(s)) return "";
  if(Path.IsPathRooted(s)&&(s.Length<3||s[1]!=':'))throw new Exception("gameDir 需要本地目录。");
  string g=Install.CheckPath(Path.GetFullPath(P(d,s)));
  return Eq(Path.GetFileName(g),Game)?Path.GetDirectoryName(g):g.TrimEnd('\\');
 }
 static string Linked(string d){
  try{var g=Config(d);if(Has(g,Game))return g;}catch{}
  if(Has(P(d,"game-input"),Game))return P(d,"game-input");
  return "";
 }
 static IEnumerable<string> Near(string dir){
  var d=new DirectoryInfo(dir);
  for(int i=0;d!=null&&i<5;i++,d=d.Parent){
   if(d.Parent==null)yield break;
   yield return d.FullName;
   yield return P(d.FullName,"VODKA");
   if(i>1)continue;
   string[] children;
   try{children=Directory.EnumerateDirectories(d.FullName).Take(96).ToArray();}catch{continue;}
   foreach(var child in children) {
    try{if((File.GetAttributes(child)&FileAttributes.ReparsePoint)!=0)continue;}catch{continue;}
    yield return child;
   }
  }
 }
 static void Detect(string input,ref string host,ref string game){
  string d=Dir(input); if(d.Length<3)return;
  if(Has(d,Host)||Has(d,Launcher)){host=d;game=Linked(d);return;}
  bool source=Has(d,Game);
  if(source)game=d;
    for(var upper=Directory.GetParent(d);upper!=null&&upper.Parent!=null;upper=upper.Parent){
   if(Has(upper.FullName,Host)&&(!source||Eq(Linked(upper.FullName),game))){host=upper.FullName;if(!source)game=Linked(host);return;}
  }
  var roots=Near(d).Distinct(StringComparer.OrdinalIgnoreCase).Where(x=>Has(x,Host)||Has(x,Launcher)).ToList();
  if(source){
   var linked=roots.Where(x=>Eq(Linked(x),d)).ToList();
   if(linked.Count==1){host=linked[0];return;}
   if(!String.IsNullOrEmpty(host)&&Has(host,Host))return;
  }
  var real=roots.Where(x=>Has(x,Host)).ToList();if(real.Count>0)roots=real;
  var ancestor=roots.FirstOrDefault(x=>(d+"\\").StartsWith(x+"\\",StringComparison.OrdinalIgnoreCase));
  host=ancestor??(roots.Count==1?roots[0]:"");
  if(!source&&host!="")game=Linked(host);
 }
 static void SelectOne(ref string selected,string path,string kind){
  if(String.IsNullOrEmpty(path))return;
  if(!String.IsNullOrEmpty(selected)&&!Eq(selected,path))
   throw new IOException("一次只能选择一个"+kind+"。本次选择未应用，请分开选择。\r\n"+selected+"\r\n"+path);
  selected=path;
 }
 // Resolve the whole drop before changing any field. Explicit paths outrank nearby matches and gameDir.
 internal static bool ResolveSelection(string[] paths,ref string host,ref string game,ref string plugin,bool keepGame){
  string h="",g="",v="";
  foreach(string input in paths){
   if(String.IsNullOrWhiteSpace(input))throw new IOException("请选择 EXE 或所在文件夹。");
   string path=Install.CheckPath(Path.GetFullPath(input.Trim().Trim('"')));
   bool file=File.Exists(path);
   if(file&&Eq(Path.GetExtension(path),".dll")){SelectOne(ref v,path,"插件 DLL");continue;}
   string d=Dir(path);
   if(d.Length<3)throw new IOException("请选择具体的程序文件夹。");
   bool source=file?Eq(Path.GetFileName(path),Game):Has(d,Game);
   bool runtime=file ? !source : Has(d,Host)||Has(d,Launcher);
   if(source)SelectOne(ref g,d,"游戏目录");
   if(runtime)SelectOne(ref h,d,"运行目录");
   if(source||runtime)continue;
   string a="",b="";Detect(d,ref a,ref b);
   if(a==""&&b=="")throw new IOException("未找到相邻的唯一运行环境，请直接选择 EXE。\r\n"+d);
   SelectOne(ref h,a,"运行目录");
  }
  if(v!=""&&!KnownPlugin(v))throw new IOException("所选 DLL 大小或 SHA-256 不匹配，未导入。请使用“官网下载”或选择兼容版。");
  bool explicitGame=g!="";
  if(h==""&&explicitGame&&!Has(host,Host)){
   string ignored="";Detect(g,ref h,ref ignored);
  }
  if(!explicitGame&&h!=""&&!keepGame)game=Linked(h);
  if(h!="")host=h;
  if(explicitGame)game=g;
  if(v!="")plugin=v;
  return explicitGame;
 }
 static void SafeRoot(string h){
  if(h.Length<=3||!Has(h,Host))throw new Exception("请选择含 vodka.exe 的独立运行目录。仅有启动器或游戏原件时，请先按说明准备 VODKA。");
  for(var d=new DirectoryInfo(Install.CheckPath(h));d!=null;d=d.Parent)
   if(Has(d.FullName,Game))throw new Exception("运行目录位于游戏源内。请将 VODKA 放到游戏源之外。");
  Install.CheckPath(P(h,Host));
 }
 static void Writable(string path){
  Install.CheckPath(path);
  if(File.Exists(path)&&Install.IsHardLinked(path))throw new Exception("可写文件是硬链接，请先改用独立副本："+path);
 }
 static void Tree(string path){
  Writable(path);if(!Directory.Exists(path))return;
  foreach(var p in Directory.EnumerateFileSystemEntries(path))Tree(p);
 }
 static Dictionary<string,string> Plan(string h,string g,string plugin,bool open,out string info,out int pending){
  SafeRoot(h);
  if(!Has(g,Game))throw new Exception("已定位宿主。请选择 "+Game+" 所在的游戏目录。");
  string config=Config(h);
  if(config!=""&&!Eq(config,g))throw new Exception("启动器 gameDir 与选择不一致或已失效。请用启动器重新指定游戏目录后再检查。\r\n当前选择  "+g+"\r\n启动器配置  "+config);
  if((h+"\\").StartsWith(g+"\\",StringComparison.OrdinalIgnoreCase))throw new Exception("请选择独立于游戏源的运行目录。");
  if(Hash(P(g,Game))!=GH)throw new Exception("已识别游戏位置，但构建未知。仅支持经校验的 Xbox 1.0.2.1（1794606036）。");
  if(Hash(P(h,Host))!=HH)throw new Exception("已识别 VODKA，当前仅适配说明中指定的 0.7.0 宿主构建。");
  foreach(var s in new[]{@"mods\ScriptHookVI.dll",@"mods\shvi\ScriptHookVI.dll","ScriptHookVI.dll"})
   if(Has(h,s))throw new Exception("发现第二套框架 "+s+"。请使用独立、无重复框架的运行目录。");
  foreach(var s in new[]{"人物工作台",@"shvi\NpcTargetReader",@"shvi\crashes"}) Tree(P(h,s));
  foreach(var s in new[]{@"shvi\shvi.log",@"mods\vodka-face.log",@"mods\pricilla-fitness.ref",@"mods\pricilla.log",@"mods\npc038.log",@"mods\stylist.log",@"mods\npc038-pricilla-tone-v1.cache",@"mods\vodka-face.cfg",@"mods\pricilla-shape.cfg",@"mods\npc038-tone.cfg",@"mods\npc038-palette.cfg"})Writable(P(h,s));
  var imports=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
  var list=new List<string>();
  foreach(var kv in Manifest.Files){
   string rel=kv.Key, source=P(Home,rel);
   if(Hash(source)!=kv.Value)throw new Exception("发布包文件缺失或校验失败，请重新解压："+rel);
   bool fw=rel.StartsWith("Framework\\");string name=Path.GetFileName(rel);
   string dst=fw?(name=="xinput1_4.dll"?name:(name.EndsWith(".json")?@"shvi\natives\":@"shvi\")+name):rel.Substring(7);
   var current=Hash(P(h,dst));
   if(fw){
    Manifest.CheckFramework(dst,current,kv.Value,true);
    imports.Add(dst,source);
   }
   if(current==kv.Value){if(!fw&&Install.IsHardLinked(P(h,dst)))throw new Exception("工作台文件为硬链接，请改用独立副本："+dst);continue;}
   if(current==Manifest.LegacyMenuCore && fw){list.Add("需确认  "+dst+"\r\n"+Manifest.LegacyMenuNotice);continue;}
   list.Add((current==""?"新增  ":"冲突  ")+dst);
  }
  CheckPackage(Payload);
  string existing=Install.CheckPath(P(h,Viper));
  if(!KnownPlugin(existing)){
   if(File.Exists(existing))throw new Exception("已有 Everyone Is Mandy 的校验值不匹配，请另选干净环境。");
   if(!KnownPlugin(plugin))throw new Exception("请点击“官网下载”获取 Everyone Is Mandy，或用“选 DLL”离线导入。仅接受官网版（B20694FC…）或兼容版（6C773AFD…）。");
   imports.Add(Viper,plugin);list.Add("导入  "+Viper);
  }
  pending=list.Count;
  info="已匹配  VODKA 0.7.0  /  Xbox 1.0.2.1  /  目标框架 ScriptHook VI 0.7.0\r\n"+(pending==0?"工作台已就绪，可以打开。":"待安装或修复 "+pending+" 项\r\n"+String.Join("\r\n",list));
  if(open&&list.Count!=0)throw new Exception(info);return imports;
 }
 static void CheckPackage(string d){
  Install.CheckPath(d);
  foreach(var f in Directory.EnumerateFileSystemEntries(d)){
   Install.CheckPath(f);if(Directory.Exists(f))CheckPackage(f);
   else if(!Manifest.Files.ContainsKey(f.Substring(Home.Length)))throw new Exception("安装载荷中有额外文件："+f);
  }
 }
 static void Idle(string h){
  foreach(string name in new[]{"vodka","vodka-launcher","VodkaStudio"})
   foreach(var proc in Process.GetProcessesByName(name))using(proc){
    string path;
    try{path=proc.MainModule.FileName;}catch(InvalidOperationException){continue;}
    if(Eq(path,P(h,name=="VodkaStudio"?Studio:name+".exe")))throw new Exception("请先关闭此目录正在使用的 "+name+"，再安装或撤销。");
   }
 }
 static void CheckPendingEdits(string h){
  foreach(var file in new[]{@"人物工作台\face-transaction.json",@"人物工作台\palette-transaction.json"}){
   string path=Install.CheckPath(P(h,file));
   if(File.Exists(path)||Directory.Exists(path))
    throw new IOException("检测到尚未完成的换脸或肤色操作："+file+"。请先用当前版本完成恢复，勿删除记录。");
  }
 }
 static string ApplyChecked(string h,Dictionary<string,string> imports,bool replace,bool allowLegacyMenu=false){
  string path;
  Action<string,string,string> validate=(dest,before,after)=>Manifest.CheckFramework(dest,before,after,!replace||allowLegacyMenu);
  CheckPendingEdits(h);if(!imports.TryGetValue(Viper,out path))return Install.Apply(h,Payload,imports,replace,validate);
  using(File.OpenRead(Install.CheckPath(path))){
   if(!KnownPlugin(path))throw new Exception("插件已发生变化，未导入。");
   if(File.Exists(Install.CheckPath(P(h,Viper))))throw new Exception("目标已有插件，未覆盖。请重新检查。");
   return Install.Apply(h,Payload,imports,replace,validate);
  }
 }
 static string Execute(string op,string h,string g,string v,bool gui,out int pending){
  pending=0;
  if(op=="/undo"){SafeRoot(h);Idle(h);CheckPendingEdits(h);return Install.Undo(h);}
  string info;var imports=Plan(h,g,v,op=="/open",out info,out pending);
  if(op=="/check")return info;
  if(op=="/open"){var exe=P(h,Studio);Process.Start(new ProcessStartInfo(exe){UseShellExecute=true,WorkingDirectory=Path.GetDirectoryName(exe)});return "已打开罪城暖暖人物工作台。";}
  if(op!="/install")throw new Exception("未知命令。");
  Idle(h);try{return ApplyChecked(h,imports,false);}
  catch(Install.Conflict e){
   bool legacyMenu=gui&&Hash(P(h,Manifest.CorePath))==Manifest.LegacyMenuCore;
   string notice=legacyMenu?"\r\n\r\n"+Manifest.LegacyMenuNotice:"";
   if(!gui||MessageBox.Show(e.Message+notice+"\r\n\r\n备份并替换以上文件？","罪城暖暖 · 升级",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)throw;
   imports=Plan(h,g,v,false,out info,out pending);Idle(h);return ApplyChecked(h,imports,true,legacyMenu);
  }
 }
 static void Save(string h,string g){
  Install.CheckPath(Pref);Directory.CreateDirectory(Path.GetDirectoryName(Pref));
  string tmp=Pref+Guid.NewGuid().ToString("N");File.WriteAllLines(tmp,new[]{h,g});
  if(File.Exists(Pref))File.Replace(tmp,Pref,null);else File.Move(tmp,Pref);
 }
 TextBox host=new TextBox(),game=new TextBox(),vip=new TextBox(),log=new TextBox();
 Label state=new Label(),next=new Label();
 bool keepGame,settingPaths;
 void Status(string title,string hint,bool error=false){
  state.Text=title;next.Text=hint;
  state.BackColor=error?Color.FromArgb(158,52,72):Color.FromArgb(146,47,136);
  log.ForeColor=error?Color.FromArgb(160,52,32):ForeColor;
 }
 void Pending(int count){
  Status("待安装","请核对下方 "+count+" 项，关闭游戏、启动器和工作台后点击“安装 / 升级”。");
 }
 void Fail(string title,Exception e){
  Status(title,"请按下方提示处理，再点击“重新检查”。",true);
  log.Text=e.Message;
 }
 Button Btn(string label,int x,int y,int w,Action action,bool primary=false){
  var b=new Button{Text=label,Location=new Point(x,y),Size=new Size(w,36),BackColor=primary?Color.FromArgb(146,47,136):Color.White,ForeColor=primary?Color.White:ForeColor,FlatStyle=FlatStyle.Flat,Cursor=Cursors.Hand};
  b.FlatAppearance.BorderColor=primary?b.BackColor:Color.FromArgb(225,190,222);b.Click+=delegate{Try(action);};Controls.Add(b);return b;
 }
 void Try(Action a){try{a();}catch(Exception e){Fail("检查失败",e);}}
 void LabelAt(string text,int x,int y,float size){Controls.Add(new Label{Text=text,AutoSize=true,Location=new Point(x,y),Font=new Font(Font.FontFamily,size,FontStyle.Bold)});}
 void Pick(params string[] paths){
  string h=host.Text,g=game.Text,v=vip.Text;
  bool selected=ResolveSelection(paths,ref h,ref g,ref v,keepGame);
  settingPaths=true;
  try{host.Text=h;game.Text=g;vip.Text=v;keepGame|=selected;}
  finally{settingPaths=false;}
  Run("/check");
 }
 void Row(TextBox t,string text,int y,int kind){
  LabelAt(text,24,y+6,10);t.SetBounds(125,y+4,438,30);Controls.Add(t);
  Btn(kind==2?"选 DLL":"选 EXE",575,y,87,delegate{
   using(var f=new OpenFileDialog{Filter=kind==2?"Everyone Is Mandy|*.dll":kind==1?"游戏原件|game_scarlett_master.exe":"VODKA|vodka.exe;vodka-launcher.exe"})
    if(f.ShowDialog()==DialogResult.OK)Pick(f.FileName);
  });
  Btn(kind==2?"官网下载":"文件夹",672,y,88,delegate{
   if(kind==2){GetOfficial();return;}
   using(var f=new FolderBrowserDialog{ShowNewFolderButton=false})if(f.ShowDialog()==DialogResult.OK)Pick(f.SelectedPath);
  });
 }
 void Run(string op){
  string h=Dir(host.Text),g=op=="/undo"?"":Dir(game.Text);
  if(op!="/undo"&&g==""&&h!=""){
   g=Linked(h);
   settingPaths=true;
   try{game.Text=g;}finally{settingPaths=false;}
  }
  if(op=="/undo"||op=="/install"){
   SafeRoot(h);if(MessageBox.Show((op=="/undo"?"撤销最近一次安装或升级？":"安装或升级工作台及框架？")+"\r\n\r\n"+h+"\r\n请先关闭游戏、启动器和工作台。","罪城暖暖",MessageBoxButtons.OKCancel,MessageBoxIcon.Question)!=DialogResult.OK)return;
  }
  int pending=0;
  UseWaitCursor=true;try{
  bool online=op!="/undo"&&downloaded!=null&&vip.Text==OfficialLabel;
  string result=online?WithCache(downloaded,path=>Execute(op,h,g,path,true,out pending)):Execute(op,h,g,vip.Text.Trim().Trim('"'),true,out pending);
  if(online&&op=="/install"){downloaded=null;vip.Text="";}
  if(op=="/undo")Status("撤销结果","请查看下方记录，点击“重新检查”确认当前状态。");
  else if(op=="/open")Status("已打开","请在工作台窗口继续操作。");
  else if(op=="/check"&&pending>0)Pending(pending);
  else Status("已就绪","点击“打开工作台”即可开始使用。");
  log.Text=result;
  if(op=="/install"||op=="/open")try{Save(h,g);}catch{log.AppendText("\r\n路径未记住，下次请重新选择。");}
  }catch(Exception e){
   if(op=="/open"&&pending>0){Pending(pending);log.Text=e.Message;}
   else Fail(op=="/install"?"安装失败":op=="/undo"?"撤销失败":op=="/open"?"打开失败":"检查失败",e);
  }finally{UseWaitCursor=false;}
 }
 Mirror(string[] args){SuspendLayout();
  Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;AutoScaleDimensions=new SizeF(96,96);
  Text="罪城暖暖工作台  ·  安装与管理";Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);ClientSize=new Size(786,534);FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
  BackColor=Color.FromArgb(255,245,251);ForeColor=Color.FromArgb(67,33,77);
    var badge=new PictureBox{SizeMode=PictureBoxSizeMode.Zoom,Image=new Icon(Icon,48,48).ToBitmap()};badge.SetBounds(24,11,46,46);Controls.Add(badge);
  LabelAt("罪城暖暖工作台",78,16,18);
  LabelAt("VICE CITY    /    01   PREVIEW",520,25,10);LabelAt("将 EXE 或文件夹拖到这里，也可以分开选择运行目录和游戏目录。",25,64,10);
  Row(host,"运行目录",96,0);Row(game,"游戏目录",143,1);Row(vip,"外部插件",190,2);
  state.SetBounds(26,239,100,36);state.ForeColor=Color.White;state.Font=new Font(Font,FontStyle.Bold);state.TextAlign=ContentAlignment.MiddleCenter;Controls.Add(state);
  next.SetBounds(137,239,623,36);next.Font=Font;next.TextAlign=ContentAlignment.MiddleLeft;Controls.Add(next);
  foreach(var field in new[]{host,game,vip})field.TextChanged+=(sender,e)=>{
   if(sender==vip&&vip.Text!=OfficialLabel)downloaded=null;
   if(settingPaths)return;
   if(sender==host&&!keepGame)game.Clear();
   if(sender==game)keepGame=!String.IsNullOrWhiteSpace(game.Text);
   Status("待检查","路径已更改，请点击“重新检查”。");log.Clear();
  };
  log.AutoSize=false;log.Multiline=true;log.ReadOnly=true;log.ScrollBars=ScrollBars.Vertical;log.BackColor=Color.White;log.BorderStyle=BorderStyle.FixedSingle;log.SetBounds(26,286,734,169);Controls.Add(log);
  var checkButton=Btn("重新检查",26,474,115,()=>Run("/check"));Btn("撤销 / 卸载",152,474,129,()=>Run("/undo"));Btn("安装 / 升级",460,474,140,()=>Run("/install"));Btn("打开工作台",611,474,149,()=>Run("/open"),true);
  ResumeLayout(true);
  next.SetBounds(next.Left,state.Top,log.Right-next.Left,state.Height);
  log.Height=checkButton.Top-log.Top-checkButton.Height/2;
  AutoScroll=true;var area=Screen.FromControl(this).WorkingArea;Size=new Size(Math.Min(Width,area.Width-16),Math.Min(Height,area.Height-16));AllowDrop=true;DragEnter+=(s,e)=>{if(e.Data.GetDataPresent(DataFormats.FileDrop))e.Effect=DragDropEffects.Copy;};
  DragDrop+=(s,e)=>Try(()=>Pick((string[])e.Data.GetData(DataFormats.FileDrop)));
  Shown+=delegate{Try(()=>{
   string h="",g="",v="";
   if(args.Length>0)keepGame=ResolveSelection(args,ref h,ref g,ref v,false);
   else Detect(Home,ref h,ref g);
   if((h==""||g=="")&&File.Exists(Pref)&&new FileInfo(Pref).Length<4096){
    var lines=File.ReadAllLines(Install.CheckPath(Pref));if(lines.Length==2&&(h==""||Eq(h,lines[0]))&&Has(lines[0],Host)){h=lines[0];if(g=="")g=Linked(h);if(g==""&&Has(lines[1],Game))g=lines[1];}
   }
   settingPaths=true;
   try{host.Text=h;game.Text=g;vip.Text=v;}finally{settingPaths=false;}
   Run("/check");
  });};
 }
 [STAThread]static int Main(string[] args){
  if(args.Length>0&&args[0].StartsWith("/")){
   try{
    Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false)){AutoFlush=true});string h="",g="";Detect(args.Length>1?args[1]:Home,ref h,ref g);
    if(args.Length>2&&args[2]!="-")g=Dir(args[2]);
    Console.WriteLine("VODKA="+h+"\r\nGame="+g);
    int pending;Console.WriteLine(Execute(args[0],h,g,args.Length>3?args[3]:"",false,out pending));return 0;
   }catch(Exception e){Console.WriteLine(e.Message);return 2;}
  }
  Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new Mirror(args));return 0;
 }
}
