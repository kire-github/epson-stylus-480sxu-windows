<#
.SYNOPSIS
    Epson Stylus COLOR 480SXU telepítése 64 bites Windows 10 és 11 alá.
.DESCRIPTION
    Windows prints with its own PostScript driver to a local port. epson480.exe listens there as a
    background task, converts the pages and sends them to the printer.
    The port number is SERVICE_PORT in service.c. The task runs as Local Service, which is given by
    its SID because the account name differs per Windows language.
#>
$ErrorActionPreference = 'Stop'

$PrinterName = 'Epson Stylus COLOR 480SXU'
$ProgramFolder = "$env:ProgramFiles\Epson480"
$DataFolder = "$env:ProgramData\Epson480"
$ShortcutPath = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\Epson 480 karbantartás.lnk"
$TaskName = 'Epson480'
$PortName = 'EPSON480'
$PortNumber = 9148
$LocalServiceSid = 'S-1-5-19'
$UsersSid = 'S-1-5-32-545'
$QualityFile = "$DataFolder\quality.txt"

function Assert-SupportedSystem {
    $isWindows10 = [Environment]::OSVersion.Version.Major -ge 10
    if (-not ([Environment]::Is64BitOperatingSystem -and $isWindows10)) {
        throw '64 bites Windows 10 vagy 11 szükséges.'
    }
}

function Copy-ProgramFile {
    New-Item -ItemType Directory -Path $ProgramFolder, $DataFolder -Force | Out-Null
    Copy-Item -Path "$PSScriptRoot\program\*" -Destination $ProgramFolder -Recurse -Force
    Get-ChildItem -Path $ProgramFolder -Recurse -File | Unblock-File
    icacls $DataFolder /grant "*${LocalServiceSid}:(OI)(CI)M" | Out-Null

    New-Item -ItemType File -Path $QualityFile -Force | Out-Null
    icacls $QualityFile /grant "*${UsersSid}:M" | Out-Null
}

# Ghostscript needs this runtime, and a fresh Windows does not have it.
function Install-VisualCppRuntime {
    $success = 0
    $newerVersionPresent = 1638
    $restartRequired = 3010

    $installer = Start-Process -FilePath "$PSScriptRoot\vcredist_x64.exe" `
        -ArgumentList '/install /quiet /norestart' -Wait -PassThru
    if ($installer.ExitCode -notin $success, $newerVersionPresent, $restartRequired) {
        throw "A Visual C++ telepítése nem sikerült (hibakód: $($installer.ExitCode))."
    }
}

# Converts a small page, so that a broken installation shows up now and not with the first print.
function Test-Conversion {
    $testPage = "$DataFolder\proba.ps"
    $printerData = "$DataFolder\proba.prn"
    $postScript = '/Helvetica findfont 20 scalefont setfont 72 720 moveto (Epson 480) show showpage'

    Set-Content -Path $testPage -Value '%!PS', $postScript -Encoding ASCII
    $conversion = Start-Process -FilePath "$ProgramFolder\epson480.exe" `
        -ArgumentList "convert `"$testPage`" `"$printerData`"" -Wait -PassThru -WindowStyle Hidden
    Remove-Item -Path $testPage, $printerData
    if ($conversion.ExitCode -ne 0) {
        throw 'Az oldalátalakító nem működik ezen a gépen.'
    }
}

function Register-PrintService {
    $settings = @{
        AllowStartIfOnBatteries    = $true
        DontStopIfGoingOnBatteries = $true
        ExecutionTimeLimit         = [TimeSpan]::Zero
        RestartCount               = 99
        RestartInterval            = New-TimeSpan -Minutes 1
    }

    $task = @{
        TaskName  = $TaskName
        Action    = New-ScheduledTaskAction -Execute "$ProgramFolder\epson480.exe" `
            -Argument "serve `"$DataFolder\naplo.txt`""
        Principal = New-ScheduledTaskPrincipal -UserId $LocalServiceSid -LogonType ServiceAccount
        Settings  = New-ScheduledTaskSettingsSet @settings
        Trigger   = New-ScheduledTaskTrigger -AtStartup
    }

    Register-ScheduledTask @task -ErrorAction Stop | Out-Null
    Start-ScheduledTask -TaskName $TaskName -ErrorAction Stop
}

# Returns the first PostScript driver that this Windows brings along.
function Add-PostScriptDriver {
    foreach ($driverName in 'Microsoft PS Class Driver', 'MS Publisher Color Printer') {
        Add-PrinterDriver -Name $driverName -ErrorAction SilentlyContinue
        if (Get-PrinterDriver -Name $driverName -ErrorAction SilentlyContinue) {
            return $driverName
        }
    }

    throw 'A Windows PostScript-meghajtója nem található.'
}

# The printer commands ignore $ErrorActionPreference of a script, hence -ErrorAction on each of them.
function Add-EpsonPrinter {
    $driverName = Add-PostScriptDriver
    Add-PrinterPort -Name $PortName -PrinterHostAddress '127.0.0.1' -PortNumber $PortNumber -ErrorAction Stop
    Add-Printer -Name $PrinterName -DriverName $driverName -PortName $PortName -ErrorAction Stop
    Set-PrintConfiguration -PrinterName $PrinterName -PaperSize A4 -Color $true -ErrorAction Stop
}

function Add-MaintenanceShortcut {
    $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($ShortcutPath)
    $shortcut.TargetPath = "$ProgramFolder\epson480w.exe"
    $shortcut.Save()
}

Assert-SupportedSystem

Write-Host 'Korábbi változat eltávolítása...'
& "$PSScriptRoot\eltavolitas.ps1"

Write-Host 'Fájlok másolása...'
Copy-ProgramFile

Write-Host 'A Microsoft Visual C++ futtatókörnyezet telepítése...'
Install-VisualCppRuntime

Write-Host 'Próbaoldal átalakítása...'
Test-Conversion

Write-Host 'Háttérprogram beállítása...'
Register-PrintService

Write-Host 'Nyomtató hozzáadása...'
Add-EpsonPrinter
Add-MaintenanceShortcut

Write-Host "`nKész. A nyomtató neve: $PrinterName" -ForegroundColor Green
Write-Host 'Tintaszint, fejtisztítás, patroncsere: Start menü > Epson 480 karbantartás'
