# HTTP API

All routes are local to the DS on port 8080. POST requests require the header X-DSFT: 1. The server validates paths and names. Query values must be URL encoded.

- GET /api/status returns version, default destination and transfer state.
- GET /api/storage returns free and total bytes.
- GET /api/files?path=&offset=0 lists a page of entries. A next value of -1 marks the end.
- GET /api/exists?path=Games&name=test.nds checks for a conflict.
- POST /api/mkdir?path=Games&name=DS creates a directory.
- POST /api/cleanup?path=Games&name=test.nds.part removes a partial file.
- POST /api/upload?path=Games&name=test.nds&replace=0&crc=12345678 accepts a binary body with Content-Length and an eight-digit hexadecimal CRC32. A 201 response follows read-back verification and commit. Set replace to 1 only after user confirmation.
- GET /api/diag returns diagnostic measurements.

Files are uploaded sequentially. A .part file or a .bak backup can remain after an unexpected power loss. Inspect the destination before removing either.
