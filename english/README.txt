EPSON STYLUS COLOR 480SXU - 64-BIT WINDOWS 7 (SP1), 10 AND 11

INSTALLING
1. Extract the whole ZIP file to a folder (do not start it from inside the ZIP).
2. Plug in the printer's USB cable and its power cord.
3. Double-click Install.cmd and allow administrator access.
   If Windows shows a warning ("Windows protected your PC"):
   More info > Run anyway. The program is not signed.
4. Print to "Epson Stylus COLOR 480SXU" from any program.

THE EPSON 480 WINDOW
The printer has no buttons, so everything is in this window:
Start menu > Epson 480 maintenance
  - Whether the printer is ready, and how much ink is left
  - Print nozzle check: if the pattern has gaps, the window offers to clean the heads
  - Clean print heads: uses some ink
  - Replace cartridge: only with a new cartridge, the window shows the steps
  - Quality: from a fast draft to a slow photo, for every program

IF IT DOES NOT PRINT
- With an empty or missing cartridge the printer does not print at all, not even
  with the other one. The Epson 480 window shows the ink levels.
- Unplug the power cord, plug it back in after 10 seconds and wait half a
  minute. While it has no power, the job waits in the Windows print queue.
- Look at the log: C:\ProgramData\Epson480\log.txt
  "printer ready"    = the program sees the printer
  "sent to printer"  = the page went to the printer
- Pages wider than the printer can handle are shrunk to A4.

UNINSTALLING
Double-click Uninstall.cmd.

LICENSE
Not an Epson product, and without warranty. epson480 and Gutenprint 5.3.5 are
licensed under GPL-2.0-or-later (gimp-print.sourceforge.io), Ghostscript 10.08.1
under AGPL-3.0 (ghostscript.com). The licenses and the source code of epson480
are in the "licenses" folder.
