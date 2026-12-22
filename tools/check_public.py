"""Check tracked source files for a small set of high-confidence secret patterns."""
import re
import subprocess
import sys
from pathlib import Path

patterns = {
    "private key": rb"-----BEGIN (?:[A-Z0-9 ]+ )?PRIVATE KEY-----",
    "GitHub token": rb"\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,})\b",
    "AWS access key": rb"\b(?:AKIA|ASIA)[A-Z0-9]{16}\b",
    "API token": rb"\bsk-(?:proj-)?[A-Za-z0-9_-]{32,}\b",
    "Windows user path": rb"(?i)[A-Z]:[\\/]+Users[\\/]+[^\\/\s]+",
}
paths = subprocess.check_output(["git", "ls-files", "-z"]).split(b"\0")
failed = False
for raw in paths:
    if not raw:
        continue
    path = Path(raw.decode("utf-8", "surrogateescape"))
    if not path.is_file():
        continue
    data = path.read_bytes()
    if b"\0" in data[:8192]:
        continue
    for label, pattern in patterns.items():
        if re.search(pattern, data):
            print(f"{path}: possible {label}")
            failed = True
if failed:
    sys.exit(1)
print("No high-confidence secret patterns found.")
