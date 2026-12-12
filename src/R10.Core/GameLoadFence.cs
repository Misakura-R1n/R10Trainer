namespace R10.Core;

/// <summary>Once a component is observed, external data writes require a fresh, ready epoch.</summary>
internal sealed class GameLoadFence(Func<long> clock, HashSet<(int Pid, long? CreationFileTime)>? observedProcesses = null)
{
    internal const string SuspendedMessage = "读档或组件状态未确认，暂停数据写入，请等待游戏就绪。";
    // Only the fact that a process reported load epochs survives reselection. Each
    // connection must receive its own fresh heartbeat before it can write again.
    private readonly HashSet<(int Pid, long? CreationFileTime)> _observedProcesses = observedProcesses ?? [];
    private (int Pid, long? CreationFileTime)? _process;
    private bool _requiresEpoch;
    private GameLoadEpoch? _identity, _current;
    private long _observedAt, _revision;
    public long Revision { get { lock (_observedProcesses) return _revision; } }
    public void Attach((int Pid, long? CreationFileTime) process, bool hasLoadHooks)
    {
        lock (_observedProcesses)
        {
            _process = process;
            _requiresEpoch = _observedProcesses.Contains(process);
            RememberProcess(hasLoadHooks);
        }
    }
    public void ConfirmExit()
    {
        lock (_observedProcesses)
        {
            if (_process is { } process) _observedProcesses.Remove(process);
            _process = null;
            _identity = _current = null;
            _requiresEpoch = false;
            _revision++;
        }
    }
    private void RememberProcess(bool hasLoadHooks = false)
    {
        if (!_requiresEpoch && _process is { } process && (hasLoadHooks || _identity?.ProcessId == process.Pid))
        {
            _observedProcesses.Add(process);
            _requiresEpoch = true;
        }
    }
    public void Update(GameLoadEpoch? epoch)
    {
        lock (_observedProcesses)
        {
            if (epoch is not null && (_identity is null || epoch.ProcessId != _identity.ProcessId ||
                epoch.Session != _identity.Session || epoch.Generation != _identity.Generation))
            { _revision++; _identity=epoch; RememberProcess(); }
            _current=epoch; _observedAt=clock();
        }
    }
    public bool Allows(int pid) { lock (_observedProcesses) return AllowsCore(pid); }
    public bool IsCurrentSample(int pid, long revision, GameLoadEpoch? observed)
    {
        lock (_observedProcesses)
            return revision == _revision && observed == _current && AllowsCore(pid);
    }
    private bool AllowsCore(int pid) => (!_requiresEpoch && _identity is null) ||
        (_current is { Ready:true } epoch && epoch.ProcessId==pid && clock()-_observedAt is >=0 and <=1000);
    public Func<bool> CaptureGuard(int pid, long? expectedRevision = null)
    {
        lock (_observedProcesses)
        {
            if ((expectedRevision is not null && expectedRevision != _revision) || !AllowsCore(pid))
                throw new InvalidOperationException(SuspendedMessage);
            long revision=_revision;
            return () => { lock (_observedProcesses) return _revision==revision && AllowsCore(pid); };
        }
    }
}
