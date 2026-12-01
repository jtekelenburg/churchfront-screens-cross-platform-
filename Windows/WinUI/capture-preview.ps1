$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;

public static class WinUIWindowCapture {
    [StructLayout(LayoutKind.Sequential)]
    public struct Rectangle {
        public int Left;
        public int Top;
        public int Right;
        public int Bottom;
    }

    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetWindowRect(IntPtr window, out Rectangle rectangle);
}
'@

$folder = (Resolve-Path Windows/build/winui).Path
$log = Join-Path $env:RUNNER_TEMP 'winui-capture-stderr.log'
$app = Start-Process (Join-Path $folder ChurchfrontScreens.exe) -WorkingDirectory $folder -RedirectStandardError $log -PassThru
try {
    $deadline = [DateTime]::UtcNow.AddSeconds(20)
    do {
        Start-Sleep -Milliseconds 100
        $app.Refresh()
        if ($app.HasExited) { throw "WinUI closed before capture with exit code $($app.ExitCode)." }
    } until ((Test-Path $env:CUESCREENS_WINUI_CAPTURE) -or [DateTime]::UtcNow -ge $deadline)
    if (-not (Test-Path $env:CUESCREENS_WINUI_CAPTURE)) { throw 'WinUI did not become ready for capture.' }

    Start-Sleep -Seconds 2
    $app.Refresh()
    $rect = New-Object WinUIWindowCapture+Rectangle
    $handle = [IntPtr]::new([long](Get-Content -Raw $env:CUESCREENS_WINUI_CAPTURE))
    if (-not [WinUIWindowCapture]::GetWindowRect($handle, [ref]$rect)) {
        throw 'Could not find the WinUI operator window.'
    }
    $size = [System.Drawing.Size]::new(($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top))
    $bitmap = [System.Drawing.Bitmap]::new($size.Width, $size.Height)
    try {
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        try {
            $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $size)
        } finally {
            $graphics.Dispose()
        }
        $bitmap.Save((Join-Path $PWD 'Windows/build/windows-ui.png'), [System.Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $bitmap.Dispose()
    }
} finally {
    if (-not $app.HasExited) {
        if (-not $app.CloseMainWindow() -or -not $app.WaitForExit(3000)) { $app.Kill() }
    }
    Get-Content $log
}
