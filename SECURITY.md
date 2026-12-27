# Security

Please report a problem through "Report a vulnerability" in the Security tab of this repository, not in a public issue.

- The library opens no files and no network, and uses no heap. Settings and samples are checked before they are used.
- The demo page runs in the browser, loads only its own files and sends nothing.
- `tools/data.py` is the only part that uses the network. It loads from a fixed address and checks the SHA-256.
- CodeQL, dependency updates and secret scanning are active. Packages are pinned with checksums, actions with their commit.
- Do not put recordings of real patients into issues, pull requests or this repository.

This is no medical device.
