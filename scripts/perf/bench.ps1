<#
.SYNOPSIS
Says how much faster -New is than -Base on the models in models.csv.
.DESCRIPTION
Runs the two executables in turn, one process at a time, and prints the least
CPU and wall time of each and the ratios New/Base (below 1 is faster). Times
cover the whole process, startup and setup included. Short models get extra
runs, until each executable has used -MinSeconds or done 40 runs.
Runs use the performance cores only, unless -Threads needs more cores.
Leave EVOLVER_PERF unset: the phase timer slows formulas down.
.EXAMPLE
scripts/perf/bench.ps1 -Base build-baseline/evolver.exe -New build-native/bin/evolver.exe -Quick
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Base,
    [Parameter(Mandatory)][string]$New,
    [string[]]$Models,
    [ValidateRange(1,1000)][int]$Runs = 5,
    [switch]$Quick,
    [ValidateRange(1,1024)][int]$Threads = 1,
    [ValidateRange(0,600)][double]$MinSeconds = 2
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
if ($env:EVOLVER_PERF) {throw 'EVOLVER_PERF is set and would distort the times. Unset it first.'}

if (!('EvolverPerf' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class EvolverPerf {
    [DllImport("kernel32.dll")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("kernel32.dll")] static extern bool GetSystemTimes(out long idle, out long kernel, out long user);
    [DllImport("kernel32.dll")] static extern bool GetSystemCpuSetInformation(IntPtr info, int length, out int needed, IntPtr process, int flags);
    // Finer than the process times, which step by 15.6 ms.
    public static ulong Cycles(IntPtr process) {
        ulong c;
        if (!QueryProcessCycleTime(process, out c)) throw new System.ComponentModel.Win32Exception();
        return c;
    }
    // Idle and total seconds, summed over all processors.
    public static double[] SystemTimes() {
        long i, k, u;
        if (!GetSystemTimes(out i, out k, out u)) throw new System.ComponentModel.Win32Exception();
        return new double[] { i / 1e7, (k + u) / 1e7 };
    }
    // Affinity mask of the processors in the fastest class (first group only).
    public static long FastProcessors() {
        int size;
        GetSystemCpuSetInformation(IntPtr.Zero, 0, out size, IntPtr.Zero, 0);
        IntPtr p = Marshal.AllocHGlobal(size);
        try {
            if (!GetSystemCpuSetInformation(p, size, out size, IntPtr.Zero, 0)) return 0;
            int best = -1; long mask = 0;
            for (int at = 0; at < size; at += Marshal.ReadInt32(p, at)) {
                if (Marshal.ReadInt16(p, at + 12) != 0) continue;
                int kind = Marshal.ReadByte(p, at + 18);
                if (kind > best) { best = kind; mask = 0; }
                if (kind == best) mask |= 1L << Marshal.ReadByte(p, at + 14);
            }
            return mask;
        } finally { Marshal.FreeHGlobal(p); }
    }
}
'@
}

$exes = @((Resolve-Path -LiteralPath $Base).Path, (Resolve-Path -LiteralPath $New).Path)
$rows = @(Get-PerfModel $Models $Quick)
$commandFile = [IO.Path]::GetTempFileName()
$self = [Diagnostics.Process]::GetCurrentProcess()
$affinity = $self.ProcessorAffinity
$ratios = @()
$busyModels = @()
$cyclesPerSecond = 0.0
try {
    # Child processes inherit the affinity.
    $fast = [EvolverPerf]::FastProcessors() -band $affinity.ToInt64()
    $fastCount = ([Convert]::ToString($fast, 2) -replace '0', '').Length
    if ($fast -and $fastCount -ge $Threads) {$self.ProcessorAffinity = [IntPtr]$fast}
    "Base $($exes[0])"
    "New  $($exes[1])"
    "$Threads thread(s), least of at least $Runs runs, seconds, ratio = New/Base"
    $format = '{0,-11}{1,5}{2,10}{3,10}{4,8}{5,10}{6,10}{7,8}'
    $format -f 'model', 'runs', 'base cpu', 'new cpu', 'ratio', 'base wall', 'new wall', 'ratio'
    foreach ($row in $rows) {
        Write-PerfCommand $row $commandFile
        $cpu = @([double]::MaxValue, [double]::MaxValue)
        $wall = @([double]::MaxValue, [double]::MaxValue)
        $used = 0.0
        $childCpu = 0.0
        $before = [EvolverPerf]::SystemTimes()
        $clock = [Diagnostics.Stopwatch]::StartNew()
        for ($i = 0; $i -lt $Runs -or ($i -lt 40 -and $used -lt 2 * $MinSeconds); $i++) {
            foreach ($which in $(if ($i % 2) {1, 0} else {0, 1})) {
                $watch = [Diagnostics.Stopwatch]::StartNew()
                $run = Start-PerfRun $exes[$which] $row $Threads $commandFile
                try {
                    $run.Process.WaitForExit()
                    $seconds = $watch.Elapsed.TotalSeconds
                    $cycles = [double][EvolverPerf]::Cycles($run.Process.Handle)
                    $failure = Get-PerfFailure $run
                    if ($failure) {throw "$($row.name) with $($exes[$which]): $failure"}
                    $childCpu += $run.Process.TotalProcessorTime.TotalSeconds
                } finally {
                    if (!$run.Process.HasExited) {$run.Process.Kill()}
                    $run.Process.Dispose()
                }
                $used += $seconds
                $wall[$which] = [Math]::Min($wall[$which], $seconds)
                $cpu[$which] = [Math]::Min($cpu[$which], $cycles)
            }
        }
        $elapsed = $clock.Elapsed.TotalSeconds
        $after = [EvolverPerf]::SystemTimes()
        if (!$cyclesPerSecond) {
            # Cycle counts run at the fixed base clock, which Windows reports in MHz.
            $cyclesPerSecond = 1e6 * (Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0').'~MHz'
        }
        $total = $after[1] - $before[1]
        $others = ($total - ($after[0] - $before[0]) - $childCpu) / [Math]::Max($total, 0.001)
        $ratio = @(($cpu[1] / $cpu[0]), ($wall[1] / $wall[0]))
        $ratios += , $ratio
        $line = $format -f $row.name, $i, ($cpu[0] / $cyclesPerSecond).ToString('F4'), ($cpu[1] / $cyclesPerSecond).ToString('F4'),
            $ratio[0].ToString('F3'), $wall[0].ToString('F4'), $wall[1].ToString('F4'), $ratio[1].ToString('F3')
        if ($others -gt 0.25) {
            $busyModels += $row.name
            $line += "  other processes used $($others.ToString('P0')) of the CPU"
        }
        $line
    }
    $mean = foreach ($k in 0, 1) {
        [Math]::Exp(($ratios | ForEach-Object {[Math]::Log($_[$k])} | Measure-Object -Average).Average).ToString('F3')
    }
    $format -f 'geomean', '', '', '', $mean[0], '', '', $mean[1]
    if ($busyModels) {
        Write-Warning "Other processes used more than 25% of the CPU during: $($busyModels -join ', '). Repeat these."
    }
} finally {
    $self.ProcessorAffinity = $affinity
    Remove-Item -LiteralPath $commandFile
}
