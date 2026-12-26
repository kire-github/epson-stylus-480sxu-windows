<#
.SYNOPSIS
    Epson Stylus COLOR 480SXU telepítése 64 bites Windows 7 SP1 alá.
.DESCRIPTION
    Does the same as telepites.ps1, but with what PowerShell 2.0 and Windows 7 offer: there are no
    commands yet for printers and scheduled tasks. The driver is Windows' own PostScript driver.
#>
$ErrorActionPreference = 'Stop'
trap {
    Write-Host "HIBA: $_" -ForegroundColor Red
    exit 1
}

$PrinterName = 'Epson Stylus COLOR 480SXU'
$PackageFolder = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProgramFolder = "$env:ProgramFiles\Epson480"
$DataFolder = "$env:ProgramData\Epson480"
$ShortcutPath = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\Epson 480 karbantartás.lnk"
$TaskName = 'Epson480'
$PortName = 'EPSON480'
$PortNumber = 9148
$DriverName = 'MS Publisher Color Printer'
$LocalServiceSid = 'S-1-5-19'
$UsersSid = 'S-1-5-32-545'
$QualityFile = "$DataFolder\quality.txt"
$ServicePack1Build = 7601
$RestartRequired = 3010

function Assert-SupportedSystem {
    $build = [Environment]::OSVersion.Version.Build
    if ($env:PROCESSOR_ARCHITECTURE -ne 'AMD64' -or $build -lt $ServicePack1Build) {
        throw '64 bites Windows 7 szükséges, SP1 szervizcsomaggal.'
    }
}

# Also clears the "downloaded from the internet" mark, or Windows asks for permission at every start.
function Copy-ProgramFile {
    New-Item -ItemType Directory -Path $ProgramFolder, $DataFolder -Force | Out-Null
    Copy-Item -Path "$PackageFolder\program\*" -Destination $ProgramFolder -Recurse -Force

    foreach ($file in 'epson480.exe', 'epson480w.exe', 'gswin64c.exe', 'gsdll64.dll') {
        cmd /c "echo.>`"$ProgramFolder\${file}:Zone.Identifier`""
    }

    icacls $DataFolder /grant "*${LocalServiceSid}:(OI)(CI)M" | Out-Null

    New-Item -ItemType File -Path $QualityFile -Force | Out-Null
    icacls $QualityFile /grant "*${UsersSid}:M" | Out-Null
}

# Ghostscript needs this runtime. Returns the exit code of its installer.
function Install-VisualCppRuntime {
    $success = 0
    $newerVersionPresent = 1638

    & "$PackageFolder\vcredist_x64.exe" /install /quiet /norestart | Out-Null
    $exitCode = $LASTEXITCODE
    if ($success, $newerVersionPresent, $RestartRequired -notcontains $exitCode) {
        throw "A Visual C++ telepítése nem sikerült (hibakód: $exitCode)."
    }

    return $exitCode
}

# Converts a small page, so that a broken installation shows up now and not with the first print.
function Test-Conversion {
    param([int]$RuntimeExitCode)

    $testPage = "$DataFolder\proba.ps"
    $printerData = "$DataFolder\proba.prn"
    $postScript = '/Helvetica findfont 20 scalefont setfont 72 720 moveto (Epson 480) show showpage'

    Set-Content -Path $testPage -Value '%!PS', $postScript -Encoding ASCII
    $conversion = Start-Process -FilePath "$ProgramFolder\epson480.exe" `
        -ArgumentList "convert `"$testPage`" `"$printerData`"" -Wait -PassThru -WindowStyle Hidden
    Remove-Item -Path "$DataFolder\proba.*"

    if ($conversion.ExitCode -eq 0) {
        return
    }

    if ($RuntimeExitCode -eq $RestartRequired) {
        throw 'Indítsd újra a gépet, majd futtasd újra a telepítőt.'
    }

    throw 'Az oldalátalakító nem működik ezen a gépen.'
}

function Register-PrintService {
    $taskFile = "$DataFolder\feladat.xml"
    $taskXml = @"
<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <Triggers>
    <BootTrigger>
      <Enabled>true</Enabled>
    </BootTrigger>
  </Triggers>
  <Principals>
    <Principal id="LocalService">
      <UserId>$LocalServiceSid</UserId>
    </Principal>
  </Principals>
  <Settings>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>
    <RestartOnFailure>
      <Interval>PT1M</Interval>
      <Count>99</Count>
    </RestartOnFailure>
  </Settings>
  <Actions Context="LocalService">
    <Exec>
      <Command>$ProgramFolder\epson480.exe</Command>
      <Arguments>serve "$DataFolder\naplo.txt"</Arguments>
    </Exec>
  </Actions>
</Task>
"@

    Set-Content -Path $taskFile -Value $taskXml -Encoding Unicode
    schtasks /create /tn $TaskName /xml $taskFile /f | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw 'A háttérprogram ütemezése nem sikerült.'
    }

    Remove-Item -Path $taskFile
    schtasks /run /tn $TaskName | Out-Null
}

function Add-LocalPort {
    $rawProtocol = 1
    $portClass = [wmiclass]'Win32_TCPIPPrinterPort'
    $portClass.PSBase.Scope.Options.EnablePrivileges = $true

    $port = $portClass.CreateInstance()
    $port.Name = $PortName
    $port.HostAddress = '127.0.0.1'
    $port.PortNumber = $PortNumber
    $port.Protocol = $rawProtocol
    $port.SNMPEnabled = $false
    $port.Put() | Out-Null
}

# rundll32 never reports errors, so the last step looks for the printer itself.
function Add-EpsonPrinter {
    Add-LocalPort
    rundll32 printui.dll,PrintUIEntry /if /b $PrinterName /f "$env:windir\inf\ntprint.inf" `
        /r $PortName /m $DriverName /q | Out-Null

    if (-not (Get-WmiObject -Class Win32_Printer -Filter "Name='$PrinterName'")) {
        throw 'A nyomtatót nem sikerült hozzáadni.'
    }
}

function Add-MaintenanceShortcut {
    $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($ShortcutPath)
    $shortcut.TargetPath = "$ProgramFolder\epson480w.exe"
    $shortcut.Save()
}

Assert-SupportedSystem

Write-Host 'Korábbi változat eltávolítása...'
& "$PackageFolder\eltavolitas-win7.ps1"

Write-Host 'Fájlok másolása...'
Copy-ProgramFile

Write-Host 'A Microsoft Visual C++ futtatókörnyezet telepítése (több perc is lehet)...'
$runtimeExitCode = Install-VisualCppRuntime

Write-Host 'Próbaoldal átalakítása...'
Test-Conversion -RuntimeExitCode $runtimeExitCode

Write-Host 'Háttérprogram beállítása...'
Register-PrintService

Write-Host 'Nyomtató hozzáadása...'
Add-EpsonPrinter
Add-MaintenanceShortcut

Write-Host "`nKész. A nyomtató neve: $PrinterName" -ForegroundColor Green
Write-Host 'Tintaszint, fejtisztítás, patroncsere: Start menü > Epson 480 karbantartás'
