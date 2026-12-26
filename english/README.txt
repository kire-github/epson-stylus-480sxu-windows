EPSON STYLUS COLOR 480SXU - 64-BIT WINDOWS 7 (SP1), 10 AND 11

INSTALLING
1. Extract the whole ZIP file to a folder (do not start it from inside the ZIP).
2. Plug in the printer's USB cable and its power cord.
3. Double-click Install.cmd and allow administrator access.
   If Windows shows a warning ("Windows protected your PC"):
   More info > Run anyway. The program is not signed.
4. Print to "Epson Stylus COLOR 480SXU" from any program.

MAINTENANCE
The printer has no buttons, so these are available here:
Start menu > Epson 480 maintenance
  1  Status and ink levels
  2  Nozzle check
  3  Head cleaning
  4  Cartridge exchange (only start this with a new cartridge, and follow the steps)

IF IT DOES NOT PRINT
- With an empty or missing cartridge the printer does not print at all, not even
  with the other one. Option 1 of the maintenance menu shows the ink levels.
- Unplug the power cord, plug it back in after 10 seconds and wait half a
  minute. While it has no power, the job waits in the Windows print queue.
- Look at the log: C:\ProgramData\Epson480\log.txt
  "printer ready"    = the program sees the printer
  "sent to printer"  = the page went to the printer
- Pages wider than the printer can handle are shrunk to A4.

BETTER OR FASTER PRINTING
Windows 7: Task Scheduler > Epson480 > Properties > Actions > Edit,
  and add this to the end of the arguments: Quality=Photo   Then restart the PC.
Windows 10 and 11: in PowerShell as administrator (instead of Photo: Draft, Standard or High):
  $a = New-ScheduledTaskAction -Execute "$env:ProgramFiles\Epson480\epson480.exe" -Argument 'serve C:\ProgramData\Epson480\log.txt Quality=Photo'
  Set-ScheduledTask Epson480 -Action $a; Stop-ScheduledTask Epson480; Start-ScheduledTask Epson480

UNINSTALLING
Double-click Uninstall.cmd.

LICENSE
Not an Epson product, and without warranty. epson480 and Gutenprint 5.3.5 are
licensed under GPL-2.0-or-later (gimp-print.sourceforge.io), Ghostscript 10.08.1
under AGPL-3.0 (ghostscript.com). The licenses and the source code of epson480
are in the "licenses" folder.
