// SPDX-License-Identifier: GPL-3.0-only
// The shipping form, controls and client are real. Only the process lookup is
// replaced by the two test peers created by Test-LiveRelease.ps1.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;
using System.Diagnostics;
using System.Threading;
using System.IO.MemoryMappedFiles;

static class Acceptance {
    const BindingFlags All=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance;
    static string sandbox;
    static T Field<T>(object x,string name){return (T)x.GetType().GetField(name,All).GetValue(x);}
    static void Check(bool ok,string why){if(!ok)throw new Exception(why);Console.WriteLine("PASS "+why);}
    static void Until(Func<bool> check, string what) {
        var sw=Stopwatch.StartNew();
        while(!check()&&sw.ElapsedMilliseconds<4600) {Application.DoEvents(); Thread.Sleep(25);}
        Check(check(),what);
    }
    static void Choose(DataGridView grid){
        grid.ClearSelection(); grid.CurrentCell=grid.Rows[0].Cells[0]; grid.Rows[0].Selected=true; Application.DoEvents();
    }
    sealed class TestPeer:IDisposable {
        Process p;
        public int Pid{get{return p.Id;}}
        public TestPeer(string directory,bool live){
            string filename=Path.Combine(directory,live?"live-test.exe":"reader-test.exe");
            p=Process.Start(new ProcessStartInfo(filename,live?"--peer":"--serve"){
                UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=sandbox,
                RedirectStandardInput=true,RedirectStandardOutput=true});
            Check(Read()=="READY","synthetic "+Path.GetFileName(filename));
        }
        string Read(){
            var task=p.StandardOutput.ReadLineAsync();
            if(!task.Wait(6000)||task.Result==null)throw new IOException("Peer offline.");
            return task.Result;
        }
        public string Step(string cmd){
            p.StandardInput.WriteLine(cmd); string r=Read(); if(!r.StartsWith("OK"))throw new IOException("Peer failed."); return r;
        }
        public void Dispose() {p.StandardInput.Close(); p.WaitForExit(2000); p.Dispose();}
    }
    [STAThread] public static int Main(string[] args){
        try {
            Console.OutputEncoding=System.Text.Encoding.UTF8;
            Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
            if(args.Length!=1 || Path.GetFileName(args[0])!="NuanNuanStudio.exe") return 2;
            var a=Assembly.LoadFrom(Path.GetFullPath(args[0]));
            Check(a.EntryPoint.DeclaringType.Name=="StudioProgram" && a.GetType("StudioTests")==null, "production StudioProgram assembly");
            sandbox=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"ui-"+Guid.NewGuid().ToString("N").Substring(0,8));
            if(Directory.Exists(sandbox)) return 3;
            Directory.CreateDirectory(sandbox);
            string ui=Directory.CreateDirectory(Path.Combine(sandbox,"人物工作台")).FullName;
            string hist=Path.Combine(sandbox,"NuanNuanNpcReader","history.jsonl");
            string local=Path.Combine(sandbox,"local");
            var peerDir=AppDomain.CurrentDomain.BaseDirectory;
            using(var reader=new TestPeer(peerDir,false)) using(var makeup=new TestPeer(peerDir,true))
            using(var w=(Form)Activator.CreateInstance(a.GetType("StudioWindow"),All,null,new object[]{sandbox,ui,local,null},null)) {
                w.Opacity=0;w.ShowInTaskbar=false;w.Show();Application.DoEvents();
                var tabs=Field<RadioButton[]>(w,"buttons");
                Check(tabs.Length==5&&tabs[1].Checked&&tabs[4].Text=="肤色调整","five pages with face selected");
                var read=Field<Form>(w,"reader");
                var face=Field<Control>(w,"face");
                var panel=Field<Control>(Field<Control>(w,"makeup"),"live");
                var looks=Field<Control>(panel,"looks");
                var grid=Field<DataGridView>(read,"PeopleGrid");
                var grab=Field<Button>(read,"Grab");var request=Field<Button>(read,"Request");
                var take=Field<Button>(read,"UseSelection");
                var parts=Field<Button>(looks,"preview"); var preview=Field<Button>(looks,"previewWhole"); var restore=Field<Button>(panel,"restore");
                var feedback=Field<Label>(panel,"feedback");
                var picker=Field<ComboBox>(panel,"picker");
                Check(!preview.Enabled&&!restore.Enabled&&picker.Items.Count==70,"no preconnected controls, original 69 makeup sets");
                tabs[0].PerformClick();Application.DoEvents(); Choose(grid);
                Check(grab.Enabled&&request.Enabled&&grid.Rows.Count==1, "real nearby grid enabled for synthetic NPC");
                grab.PerformClick();Check(!request.Enabled&&!grab.Enabled,"makeup-only request locks both buttons"); reader.Step("tick");
                Until(()=>tabs[2].Checked,"reader click imports makeup into preview page");
                Check(!File.Exists(hist)&&!File.Exists(Path.Combine(sandbox,"NuanNuanNpcReader","latest.json")),"makeup-only avoids history and full record");
                var checks=Field<CheckBox[]>(looks,"layerChecks");
                var available=checks.Where(c=>c.Enabled).Select(c=>c.Text).ToArray();
                Check(!parts.Enabled&&!preview.Enabled&&!restore.Enabled&&checks.All(c=>!c.Checked)
                    &&available.Length==3&&available.Contains("腮红")&&available.Contains("眼线")&&available.Contains("唇妆"),
                    "unconnected capture accepted three layers without selecting parts");
                var mmf=MemoryMappedFile.OpenExisting(@"Local\NuanNuanLiveMakeupV2_"+makeup.Pid,MemoryMappedFileRights.ReadWrite);
                var conn=Activator.CreateInstance(a.GetType("LiveMakeupConnection"),All,null,new object[]{makeup.Pid,mmf,null,null},null);
                panel.GetType().GetField("connection",All).SetValue(panel,conn);
                panel.GetType().GetField("reconnectAt",All).SetValue(panel,0UL);
                makeup.Step("run");
                Until(()=>preview.Enabled,"real mapped client enables preview after synthetic authorization");
                var apply=Field<Button>(panel,"apply");
                var cancel=Field<Button>(panel,"cancelNative");
                picker.SelectedIndex=1;
                apply.PerformClick();
                Check(cancel.Enabled&&!apply.Enabled&&!preview.Enabled&&feedback.Text.Contains("尚未发给游戏"),
                    "native local queue blocks other trials before send");
                cancel.PerformClick();
                Check(!cancel.Enabled&&apply.Enabled&&preview.Enabled&&feedback.Text.Contains("已取消本地排队"),
                    "cancel native queue and allow manual preview");
                Check(!parts.Enabled,"parts require an explicit selection");
                var one=checks.First(c=>c.Enabled);
                one.Checked=true;
                Check(parts.Enabled,"one captured layer selected");
                one.Checked=false;
                Check(!parts.Enabled&&preview.Enabled,"whole look remains available");
                preview.PerformClick(); Check(!preview.Enabled,"preview button serialized");
                var first=makeup.Step("run");
                Until(()=>restore.Enabled,"restore enabled after accepted preview and readback");
                Check(first.StartsWith("OK 1 3 0 20 30 40")&&feedback.Text.Contains("游戏返回已应用"),"real preview click with three captured layers; "+first);
                restore.PerformClick(); var second=makeup.Step("run");
                Until(()=>preview.Enabled&&!restore.Enabled&&feedback.Text.Contains("游戏返回已恢复试妆前妆容"),"restore button and receipt");
                Check(second.StartsWith("OK 2 1 0 10"),"original kit restored; "+second);
                for(int i=0;i<4;++i) reader.Step("tick"); // advance synthetic reader by one second
                tabs[0].PerformClick();Application.DoEvents(); Choose(grid);
                request.PerformClick();reader.Step("tick");
                Until(()=>take.Enabled&&File.Exists(hist),"full record and history authorized");
                take.PerformClick();Application.DoEvents();
                Check(tabs[1].Checked&&Field<Control>(face,"input").Text.Contains("head=CC0BA891"),"production full-record button to face draft");
                string draft=Field<Control>(face,"input").Text;
                face.GetType().GetMethod("PasteRecord",All).Invoke(face,new object[]{"0x1234567890ABCDEF"});
                Check(Field<Control>(face,"input").Text==draft&&Field<Control>(face,"result").Text.Contains("复制采集记录"),
                    "model ID guidance preserves the captured face draft");
                Check(!Directory.Exists(Path.Combine(sandbox,"mods"))&&Directory.GetFileSystemEntries(ui).Length==0,"no apply or studio edits");
                w.Close();Application.DoEvents();
            }
            return 0;
        }catch(Exception e){Console.Error.WriteLine(e);return 1;}
    }
}

