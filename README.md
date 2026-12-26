# Epson Stylus COLOR 480SXU on 64-bit Windows

Makes the Epson Stylus COLOR 480SXU (USB) work on 64-bit Windows 7 SP1, 10 and 11.
The installer and the maintenance menu come in English and Hungarian.

## Install

1. Download `Epson480-English.zip`, or `Epson480.zip` for Hungarian, from the latest release and extract it completely.
2. Connect the printer and turn it on.
3. Double-click `Install.cmd` (Hungarian: `Telepites.cmd`) and allow administrator access.

The program is not signed, so Windows may warn about it: choose **More info > Run anyway**.
To uninstall, double-click `Uninstall.cmd` (Hungarian: `Eltavolitas.cmd`).

## How it works

Windows prints with its own PostScript driver to a port on the same PC. `epson480.exe` listens there as a
background task, turns the pages into printer data with Ghostscript and Gutenprint, and sends them over USB.
The window in the Start menu, "Epson 480 maintenance" ("Epson 480 karbantartás"), shows the ink levels, prints a
nozzle check, cleans the heads, guides a cartridge exchange and sets the print quality.

## Test status

Tested with a simulated USB printer on Windows 11 (ARM) and Windows Server 2008 R2 SP1, which shares its core with
Windows 7 SP1. Those runs used the Hungarian v1.0.0; the English version is generated from the same code and differs only
in its text. Not yet tested with a real printer, on Windows 10, or on a physical PC.

## Build

`./build.sh` creates both packages. It needs Docker, curl and zip.

The source is in Hungarian. `english/translations.txt` holds the English text, and the build fails when a translation is
missing or unused.

## License

GPL-2.0-or-later. The release also contains Gutenprint (GPL-2.0-or-later), Ghostscript (AGPL-3.0) and the
Microsoft Visual C++ runtime. The cartridge exchange follows mtink by Jean-Jacques Sarton.
This is not an Epson product and comes without warranty.
