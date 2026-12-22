# DS File Transfer

Transfer files from a phone or computer to a Nintendo DS Lite flashcart microSD over local Wi-Fi. The DS hosts the web interface. No internet connection or companion app is required.

## Public beta

This is an early public test release. The previous transfer engine was tested on a DS Lite with an R4 SDHC 2024. The new graphical dashboard and verified replacement workflow passed automated build and host tests and still need physical hardware validation. Other flashcarts and consoles are unverified.

## Screenshots

### Nintendo DS Lite

![DS Lite showing the transfer dashboard and QR code](docs/images/ds-lite.jpg)

### Mobile web interface

![Mobile browser showing the destination and file picker](docs/images/mobile-web.jpg)

## Install and connect

1. Download ds-file-transfer.nds from the [releases page](https://github.com/Kaic245/DS-File-Transfer-Community/releases).
2. Copy it to your flashcart microSD, such as its Games folder, and launch it from the flashcart menu.
3. Create a temporary, isolated, open 2.4 GHz hotspot compatible with original DS Wi-Fi. Select the open network on the DS and press A.
4. Scan the QR code or enter the displayed address in your browser. Both devices must be on the same network.
5. Choose a folder and files, then start the queue. Wait for the DS to verify each file before treating it as saved.

English is the default. Select Português in the browser or use X or the bottom language bar on the DS to switch to Brazilian Portuguese. Use the D-pad and A to select, B to go back or change network tabs, L/R to page through folders, and R on the dashboard to return to network selection. Touch selection is supported.

## File safety

Uploads use a .part file. The DS reads it back and checks its size and CRC32 before committing it. Replacement preserves the previous file as .bak during the rename. After a power loss, inspect .part and .bak files before deleting them. The web interface can restore a backup when the original name is absent. CRC32 detects accidental corruption and does not authenticate files. Back up important files and saves.

FAT limits individual files to 4 GiB minus 1 byte. This beta limits uploaded file names to 95 UTF-8 bytes and folder names to 100 bytes. Transfers are sequential.

## Network security

HTTP is unencrypted and there is no user authentication. Anyone on the same network may access the server. Use only a trusted, isolated hotspot, do not forward port 8080 to the internet, and stop the server and hotspot when finished. Browser write requests require a custom header to reduce cross-site form attacks. Do not distribute copyrighted files without permission.

## Development

Built with devkitPro, devkitARM, libnds, dswifi and libfat/DLDI. GitHub Actions compiles the NDS and runs host filesystem tests, JavaScript syntax checks, embedded asset checks and a basic secret-pattern scan.

After editing web/, run:

    python3 tools/embed_web.py

With devkitPro configured, run make. The output is ds-file-transfer.nds. Web resources are embedded in the executable. See docs/RELEASE_TESTS.md for hardware acceptance tests and docs/HTTP_API.md for the API.

## Licensing

The project is MIT licensed. See LICENSE and THIRD_PARTY_NOTICES.md for upstream notices. Nintendo and Nintendo DS are trademarks of their respective owners. This independent homebrew is not affiliated with or endorsed by Nintendo.
