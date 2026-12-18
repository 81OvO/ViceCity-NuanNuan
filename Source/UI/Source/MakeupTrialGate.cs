internal enum MakeupTrialMode { None, Pieces, Whole, Unknown }

// Holds only workbench trial provenance, never makes claims about the baseline makeup.
internal sealed class MakeupTrialGate
{
    private MakeupTrialMode active, pendingMode;
    private LiveMakeupStatus anchor, pendingAnchor;
    private ulong marker, pendingMarker;
    private bool pending, restoring;
    internal bool Confirmed { get; private set; }

    internal bool CanPreview(MakeupTrialMode requested, LiveMakeupStatus status)
    {
        return !pending && status != null && status.Ready && status.SameTarget(anchor) &&
            (requested == MakeupTrialMode.Pieces || requested == MakeupTrialMode.Whole) &&
            (active == MakeupTrialMode.None || active == requested);
    }

    internal bool CanRestore(LiveMakeupStatus status)
    {
        return !pending && status != null && status.Ready && status.SameTarget(anchor) && status.CanRestore;
    }

    internal void Submitted(MakeupTrialMode requested, ulong requestMarker, bool restore = false)
    {
        pending = true;
        restoring = restore;
        pendingMode = requested;
        pendingMarker = requestMarker;
        pendingAnchor = anchor;
    }

    internal void Observe(LiveMakeupStatus status, LiveMakeupResult? completed = null)
    {
        Confirmed = false;
        // LocalTimeout is produced only by a successful Submitted -> Canceled
        // exchange. The other cases are pre-write refusals from the worker.
        bool refused = completed == LiveMakeupResult.NotReady || completed == LiveMakeupResult.MissingLayer ||
            completed == LiveMakeupResult.MissingDonor || completed == LiveMakeupResult.LoadFailed ||
            completed == LiveMakeupResult.Invalid || completed == LiveMakeupResult.Expired ||
            completed == LiveMakeupResult.LocalTimeout;
        if (pending && !restoring && active == MakeupTrialMode.None && pendingAnchor != null && !pendingAnchor.CanRestore &&
            refused && status != null && status.Ready && status.HeartbeatFresh &&
            status.SameTarget(pendingAnchor) && pendingMarker != 0 &&
            status.RequestMarker == pendingMarker && !status.CanRestore) {
            anchor = status;
            marker = status.RequestMarker;
            pending = restoring = false;
            pendingMarker = 0;
            pendingAnchor = null;
            return;
        }
        if (status == null || !status.Ready) {
            if (completed.HasValue) Lost();
            return;
        }
        if (anchor == null || !status.SameTarget(anchor)) {
            bool cleanCohort = anchor == null || status.Session != anchor.Session;
            if (pending) {
                active = MakeupTrialMode.Unknown;
            } else if (cleanCohort) {
                active = status.HeartbeatFresh && !status.CanRestore ? MakeupTrialMode.None : MakeupTrialMode.Unknown;
            } else if (active != MakeupTrialMode.None || status.CanRestore) {
                active = MakeupTrialMode.Unknown;
            }
            anchor = status;
            marker = status.RequestMarker;
            if (completed.HasValue) Lost();
            return;
        }
        // Snapshot the actual pre-click restore state, including after an undo.
        anchor = status;
        if (pending) {
            if (!completed.HasValue) return;
            bool matching = status.HeartbeatFresh && status.SameTarget(pendingAnchor) &&
                pendingMarker != 0 && status.RequestMarker == pendingMarker;
            if (restoring) {
                active = matching && completed.Value == LiveMakeupResult.Restored && !status.CanRestore
                    ? MakeupTrialMode.None : MakeupTrialMode.Unknown;
            } else if (matching && status.CanRestore && (completed.Value == LiveMakeupResult.Applied ||
                       (completed.Value == LiveMakeupResult.AlreadySelected && active == MakeupTrialMode.None))) {
                active = pendingMode;
            } else if (!matching || completed.Value != LiveMakeupResult.AlreadySelected ||
                       status.CanRestore != (active == MakeupTrialMode.Pieces || active == MakeupTrialMode.Whole)) {
                active = MakeupTrialMode.Unknown;
            }
            Confirmed = matching && active != MakeupTrialMode.Unknown;
            marker = status.RequestMarker;
            pending = restoring = false;
            pendingMarker = 0;
            pendingAnchor = null;
            return;
        }
        if (completed.HasValue ||
            (active == MakeupTrialMode.None && status.CanRestore) ||
            ((active == MakeupTrialMode.Pieces || active == MakeupTrialMode.Whole) &&
             (!status.CanRestore || marker != status.RequestMarker))) active = MakeupTrialMode.Unknown;
        marker = status.RequestMarker;
    }

    internal void Lost()
    {
        Confirmed = false;
        if (pending || active != MakeupTrialMode.None) active = MakeupTrialMode.Unknown;
        pending = restoring = false;
        pendingMarker = 0;
        pendingAnchor = null;
    }

    internal string Guidance
    {
        get {
            switch (active) {
                case MakeupTrialMode.Pieces:
                    return "当前是分件试妆，改试整套前请先恢复。";
                case MakeupTrialMode.Whole:
                    return "当前是整套试妆，改试分件前请先恢复。";
                case MakeupTrialMode.Unknown:
                    return "无法确认当前试妆，已暂停新的试妆。若恢复可用，请先恢复并等待确认。";
                default:
                    return null;
            }
        }
    }
}
