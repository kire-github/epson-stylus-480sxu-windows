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

# Combines the PostScript driver files of Windows with the description in epson480.ppd. Windows' own class
# driver does not say that the printer has colour, and then Edge and other programs print everything in grey.
function Add-ColorDriver {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class Epson480Driver
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct DriverInfo
    {
        public uint Version;
        public string Name, Environment, DriverPath, DataFile, ConfigFile, HelpFile, OtherFiles, Monitor, DataType;
    }

    [DllImport("winspool.drv", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool AddPrinterDriverExW(string server, uint level, ref DriverInfo driver, uint flags);

    [DllImport("winspool.drv", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool GetPrinterDriverDirectoryW(string server, string environment, uint level,
                                                  System.Text.StringBuilder path, int size, out int needed);

    public static string GetFolder()
    {
        var path = new System.Text.StringBuilder(260);
        int needed;

        if (!GetPrinterDriverDirectoryW(null, null, 1, path, 2 * path.Capacity, out needed))
            throw new Win32Exception();

        return path + "\\";
    }

    public static void Add(string name)
    {
        const uint CopyAllFiles = 4;
        string folder = GetFolder();
        var driver = new DriverInfo {
            Version = 3, Name = name, DataType = "RAW",
            DriverPath = folder + "PSCRIPT5.DLL", ConfigFile = folder + "PS5UI.DLL",
            DataFile = folder + "epson480.ppd", HelpFile = folder + "PSCRIPT.HLP",
            OtherFiles = folder + "PSCRIPT.NTF\0" + folder + "PSCRPTFE.NTF\0\0"
        };

        if (!AddPrinterDriverExW(null, 3, ref driver, CopyAllFiles))
            throw new Win32Exception();
    }
}
'@

    $architecture = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64' }
    $driverStore = "$env:SystemRoot\System32\DriverStore\FileRepository\ntprint.inf_${architecture}_*"
    $source = (Get-ChildItem -Path $driverStore -Recurse -Filter PSCRIPT5.DLL | Select-Object -First 1).DirectoryName

    $folder = [Epson480Driver]::GetFolder()
    $files = 'PSCRIPT5.DLL', 'PS5UI.DLL', 'PSCRIPT.HLP', 'PSCRIPT.NTF', 'PSCRPTFE.NTF'

    foreach ($file in $files) {
        Copy-Item -Path "$source\$file" -Destination $folder -Force
    }

    Copy-Item -Path "$PSScriptRoot\epson480.ppd" -Destination $folder -Force
    [Epson480Driver]::Add($PrinterName)

    # Windows now has copies of its own.
    foreach ($file in $files + 'epson480.ppd') {
        Remove-Item -Path "$folder$file" -Force -ErrorAction SilentlyContinue
    }
}

# Returns the name of the best PostScript driver that this Windows accepts.
function Add-PostScriptDriver {
    try {
        Add-ColorDriver
        return $PrinterName
    } catch {
        Write-Warning "Egyes programok csak szürkében fognak nyomtatni ($_)."
    }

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
