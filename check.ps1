# Comprobacion del pipeline. Graba tres casos y verifica el resultado:
#   1. pantalla completa + audio del sistema (tono continuo)
#   2. ventana, dos veces seguidas (la segunda no debe salir vacia)
#   3. microfono activo: el MP4 debe tener dos pistas de audio
#
#   powershell -ExecutionPolicy Bypass -File check.ps1
#
# Da PASS o FAIL por caso y devuelve 1 si alguno falla.

$ErrorActionPreference = 'Stop'

Add-Type @"
using System;
using System.Runtime.InteropServices;
public class RyuCheck {
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls, string title);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe = Join-Path $root 'ryu.exe'
$ini = Join-Path $root 'RyuRecorder.ini'
$tone = Join-Path $env:TEMP 'ryu_check_tone.wav'
$raw = Join-Path $env:TEMP 'ryu_check.pcm'

function PressRecord {
    [RyuCheck]::keybd_event(0x11, 0, 0, [IntPtr]::Zero)
    [RyuCheck]::keybd_event(0x12, 0, 0, [IntPtr]::Zero)
    [RyuCheck]::keybd_event(0x52, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [RyuCheck]::keybd_event(0x52, 0, 2, [IntPtr]::Zero)
    [RyuCheck]::keybd_event(0x12, 0, 2, [IntPtr]::Zero)
    [RyuCheck]::keybd_event(0x11, 0, 2, [IntPtr]::Zero)
}

function CloseDialogs {
    for ($i = 0; $i -lt 5; $i++) {
        $dlg = [RyuCheck]::FindWindowW('#32770', [NullString]::Value)
        if ($dlg -eq [IntPtr]::Zero) { return }
        [RyuCheck]::PostMessage($dlg, 0x0111, (New-Object System.IntPtr(1)), [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 300
    }
}

function Set-Ini([string]$body) {
    Set-Content -Path $ini -Value $body -Encoding Default
}

function Out-Dir {
    $dir = Join-Path $root 'Grabaciones'
    if (Test-Path $ini) {
        $match = Select-String -Path $ini -Pattern '^outputDir=(.+)$'
        if ($match -and $match.Matches[0].Groups[1].Value) { $dir = $match.Matches[0].Groups[1].Value }
    }
    return $dir
}

function Start-App {
    Get-Process ryu, ffmpeg -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
    $app = Start-Process -FilePath $exe -PassThru
    # El primer arranque prueba QSV y puede tardar: se espera al dock, no un
    # tiempo fijo, o el primer atajo se pierde.
    $deadline = (Get-Date).AddSeconds(15)
    while ((Get-Date) -lt $deadline) {
        if ([RyuCheck]::FindWindowW('RyuBarWnd', [NullString]::Value) -ne [IntPtr]::Zero) {
            break
        }
        Start-Sleep -Milliseconds 200
    }
    Start-Sleep -Milliseconds 500
    return $app
}

function Stop-App($app) {
    CloseDialogs
    Get-Process -Id $app.Id -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
}

function New-Files([string]$dir, [string[]]$before) {
    return @(Get-ChildItem $dir -Filter *.mp4 | Where-Object { $before -notcontains $_.FullName } |
             Sort-Object LastWriteTime)
}

$failures = 0
$backup = $null
if (Test-Path $ini) {
    $backup = "$ini.check-backup"
    Copy-Item $ini $backup -Force
}

try {
    ffmpeg -hide_banner -loglevel error -f lavfi -i "sine=frequency=440:duration=30" -ac 2 -ar 44100 -y $tone
    $dir = Out-Dir
    New-Item -ItemType Directory -Force -Path $dir | Out-Null

    # --- 1. pantalla + audio del sistema ---
    Set-Ini "[ryu]`nfps=30`naudio=1`nmic=0`nwindowCapture=0"
    $before = @(Get-ChildItem $dir -Filter *.mp4 | Select-Object -ExpandProperty FullName)
    $app = Start-App
    $player = New-Object System.Media.SoundPlayer $tone
    $player.Play()
    Start-Sleep -Milliseconds 300
    PressRecord
    Start-Sleep -Seconds 6
    PressRecord
    Start-Sleep -Seconds 8
    $player.Stop()
    Stop-App $app

    $files = New-Files $dir $before
    if ($files.Count -eq 0) {
        Write-Host 'CASO 1 (pantalla): FAIL - no se creo el MP4'
        $failures++
    } else {
        $file = $files[-1]
        ffmpeg -hide_banner -loglevel error -i $file.FullName -vn -ac 1 -ar 8000 -f s16le -y $raw
        $bytes = [IO.File]::ReadAllBytes($raw)
        $window = 800
        $levels = @()
        for ($i = 0; $i + $window * 2 -le $bytes.Length; $i += $window * 2) {
            $sum = 0.0
            for ($j = 0; $j -lt $window * 2; $j += 2) {
                $v = [BitConverter]::ToInt16($bytes, $i + $j)
                $sum += [double]$v * $v
            }
            $levels += [Math]::Sqrt($sum / $window)
        }
        $mean = ($levels | Measure-Object -Average).Average
        $gaps = @($levels | Where-Object { $_ -lt ($mean * 0.3) }).Count
        $duration = [double](ffprobe -v error -show_entries format=duration -of csv=p=0 $file.FullName)
        $ok = ($mean -gt 100) -and ($gaps -eq 0) -and ([Math]::Abs($duration - 6) -lt 1.5)
        Write-Host ("CASO 1 (pantalla): {0}  duracion={1:N2}s nivel={2:N0} huecos={3}" -f
                    $(if ($ok) { 'PASS' } else { 'FAIL' }), $duration, $mean, $gaps)
        if (-not $ok) { $failures++ }
    }

    # --- 2. ventana, dos veces seguidas ---
    $np = Get-Process notepad -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle } | Select-Object -First 1
    if (-not $np) {
        Start-Process notepad | Out-Null
        Start-Sleep -Seconds 2
        $np = Get-Process notepad | Where-Object { $_.MainWindowTitle } | Select-Object -First 1
    }
    if (-not $np) {
        Write-Host 'CASO 2 (ventana): SKIP - no hay ventana para probar'
    } else {
        $title = $np.MainWindowTitle
        Set-Ini "[ryu]`nfps=30`naudio=1`nmic=0`nwindowCapture=1`nwindowTitle=$title"
        $before = @(Get-ChildItem $dir -Filter *.mp4 | Select-Object -ExpandProperty FullName)
        $app = Start-App
        PressRecord
        Start-Sleep -Seconds 3
        PressRecord
        Start-Sleep -Seconds 6
        PressRecord
        Start-Sleep -Seconds 3
        PressRecord
        Start-Sleep -Seconds 6
        Stop-App $app

        $files = New-Files $dir $before
        $ok = $files.Count -ge 2
        $frameReport = @()
        foreach ($file in $files) {
            $frames = [int](ffprobe -v error -count_frames -select_streams v:0 `
                            -show_entries stream=nb_read_frames -of csv=p=0 $file.FullName)
            $frameReport += $frames
            if ($frames -lt 10) { $ok = $false }
        }
        Write-Host ("CASO 2 (ventana x2): {0}  grabaciones={1} frames={2}" -f
                    $(if ($ok) { 'PASS' } else { 'FAIL' }), $files.Count, ($frameReport -join '+'))
        if (-not $ok) { $failures++ }
    }

    # --- 3. microfono: dos pistas ---
    Set-Ini "[ryu]`nfps=30`naudio=1`nmic=1`nwindowCapture=0"
    $before = @(Get-ChildItem $dir -Filter *.mp4 | Select-Object -ExpandProperty FullName)
    $app = Start-App
    PressRecord
    Start-Sleep -Seconds 3
    PressRecord
    Start-Sleep -Seconds 7
    Stop-App $app

    $files = New-Files $dir $before
    if ($files.Count -eq 0) {
        Write-Host 'CASO 3 (micro): FAIL - no se creo el MP4'
        $failures++
    } else {
        $streams = @(ffprobe -v error -select_streams a -show_entries stream=index -of csv=p=0 $files[-1].FullName)
        $ok = $streams.Count -eq 2
        Write-Host ("CASO 3 (micro): {0}  pistas de audio={1}" -f
                    $(if ($ok) { 'PASS' } else { 'FAIL' }), $streams.Count)
        if (-not $ok) { $failures++ }
    }

    if ($failures -eq 0) { Write-Host 'TODO OK'; exit 0 }
    Write-Host ("FALLOS: " + $failures)
    exit 1
}
catch {
    Write-Host ("FAIL: " + $_.Exception.Message)
    exit 1
}
finally {
    Get-Process ryu, ffmpeg -ErrorAction SilentlyContinue | Stop-Process -Force
    if ($backup -and (Test-Path $backup)) {
        Move-Item $backup $ini -Force
    }
}
