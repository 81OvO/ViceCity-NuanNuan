internal enum NativeWait { Pending, Send, Expired, TargetChanged, Blocked }

internal sealed class NativeMakeupQueue
{
    internal const ulong StableMs = 1100, DeadlineMs = 15000;
    internal const ulong MaxSampleGap = 750;
    private LiveMakeupStatus anchor;
    private MakeupCatalogChoice choice;
    private ulong started, lastGood, lastStamp, firstStamp;
    private ulong? goodSince;

    internal bool Waiting { get { return choice != null; } }
    internal string Name { get { return choice == null ? null : choice.Name; } }

    internal bool Start(MakeupCatalogChoice selected, LiveMakeupStatus current, ulong now)
    {
        if (Waiting || selected == null || current == null || !current.Ready) return false;
        choice = selected;
        anchor = current;
        started = now;
        lastStamp = current.HeartbeatStamp;
        goodSince = null;
        return true;
    }

    internal bool Cancel()
    {
        bool wasWaiting = Waiting;
        choice = null;
        anchor = null;
        goodSince = null;
        return wasWaiting;
    }

    internal NativeWait Advance(LiveMakeupStatus current, bool allowed, bool busy, ulong now,
                                out MakeupCatalogChoice send)
    {
        send = null;
        if (!Waiting) return NativeWait.Pending;
        if (now < started || now - started >= DeadlineMs) { Cancel(); return NativeWait.Expired; }
        if (current == null || !current.SameTarget(anchor)) { Cancel(); return NativeWait.TargetChanged; }
        if (busy || current.CanRestore != anchor.CanRestore || current.RequestMarker != anchor.RequestMarker ||
            !current.Ready || !allowed || current.HeartbeatStamp == 0 ||
            current.HeartbeatStamp < lastStamp ||
            (goodSince.HasValue && (now < lastGood || now - lastGood > MaxSampleGap ||
                current.HeartbeatStamp - lastStamp > MaxSampleGap))) { Cancel(); return NativeWait.Blocked; }
        if (current.QueueOnly || (now > current.HeartbeatStamp && now - current.HeartbeatStamp > MaxSampleGap)) {
            if (goodSince.HasValue) { Cancel(); return NativeWait.Blocked; }
            lastStamp = current.HeartbeatStamp;
            return NativeWait.Pending;
        }
        // Both clocks must advance. Repainting one sample cannot confirm readiness.
        if (goodSince.HasValue && current.HeartbeatStamp == lastStamp) return NativeWait.Pending;
        if (!goodSince.HasValue) {
            goodSince = now;
            firstStamp = current.HeartbeatStamp;
        }
        lastGood = now;
        lastStamp = current.HeartbeatStamp;
        if (now - goodSince.Value < StableMs || lastStamp - firstStamp < StableMs) return NativeWait.Pending;
        send = choice;
        Cancel(); // One attempt only, consumed before the normal transport call.
        return NativeWait.Send;
    }
}
