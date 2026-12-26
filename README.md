# Epson Stylus COLOR 480SXU on 64-bit Windows

Makes the Epson Stylus COLOR 480SXU (USB) work on 64-bit Windows 7 SP1, 10 and 11.
The installer and the maintenance window come in English and Hungarian.

## Install

1. Download `Epson480-English.zip`, or `Epson480.zip` for Hungarian, from the latest release and extract it completely.
2. Connect the USB cable and the power cord of the printer.
3. Double-click `Install.cmd` (Hungarian: `Telepites.cmd`) and allow administrator access.

The program is not signed, so Windows may warn about it: choose **More info > Run anyway**.
To uninstall, double-click `Uninstall.cmd` (Hungarian: `Eltavolitas.cmd`).

## How it works

Windows prints with its own PostScript driver to a port on the same PC. `epson480.exe` listens there as a
background task, turns the pages into printer data with Ghostscript and Gutenprint, and sends them over USB.
The window in the Start menu, "Epson 480 maintenance" ("Epson 480 karbantartás"), shows the ink levels, prints a
nozzle check, cleans the heads, guides a cartridge exchange and sets the print quality.

## Test status

With a real 480SXU on Windows 11 (x64), v1.2 reads the ink levels, prints the nozzle check, cleans the heads, guides a
cartridge exchange and prints the Windows test page, in colour. Not yet confirmed on the real printer: cancelling a
cartridge exchange.

With a simulated USB printer on Windows 11 (ARM), all of that works, as do the four print qualities, both languages,
installing over an older version and uninstalling. The simulated printer is `test/fake_printer.py`.

v1.2 has not been tested on Windows 7. v1.0.0 was, on Windows Server 2008 R2 SP1, which shares its core with it.

## Build

`./build.sh` creates both packages. It needs Docker, curl and zip.

The source is in Hungarian. `english/translations.txt` holds the English text, and the build fails when a translation is
missing or unused.

## License

GPL-2.0-or-later. The release also contains Gutenprint (GPL-2.0-or-later), Ghostscript (AGPL-3.0) and the
Microsoft Visual C++ runtime. The cartridge exchange follows mtink by Jean-Jacques Sarton
and the order of commands in Epson's own utility.
This is not an Epson product and comes without warranty.
