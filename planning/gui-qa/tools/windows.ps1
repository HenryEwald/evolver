# Lists the visible top-level window titles of a process (diagnoses a hung
# verify route: a modal dialog title shows what it waits for).
# Usage: planning/gui-qa/tools/windows.ps1 -Id <pid>   (default: every evolver-gui)
param([int]$Id)
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;using System.Collections.Generic;
public class QaWindows{public delegate bool P(IntPtr h,IntPtr l);
[DllImport("user32.dll")]public static extern bool EnumWindows(P p,IntPtr l);
[DllImport("user32.dll")]public static extern int GetWindowThreadProcessId(IntPtr h,out int pid);
[DllImport("user32.dll")]public static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
public static List<string> L(int id){var r=new List<string>();EnumWindows((h,l)=>{int p;GetWindowThreadProcessId(h,out p);
if(p==id&&IsWindowVisible(h)){var s=new StringBuilder(256);GetWindowText(h,s,256);r.Add(s.ToString());}return true;},IntPtr.Zero);return r;}}
'@
$ids=if($Id){@($Id)}else{@(Get-Process evolver-gui -ErrorAction SilentlyContinue | ForEach-Object Id)}
foreach($i in $ids){ [QaWindows]::L($i) | ForEach-Object { "$i`t$_" } }
