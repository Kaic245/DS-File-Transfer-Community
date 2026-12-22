# Release acceptance checklist

## Automated checks

- GitHub Actions builds the NDS and checks embedded web assets and JavaScript.
- Host tests cover path validation, directory creation, checksum verification, replacement, cancellation and partial cleanup.

## Physical DS Lite / R4 tests

- [ ] Boot the NDS and check both screens, buttons and touch selection.
- [ ] Switch English / Brazilian Portuguese on the DS and in the browser.
- [ ] Scan an open hotspot, connect, scan the QR and open the page.
- [ ] Stop and restart the server, change networks and verify the displayed URL.
- [ ] Navigate folders on both devices, set the default folder and create a folder from the browser.
- [ ] Upload several files, including an empty file and a large file. Compare hashes on a computer.
- [ ] Replace an existing file, then repeat with a deliberately incorrect checksum and confirm the original remains.
- [ ] Cancel mid-transfer, inspect the card and test cleanup of an abandoned .part.
- [ ] Test insufficient space, a removed card and a network interruption using disposable test files.
- [ ] Check the report-copy button and browser behavior on Android and iOS.
- [ ] Check recovery after power loss during replacement. Preserve any .bak until the destination is verified.

Hardware checks remain open until performed on the console. Avoid testing power loss or a full card with valuable data.
