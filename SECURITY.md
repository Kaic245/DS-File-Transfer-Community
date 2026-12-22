# Security

The DS server uses unencrypted HTTP and has no user authentication. Run it only on an isolated, trusted local network. Do not forward port 8080 to the internet. Back up important files before testing this beta.

Report vulnerabilities privately using the repository Security tab and its Report a vulnerability option. Avoid posting exploit details or personal information in public issues.

The project verifies uploaded files with CRC32 after reading them back. CRC32 is not a cryptographic authentication mechanism. Existing files require confirmation before replacement.
