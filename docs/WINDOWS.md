# NGITECH Recovery for Windows x64

[Polski](WINDOWS.pl.md) · [Limitations and safety](LIMITATIONS.md)

**0.3.0-preview is experimental.** Use a copy or a static NTFS image whenever possible. Keep the application, reports and recovered files off the physical disk you want to recover. The application opens the source for reading only. Windows and other processes can still change a live volume.

## Start the application

- **Source archive.** Follow `docs/BUILD.md` in the source ZIP to compile the Windows application.
- **Portable application.** Extract the compiled ZIP on a healthy disk. Open `NGITECH-Recovery.exe`.
- **Installer.** Run the setup EXE, choose English or Polish and follow the wizard. It installs the application for your account under `%LOCALAPPDATA%\Programs\NGITECH Recovery`. Use the Start menu shortcut to launch it. You can uninstall it from **Settings → Apps**.

Use **Language** while no job is running to switch between English and Polish. The application remembers your choice. Windows controls the language of system dialogs. Some diagnostics remain in English.

## Try a recovery with the sample image

1. Click **RAW image…** and select `fixtures\synthetic-mft.raw` in the compiled application folder. Open it directly in NGITECH Recovery. Do not mount it in Windows.
2. Set **Destination** to an existing folder on a different physical disk. Leave **Offset [B]** at `0` and **Verify SHA-256** checked.
3. Choose **NTFS / MFT scan** and click **Run**. This creates a catalog and reports. File recovery starts only when you request it separately.
4. Type `Sample-Files` in **Search MFT**. With **All (including damaged)** selected, six records should appear. One damaged MFT record is intentional.
5. Select only the directory with **MFT:seq** `16:2` and click **Recover selected**. Confirm the source and destination.
6. Click **Report folder**. The session's `data\Sample-Files` folder should contain `test.txt` with the text `Hello` and `sparse.bin` with 9,000 bytes. The unsupported file is skipped.

## Choose a source and destination

| Input | Use |
|---|---|
| `F:` | Read a raw volume. Windows may require **Run as administrator**. |
| `F:\SampleData` | Copy or compare files visible to Windows. |
| `D:\Images\Sample.raw` | Scan a volume image at offset zero. For a whole-disk image, enter the NTFS partition's starting offset in bytes. |
| `\\.\PhysicalDrive2` | Read a physical device. Specify the NTFS partition offset manually. |
| `\\backup-server\Recovery\Sample` | Save to an existing SMB share after confirming it uses separate physical storage. |

Check the physical storage behind drive letters, virtual disks and network shares. A different drive letter can still refer to the same disk. For **Compare with backup**, place the reports on storage separate from both inputs. Mapped drives may be unavailable when running as administrator.

## Find and recover files

- **Search first, then filter.** Editing a query resets the filter to all records. Changing a query or filter clears the selection. To see damaged records with no readable name, clear the search and select **MFT scan errors**.
- **Select files or directories.** Use Ctrl or Shift for multiple rows. **Select visible** or Ctrl+A in the list selects every visible result. A selected directory includes its verified descendants, even when a filter hides them. Overlapping selections are processed once.
- **Check the status.** A candidate has a supported data map. Its content may still be damaged. A candidate marked as damaged may be recoverable if the affected part of the record contains no active metadata. The application skips records without a trustworthy data map.
- **Review unverified paths.** A path marked `[HYPOTHESIS]` is a search hint. Select an orphaned file explicitly to include it. If recoverable, it is saved under `Orphans`.
- **Recover missing files.** Select one MFT directory and set **Backup** to its corresponding backup folder. Click **Recover missing files**. Missing entries and size or type differences are written to a new session. Equal-size files are skipped without comparing contents. An inaccessible or ambiguous backup path is reported as `backup-unknown`.
- **Retry failed** repeats failed file operations from the latest completed recovery in this window. The separate MFT error count covers the entire volume.

**Copy visible files** copies accessible files to a new session. **Compare with backup** reports differences between folders. **Create sector image** reads the source sequentially and records failed ranges. Keep SHA-256 enabled to verify newly written data against the bytes read from the source. This check cannot establish whether the original file was already damaged.

## PowerShell

Open PowerShell in the compiled application folder. The following example uses the sample image. Replace `G:\Recovery` with an existing folder on a separate physical disk.

```powershell
.\ngi-recovery.exe --lang en --help
$image = (Resolve-Path -LiteralPath '.\fixtures\synthetic-mft.raw').Path
.\ngi-recovery.exe find --source $image --name 'Sample-Files'
.\ngi-recovery.exe recover --source $image --record 16 --sequence 2 --dest 'G:\Recovery'
```

The pair `16:2` applies only to the sample. For other sources, run `find` or `scan` first and use the actual record ID and sequence. For multiple records, replace `--record 16 --sequence 2` with a list such as `--refs '17:3,18:4'` for this sample.

Place `--lang pl` before the command for Polish messages. English is the default. Raw device access requires `--allow-live`. Only use `--remote-confirm` after verifying that the SMB destination is physically independent.

Exit code `0` means success, `2` an error, `3` completion with issues and `130` cancellation. Code `3` is expected for the sample image because it contains a damaged record.

## Read the results

Each write operation creates a new session folder. **Report folder** opens the latest one. Protect the reports because they can contain sensitive file and folder names.

| File | Contents |
|---|---|
| `catalog.csv` | MFT records, status and possible path hints |
| `mft-errors.csv` | Damaged, unreadable and partially validated records |
| `scan-summary.json` | Volume geometry and scan counts |
| `report.csv`, `report.jsonl` | File operation results, paths and checksums when available |
| `ranges.jsonl` | Image ranges with successful or failed reads |

**Pause** and **Resume** work within the current session. **Stop** waits for the current I/O call to return. After cancelling or closing the application, start a new session. Files ending in `.partial` are unfinished. An image ending in `.incomplete.raw` contains zero-filled gaps where reads failed.
