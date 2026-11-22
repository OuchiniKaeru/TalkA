# Holds the dictation key, plays a recording, and reads back what the app typed.
#
#   powershell -ExecutionPolicy Bypass -File checks/dictate_smoke.ps1
#
# It needs the app built in build\Release, a WAVE file of speech, and the app not already running.

param(
    [string]$Exe = "build\Release\talka.exe",
    [string]$Config = "talka.json",
    [string]$Wav = "sample.wav",
    [string]$Out = "clip.txt"
)

$ErrorActionPreference = "Stop"

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class Key {
    [StructLayout(LayoutKind.Sequential)] public struct INPUT { public uint Type; public KEYBDINPUT Ki; }
    [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort Vk; public ushort Scan; public uint Flags; public uint Time; public IntPtr ExtraInfo; }
    [DllImport("user32.dll", SetLastError = true)] public static extern uint SendInput(uint n, INPUT[] inputs, int size);
    static INPUT Make(ushort vk, uint flags) {
        return new INPUT { Type = 1, Ki = new KEYBDINPUT { Vk = vk, Scan = 0, Flags = flags, Time = 0, ExtraInfo = IntPtr.Zero } };
    }
    public static void Down(ushort vk, bool extended) { SendInput(1, new[] { Make(vk, extended ? 0x0008u : 0) }, Marshal.SizeOf<INPUT>()); }
    public static void Up(ushort vk, bool extended) { SendInput(1, new[] { Make(vk, (extended ? 0x0008u : 0) | 0x0002u) }, Marshal.SizeOf<INPUT>()); }
}
"@

Get-Process talka -ErrorAction SilentlyContinue | Stop-Process -Force
Get-Process notepad -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 500

$app = Start-Process -FilePath $Exe -ArgumentList "--console", "--config", $Config -PassThru
Start-Sleep -Seconds 20

Start-Process notepad
Start-Sleep -Seconds 2
$ws = New-Object -ComObject WScript.Shell
$ws.AppActivate('notepad') | Out-Null
Start-Sleep -Seconds 1

[Key]::Down(0xA1, $true)
Start-Sleep -Milliseconds 500
$player = New-Object System.Media.SoundPlayer -ArgumentList $Wav
$player.PlaySync()
Start-Sleep -Milliseconds 500
[Key]::Up(0xA1, $true)

Start-Sleep -Seconds 20
$ws.AppActivate('notepad') | Out-Null
Start-Sleep -Seconds 1
$ws.SendKeys('^a')
Start-Sleep -Milliseconds 500
$ws.SendKeys('^c')
Start-Sleep -Seconds 1
Get-Clipboard | Out-File -Encoding utf8 $Out

$app | Stop-Process -Force
Get-Process notepad -ErrorAction SilentlyContinue | Stop-Process -Force

Write-Output "typed: $(Get-Content -Raw -Encoding utf8 $Out)"
