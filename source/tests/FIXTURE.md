# Sample image

[Polski](#próba-na-obrazie-testowym) · [Windows guide](../docs/WINDOWS.md)

After building the application, open `fixtures\synthetic-mft.raw` from the installed or portable application folder in NGITECH Recovery. This small, artificial image is designed for the NTFS parser. Do not mount it or write it onto a physical device.

1. Choose **NTFS / MFT scan**, offset `0`, and an existing destination folder on a different physical disk.
2. Run the scan and search for `Sample-Files` with **All (including damaged)** selected. Expect six records, including one deliberately damaged record.
3. Select only directory `16:2` and click **Recover selected**. The session folder should contain two files under `data\Sample-Files`. The unsupported file is skipped.
4. To test **Recover missing files**, make a separate backup folder containing only the recovered `test.txt`. Select the same directory and that backup folder. The next session should contain only `sparse.bin`.

| MFT | Expected result |
|---|---|
| `16:2` | Directory `Sample-Files` |
| `17:3` | `test.txt` contains exactly five bytes, `Hello`, without a newline |
| `18:4` | `sparse.bin` contains 4,096 bytes of A, 4,096 zero bytes and 808 bytes of B |
| `19:5` | Orphan `wrong-parent.txt`. Select separately to recover under `Orphans` |
| `20:6` | Damaged record with an unverified path. Extraction is blocked |
| `21:7` | Unsupported `complex.txt` |

## Próba na obrazie testowym

[Instrukcja Windows](../docs/WINDOWS.pl.md)

Po kompilacji otwórz w NGITECH Recovery plik `fixtures\synthetic-mft.raw` z katalogu programu zainstalowanego lub wersji portable. Ten niewielki obraz zawiera sztuczne rekordy przygotowane dla analizatora NTFS. Nie montuj go i nie zapisuj na urządzeniu blokowym.

1. Wybierz **Analiza NTFS / MFT**, offset `0` i istniejący katalog docelowy na innym dysku fizycznym.
2. Uruchom analizę i wyszukaj `Sample-Files` z filtrem **Wszystkie (także uszkodzone)**. Oczekiwany wynik to sześć rekordów, w tym jeden celowo uszkodzony.
3. Zaznacz tylko katalog `16:2` i kliknij **Odzyskaj zaznaczone**. W katalogu sesji pod ścieżką `data\Sample-Files` powinny znaleźć się dwa pliki. Program pominie nieobsługiwany plik.
4. Aby sprawdzić funkcję **Odzyskaj braki z kopii**, przygotuj osobny folder z samym odzyskanym plikiem `test.txt`. Wskaż ten folder jako kopię i zaznacz ten sam katalog MFT. W kolejnej sesji powinien zostać odzyskany tylko `sparse.bin`.

| MFT | Oczekiwany wynik |
|---|---|
| `16:2` | Katalog `Sample-Files` |
| `17:3` | `test.txt` zawiera dokładnie pięć bajtów, tekst `Hello` bez znaku końca wiersza |
| `18:4` | `sparse.bin` zawiera 4096 bajtów A, 4096 bajtów zerowych i 808 bajtów B |
| `19:5` | Osierocony `wrong-parent.txt`. Po osobnym zaznaczeniu trafia do `Orphans` |
| `20:6` | Uszkodzony rekord z hipotetyczną ścieżką. Odzysk zablokowany |
| `21:7` | Nieobsługiwany `complex.txt` |
