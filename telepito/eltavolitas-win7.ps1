<#
.SYNOPSIS
    Az Epson Stylus COLOR 480SXU nyomtató és háttérprogram eltávolítása (Windows 7).
.DESCRIPTION
    Also runs at the start of every installation, so nothing here may fail when a part is missing.
    The name of the shortcut depends on the language of the installed version.
#>
$ErrorActionPreference = 'SilentlyContinue'

$PrinterName = 'Epson Stylus COLOR 480SXU'
$ProgramFolder = "$env:ProgramFiles\Epson480"
$DataFolder = "$env:ProgramData\Epson480"
$UnfinishedPage = "$env:SystemRoot\ServiceProfiles\LocalService\AppData\Local\Temp\epson480.*"
$ShortcutPath = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\Epson 480 *.lnk"
$TaskName = 'Epson480'
$PortName = 'EPSON480'
$MaxPortAttempts = 10

# Waiting pages would keep the printer in place. The restart releases the port when a program still has it open.
$printer = Get-WmiObject -Class Win32_Printer -Filter "Name='$PrinterName'"
if ($printer) {
    $printer.CancelAllJobs() | Out-Null
    rundll32 printui.dll,PrintUIEntry /dl /n $PrinterName /q | Out-Null
    Restart-Service -Name Spooler -Force
}

# Windows releases the port only a few seconds after the printer is gone.
for ($attempt = 1; $attempt -le $MaxPortAttempts; $attempt++) {
    $port = Get-WmiObject -Class Win32_TCPIPPrinterPort -Filter "Name='$PortName'" -EnableAllPrivileges
    if (-not $port) {
        break
    }

    $port.Delete()
    Start-Sleep -Seconds 1
}

cmd /c "schtasks /end /tn $TaskName >nul 2>&1"
cmd /c "schtasks /delete /tn $TaskName /f >nul 2>&1"
cmd /c 'taskkill /f /im epson480.exe /im epson480w.exe >nul 2>&1'

# The files stay locked for a moment.
Start-Sleep -Seconds 1

foreach ($path in $ShortcutPath, $ProgramFolder, $DataFolder, $UnfinishedPage) {
    if (Test-Path -Path $path) {
        Remove-Item -Path $path -Recurse -Force
    }
}
