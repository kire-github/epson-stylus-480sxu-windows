<#
.SYNOPSIS
    Az Epson Stylus COLOR 480SXU nyomtató és háttérprogram eltávolítása (Windows 10 és 11).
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
$DescriptionPath = "$env:SystemRoot\System32\spool\drivers\*\3\epson480.*"
$TaskName = 'Epson480'
$PortName = 'EPSON480'
$MaxPortAttempts = 10

# Waiting pages would keep the printer in place. The restart releases the port when a program still has it open.
if (Get-Printer -Name $PrinterName -ErrorAction SilentlyContinue) {
    Get-PrintJob -PrinterName $PrinterName | Remove-PrintJob
    Remove-Printer -Name $PrinterName
    Restart-Service -Name Spooler -Force
    Remove-PrinterDriver -Name $PrinterName -ErrorAction SilentlyContinue
}

# Windows releases the port only a few seconds after the printer is gone.
for ($attempt = 1; $attempt -le $MaxPortAttempts; $attempt++) {
    if (-not (Get-PrinterPort -Name $PortName -ErrorAction SilentlyContinue)) {
        break
    }

    Remove-PrinterPort -Name $PortName -ErrorAction SilentlyContinue
    Start-Sleep -Seconds 1
}

if (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue) {
    Stop-ScheduledTask -TaskName $TaskName
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
}
Get-Process -Name epson480, gswin64c -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like "$ProgramFolder\*" } |
    Stop-Process -Force

# A window from any folder would keep the new one from opening.
Stop-Process -Name epson480w -Force

# The files stay locked for a moment.
Start-Sleep -Seconds 1

foreach ($path in $ShortcutPath, $ProgramFolder, $DataFolder, $UnfinishedPage, $DescriptionPath) {
    if (Test-Path -Path $path) {
        Remove-Item -Path $path -Recurse -Force
    }
}
