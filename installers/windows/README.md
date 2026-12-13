# Salvium GUI Wallet Windows Installer

This directory contains the Inno Setup files for the Salvium GUI Wallet.

1. Build the Windows release and place its packaged contents in `installers\windows\bin`.
2. Install [Inno Setup](https://jrsoftware.org/isdl.php).
3. Open `Monero.iss` and compile it.

The script reads the GUI version from `bin\salvium-wallet-gui.exe` and produces the installer in the `Output` directory.
