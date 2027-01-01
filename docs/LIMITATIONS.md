# Recovery limits and data safety

[Polski](LIMITATIONS.pl.md) · [Windows guide](WINDOWS.md)

**0.3.0-preview** reads NTFS metadata and copies recoverable content to a separate destination. It leaves the source filesystem unchanged. Windows and other processes can still write to a mounted volume during a scan.

## Before you start

- Use a static disk image where possible. If the device repeatedly disconnects or reports read errors and the files are irreplaceable, stop repeated scans and seek professional recovery assistance.
- Choose a destination on a different physical disk. The application rejects local destinations when it detects a shared disk or cannot verify disk identity. RAID, virtual disks and network shares can conceal shared storage. Check the underlying storage yourself before confirming an SMB destination.
- Use a trusted environment. Avoid changing drive mappings, mount points or folder links while the operation is running. Keep reports and files in a folder with restricted access.

## What results mean

| Result | Interpretation |
|---|---|
| Candidate | The application can interpret the data map. The original contents may already be damaged. |
| Candidate (damaged) | A sector outside the used part of the MFT record failed validation. All sectors containing active attributes passed the checks. |
| Orphan | The parent path could not be verified. Select the file explicitly. Supported files go to `Orphans`. |
| Damaged or unreadable | Some records have no reliable name or data map. A suggested path can help you search, but the application will never use it to choose a write location. |
| `verified-readback` | SHA-256 confirms that the saved bytes match the bytes read during recovery. It cannot establish the original file's historical integrity. |
| `backup-same-size` | The backup has a file of the same size. Use **Compare with backup** with SHA-256 enabled to check its contents. |

## Unsupported cases

- General recovery of deleted files, BitLocker or EFS decryption, compressed NTFS data, alternate data streams and files that require unsupported extension records or `ATTRIBUTE_LIST`.
- Automatic partition discovery, full directory index or allocation checks, RAID reconstruction and filesystem repair. An incorrect partition offset or unreadable MFT mapping may prevent a scan.
- Exact restoration of permissions, owners, timestamps and hard links. The application recovers the primary file content under one path.
- Resuming an interrupted job after the program closes. A `.partial` file is unfinished. A `.incomplete.raw` image contains zero-filled gaps. Keep its `ranges.jsonl` report.

The Windows interface, installer and physical-device recovery in this preview have not been fully validated. Start with the [sample image](../tests/FIXTURE.md) and check the files before relying on them.
