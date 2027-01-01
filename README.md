# NGITECH Recovery

[Polski](README.pl.md) · [Windows guide](docs/WINDOWS.md) · [Limitations](docs/LIMITATIONS.md) · [What's new](RELEASE-NOTES.md)

NGITECH Recovery is a free Windows x64 tool for finding files on NTFS volumes, recovering selected folders and comparing backups. It reads the NTFS Master File Table (MFT) directly, so it can find entries missing from a damaged directory listing. The graphical interface and command-line help are available in English and Polish.

**0.3.0-preview** is an experimental release. Work from a copy or disk image whenever possible. Keep the application, recovered files and reports on healthy storage separate from the affected physical disk.

## Getting started

- **Source code** — `NGITECH-Recovery-0.3.0-preview-build.zip` contains the C++ project. Follow `docs/BUILD.md` in that archive to build the Windows application and optional installer.
- **Windows application** — run the installer or unpack the portable ZIP and open `NGITECH-Recovery.exe`. The [Windows guide](docs/WINDOWS.md) covers both options.

## Find and recover files

1. Choose **NTFS / MFT scan**, select the source volume or RAW image and choose a separate destination for reports.
2. Select **Run**. Scanning creates a catalog without extracting files.
3. Enter a name or part of a path. **All (including damaged)** keeps damaged, orphaned and unsupported records visible. A suggested path is marked **[HYPOTHESIS]**.
4. Select files or a directory and choose **Recover selected**. The application writes recovered files into a new session folder and reports any skipped entries.

The application can also compare folders by size or SHA-256, recover files missing from a backup, copy accessible files and create a RAW image. It opens the source for reading only. Recovery depends on the available metadata and readable data blocks.

[Try the sample image](tests/FIXTURE.md) · [Security and privacy](SECURITY.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

NGITECH Sp. z o.o. · [ngitech.org](https://ngitech.org/)
