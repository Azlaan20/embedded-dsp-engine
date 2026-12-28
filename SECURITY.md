# Security

Please report a problem through "Report a vulnerability" in the Security tab of this repository, not in a public issue.

- The library opens no files and no network, and uses no heap. Settings and samples are checked before they are used.
- The demo page runs in the browser, loads only its own files and sends nothing.
- `tools/data.py` is the only part that uses the network. It loads from a fixed address and checks the SHA-256.
- CodeQL, dependency updates and secret scanning are active. Packages are pinned with checksums, actions with their commit.
- **Known exception:** CVE-2026-137940, a crash in the module ImageMath of Pillow 13.0.0. The fix is merged and planned for Pillow 13.1.0 (2 January 2027), which was not released on 28 December 2026. Pillow comes with matplotlib, which only the figure script on a developer's computer uses. That script opens no foreign images. CI audits the packages, ignores only this number and fails if a Python file here mentions the module.
- Do not put recordings of real patients into issues, pull requests or this repository.

This is no medical device.
