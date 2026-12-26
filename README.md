# Epson Stylus COLOR 480SXU on 64-bit Windows

Makes the Epson Stylus COLOR 480SXU (USB) work on 64-bit Windows 7 SP1, 10 and 11.
The installer and the maintenance menu are in Hungarian.

## Install

1. Download `Epson480.zip` from the latest release and extract it completely.
2. Connect the printer and turn it on.
3. Double-click `Telepites.cmd` and allow administrator access.

The program is not signed, so Windows may warn about it: choose **More info > Run anyway**.
To uninstall, double-click `Eltavolitas.cmd`.

## How it works

Windows prints with its own PostScript driver to a port on the same PC. `epson480.exe` listens there as a
background task, turns the pages into printer data with Ghostscript and Gutenprint, and sends them over USB.
The Start menu entry "Epson 480 karbantartás" shows the ink levels, prints a nozzle check, cleans the heads and
guides a cartridge exchange.

## Test status

Tested with a simulated USB printer on Windows 11 (ARM) and Windows Server 2008 R2 SP1, which shares its core with
Windows 7 SP1. Not yet tested with a real printer, on Windows 10, or on a physical PC.

## Build

`./build.sh` creates `Epson480.zip`. It needs Docker, curl and zip.

## License

GPL-2.0-or-later. The release also contains Gutenprint (GPL-2.0-or-later), Ghostscript (AGPL-3.0) and the
Microsoft Visual C++ runtime. The cartridge exchange follows mtink by Jean-Jacques Sarton.
This is not an Epson product and comes without warranty.
