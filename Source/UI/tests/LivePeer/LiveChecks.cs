// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;

internal static class LiveChecks
{
    private static readonly string Root = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "fixture");
    private static readonly string Reader = Path.Combine(Root, "NuanNuanNpcReader");
    private static ulong Now { get { return LiveMakeupConnection.GetTickCount64(); } }

    private static void Check(bool ok, string name)
    {
        if (!ok) throw new InvalidOperationException(name);
    }

    // Only launch freshly compiled test peers. Commands advance a synthetic
    // world. Payloads travel through the production files and Win32 mapping.
    private sealed class Peer : IDisposable
    {
        private readonly Process process;
        internal int Id { get { return process.Id; } }

        internal Peer(string file, string mode)
        {
            process = Process.Start(new ProcessStartInfo(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, file), mode) {
                UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Root,
                RedirectStandardInput = true, RedirectStandardOutput = true
            });
            try { Check(Read() == "READY", file + " setup failed"); }
            catch { Dispose(); throw; }
        }

        private string Read()
        {
            var read = process.StandardOutput.ReadLineAsync();
            Check(read.Wait(15000) && read.Result != null, "Peer timeout or unexpected exit");
            return read.Result;
        }

        internal uint[] Send(string command)
        {
            process.StandardInput.WriteLine(command);
            string[] fields = Read().Split(' ');
            Check(fields[0] == "OK", "Peer rejected " + command);
            return fields.Skip(1).Select(UInt32.Parse).ToArray();
        }

        internal void Stop(string command)
        {
            Send(command);
            Check(process.WaitForExit(5000) && process.ExitCode == 0, "Peer shutdown");
        }

        public void Dispose()
        {
            using (process) {
                process.StandardInput.Close();
                if (!process.WaitForExit(2000)) process.Kill();
            }
        }
    }

    private static string Read(string file) { return Snapshots.Read(Path.Combine(Reader, file), 1024 * 1024); }

    private static NpcLook Grab(Peer peer, Person who, string mode)
    {
        string history = Read("history.jsonl");
        var request = new LookRequest(Reader, who, mode);
        peer.Send("tick");
        NpcLook look;
        string message;
        Check(request.Poll(Reader, DateTimeOffset.UtcNow, out look, out message) && look != null, mode + " " + message);
        Check(!look.Overlay && look.Layers.All(x => x.Model == who.Key) &&
            look.Layers.Select(x => x.KitId).SequenceEqual(new[] { "0x00000014", "0x0000001E", "0x00000028" }),
            "Unexpected makeup payload");
        Check(history == Read("history.jsonl"), "Makeup-only capture changed history");
        return look;
    }

    private static NpcLook Capture(Peer peer)
    {
        var scan = Snapshots.Scan(Read("nearby.json"));
        Check(scan.Status == "ready" && Snapshots.Fresh(scan.Observed, DateTimeOffset.UtcNow), "Fresh scan");
        var who = scan.People.Single();
        Check(who.Id == "NPC-000001" && who.Key == "0x95460BFDB3907738", "Nearby identity");
        var look = Grab(peer, who, "nearby");
        Check(!File.Exists(Path.Combine(Reader, "latest.json")), "Makeup-only capture wrote a full record");
        string token = Snapshots.WriteRequest(Reader, who);
        peer.Send("tick");
        var person = Snapshots.Capture(Read("latest.json"));
        Check(!person.Live && person.Source == "nearby_request" && person.RequestId == token &&
              person.Identity == who.Identity, "Matched capture request");
        var saved = Snapshots.History(Path.Combine(Reader, "history.jsonl")).Single();
        string config = FaceImport.FromPerson(person).Config();
        Check(config == FaceImport.FromPerson(saved).Config() && config.Contains("head=CC0BA891") &&
            config.Contains("eyes=10000001") && config.Contains("hair=999E33C4"), "Face import and history");
        Console.WriteLine("PASS nearby capture -> face import + history, makeup-only capture without a full record");

        peer.Send("lock");
        var locked = Snapshots.Capture(Read("latest.json"));
        Check(locked.Live && locked.Source == "interaction_lock" && locked.Identity == who.Identity &&
            Snapshots.Scan(Read("nearby.json")).MakeupLock.Identity == locked.Identity, "Z then right-button lock");
        Check(Grab(peer, locked, "lock").Identity == look.Identity, "Lock and nearby layers differ");
        peer.Send("release");
        Check(!Snapshots.Capture(Read("latest.json")).Live, "Released target still marked live");

        var stale = new LookRequest(Reader, who, "nearby");
        File.SetLastWriteTimeUtc(Path.Combine(Reader, "makeup-request.txt"), DateTime.UtcNow.AddMinutes(-1));
        peer.Send("tick");
        NpcLook ignored;
        string message;
        Check(stale.Poll(Reader, DateTimeOffset.UtcNow, out ignored, out message) && ignored == null &&
            Snapshots.Text(Snapshots.Object(Read("makeup-result.json")), "appearance_status") == "expired",
            "Expired request");
        var old = new LookRequest(Reader, who, "nearby");
        peer.Send("swap");
        peer.Send("tick");
        Check(Snapshots.Scan(Read("nearby.json")).Session != who.Session &&
            !old.Poll(Reader, DateTimeOffset.UtcNow, out ignored, out message), "Old-session request replayed");
        peer.Send("reset");
        Check(Snapshots.Scan(Read("nearby.json")).Status == "inactive", "Reader reset");
        Console.WriteLine("PASS lock -> three makeup layers, release, stale request, session change and reset");
        return look;
    }

    private static void State(uint[] state, uint writes, params uint[] kits)
    {
        Check(state[0] == writes && state[1] == kits.Length &&
            state.Skip(3).OrderBy(x => x).SequenceEqual(kits.OrderBy(x => x)),
            "Unexpected writes/count/releases/kits: " + String.Join(" ", state));
    }

    private static uint[] Complete(Peer peer, LiveMakeupConnection client, LiveMakeupResult expected)
    {
        uint[] state = peer.Send("run");
        var result = client.Poll(Now);
        Check(result == expected, "Expected " + expected + ", received " + (result.HasValue ? result.ToString() : "pending"));
        Console.WriteLine("PASS {0}, writes/count/releases/kits {1}", expected, String.Join(" ", state));
        return state;
    }

    private static void TryOn(Peer peer, LiveMakeupConnection client, NpcLook look)
    {
        Check(!client.ReadStatus(Now).Ready, "Starting the peer alone enabled preview");
        peer.Send("pause");
        State(peer.Send("run"), 0, 10);
        var paused = client.ReadStatus(Now);
        Check(paused.QueueOnly && !paused.CanRestore, "Pause must only allow queueing");
        client.SendLook(paused, look, Now);
        State(peer.Send("step"), 0, 10);
        Check(client.Poll(Now) == null && !client.CancelBeforeClose(), "Paused request was not held");
        peer.Send("resume");
        State(Complete(peer, client, LiveMakeupResult.Applied), 1, 20, 30, 40);
        Check(client.ReadStatus(Now).CanRestore, "No restore point after preview");

        var shadow = new LookLayer("0x8CBFFD53", "0x00000032", look.Layers[0].Model);
        client.SendLook(client.ReadStatus(Now), new NpcLook("overlay", new[] { shadow }, true, false), Now);
        State(Complete(peer, client, LiveMakeupResult.Applied), 2, 20, 30, 40, 50);
        client.Send(client.ReadStatus(Now), LiveMakeupOperation.Restore, 0, Now);
        var restored = Complete(peer, client, LiveMakeupResult.Restored);
        State(restored, 3, 10);
        Check(restored[2] == 1 && !client.ReadStatus(Now).CanRestore, "Donor release and restore point retirement");

        var before = client.ReadStatus(Now);
        client.SendLook(before, look, Now);
        peer.Send("swap");
        State(Complete(peer, client, LiveMakeupResult.TargetChanged), 3, 10);
        Check(!before.SameTarget(client.ReadStatus(Now)), "Target identity was reused");
        client.Send(client.ReadStatus(Now), LiveMakeupOperation.Apply, MakeupCatalogChoice.Load()[0].Hash, Now);
        State(Complete(peer, client, LiveMakeupResult.Applied), 4, 0xA250BA49, 0x17401627, 0x0EE54B75, 0xBB0A7FD4);
        client.Send(client.ReadStatus(Now), LiveMakeupOperation.Restore, 0, Now);
        peer.Send("manual");
        State(Complete(peer, client, LiveMakeupResult.WardrobeChanged), 4, 90);
        Check(!client.ReadStatus(Now).CanRestore, "Manual change did not retire restore point");

        var session = client.ReadStatus(Now);
        client.SendLook(session, look, Now);
        State(peer.Send("reset"), 4, 90);
        Check(client.Poll(Now) == LiveMakeupResult.NotReady, "Session revocation");
        State(peer.Send("run"), 4, 90);
        Check(session.Session != client.ReadStatus(Now).Session, "Reused revoked generation");
    }

    private static void Main()
    {
        Check(!Directory.Exists(Root), "A fresh, isolated fixture directory is required");
        Directory.CreateDirectory(Root);
        NpcLook look;
        using (var reader = new Peer("reader-test.exe", "--serve")) {
            look = Capture(reader);
            reader.Stop("quit");
        }
        using (var peer = new Peer("live-test.exe", "--peer")) {
            var mapping = MemoryMappedFile.OpenExisting(LiveMakeupConnection.MapName(peer.Id), MemoryMappedFileRights.ReadWrite);
            using (var client = new LiveMakeupConnection(peer.Id, mapping)) TryOn(peer, client, look);
            peer.Stop("stop");
        }
        Console.WriteLine("PASS synthetic cross-process capture, makeup, restore and revocation");
    }
}
