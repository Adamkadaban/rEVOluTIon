# rEVOluTIon

<img src="./web/images/rEVOluTIon.gif" width="480" alt="The rEVOluTIon logo on a glowing red and amber segmented LED display. Punched tape scrolls behind EVO and TI, showing the ARM Thumb instructions 2041, 2152, and 224D. A decimal point blinks 'ARM' in Morse code.">

rEVOluTIon is a jailbreak and native app launcher for the TI-84 Evo. It installs EVOKER, a custom home-screen tile with ten bundled apps and an SDK for building your own.

Supported firmware: OS 7.0.0.3996. OS 7.1 is not supported yet.

## Install

1. Download the [project ZIP](https://github.com/Adamkadaban/rEVOluTIon/archive/refs/heads/main.zip) and extract it. If you have git installed, clone the repository instead:
```bash
git clone https://github.com/Adamkadaban/rEVOluTIon.git
```
2. Connect the TI-84 Evo with a USB-C data cable and wake it on the home grid.
3. Install Python 3 and run the installer from the project folder:
   - Linux / macOS: `python3 installer/install.py`
   - Windows: `py installer\install.py`
4. Follow the prompts.

The installer checks your firmware, asks you to accept the risk, lets you choose apps, installs EVOKER, and automatically saves a boot snapshot. It downloads its USB client from a pinned commit of Evo-Programming/evo_usb_py, and fetches pyserial from a pinned commit on Windows.

Back up anything important first. rEVOluTIon uses an exploit to load code into RAM and is not affiliated with Texas Instruments. Use at your own risk.

After installation, open EVOKER from the HELP page of the home grid.

## Recovery

If the calculator gets stuck, turn it off, hold ALPHA + E + ENTER, and press ON while holding all three. In the Engineering menu, choose Reset, then Erase Scratch only. Do not choose Erase OS and Apps or Reset Archive.

## License

rEVOluTIon is released under the GNU GPL v3. See [LICENSE](LICENSE). Third-party credits and licenses are in `THIRD_PARTY_NOTICES.md`.
