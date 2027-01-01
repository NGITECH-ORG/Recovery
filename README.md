# NGITECH Recovery

[Polski](README.pl.md) · [Windows guide](docs/WINDOWS.md) · [Limitations & safety](docs/LIMITATIONS.md) · [Release notes](RELEASE-NOTES.md)

NGITECH Recovery is a Windows x64 utility for inspecting NTFS metadata, recovering supported file content, copying files and checking backups. It provides a native graphical interface in **English and Polish**, a command-line interface, a graphical installer and a portable distribution.

**0.3.0-preview — experimental software.** The application opens the recovery source for read access only; it is not an NTFS repair tool or a substitute for a verified backup. Work with a separate, static image or test copy of the affected volume whenever possible. Do not install the application or write recovered data to the affected physical disk.

## Download and install

Use the repository's **Releases** page once a publisher-reviewed release is available.

- **Windows x64 installer** (.exe): graphical setup and uninstall with English and Polish setup screens.
- **Windows x64 portable archive** (.zip): unpack on a healthy disk and launch NGITECH-Recovery.exe. The archive contains GUI, CLI, documentation and a synthetic test image.

Check the published SHA-256 checksums before running a download. These preview builds are not represented as digitally signed binaries. A checksum is not a digital signature; check the origin as well. Never disable Windows security to run an untrusted executable. See the [Windows guide](docs/WINDOWS.md) for detailed installation and test steps.

## Capabilities

- **NTFS/MFT inspection:** scan a volume or raw NTFS image; read boot metadata, validate update-sequence fixups and the MFT mapping; reconstruct paths from FILE_NAME records. Search by names, paths, MFT identifiers and unverified path hints. Unsupported and damaged records remain visible.
- **Recovery:** select one or several files/folders; traverse verified directory trees without duplicates and revalidate record identity and mappings before extracting supported resident/non-resident data, including sparse data. Partial MFT fixup is accepted only when active metadata can be validated.
- **Recover missing files:** select one MFT directory and a corresponding folder in a backup to recover entries that are missing or have a different size/type; this is not a content integrity comparison.
- **Copy files** to a new session directory and optionally verify data with SHA-256 readback.
- **Compare two file trees** by relative path, type/size or SHA-256; report differences without deleting data.
- **Create a raw image** with explicit error-range reporting and zero-filled gaps marked as incomplete.
- **Native GUI:** language selection, source and destination pickers, filtered MFT results, multiple selection, retry of actual failures from the most recent recovery in the current window, progress, pause/resume and cancellation.

Not supported: general deleted-file recovery, EFS/BitLocker decryption, NTFS compression, full ATTRIBUTE_LIST/extension handling, ADS, automatic partition discovery, full index and allocation consistency checking, in-place repair, or a full system backup. The application cannot guarantee that a recovered file represents its correct historical content.

## Safe first run

1. On a healthy Windows x64 test machine, open the bundled synthetic image or another expendable NTFS image. Do not mount the synthetic fixture.
2. Select a destination on a different physical disk. The Windows application checks local disk identities, plus explicit operator confirmation for SMB where physical independence cannot be established.
3. Choose NTFS/MFT analysis, use byte offset zero for a volume image, and start the analysis.
4. Search the synthetic fixture for **07-BUDOWA**; select one directory, file, or several visible results and choose the recovery action. Leave SHA-256 verification enabled.
5. Inspect the new session folder and CSV/JSONL reports. Review skipped/damaged/unsupported entries, and verify recovered content against an independent known-good copy or manifest.

See [limitations and acceptance tests](docs/LIMITATIONS.md) and [test history](docs/TEST_RESULTS.md) before considering any real recovery. A successful synthetic test does not validate production storage safety.

## About NGITECH

Developed by NGITECH Sp. z o.o. · [GitHub organization](https://github.com/NGITECH-ORG) · [Security reporting](SECURITY.md)

The application is intended to be available as a **free download**. The project source code remains private; this is not an open-source release or a grant of rights to access, modify or redistribute its source code.
