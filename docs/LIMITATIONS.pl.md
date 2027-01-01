# Ograniczenia odzysku i bezpieczeństwo danych

[English](LIMITATIONS.md) · [Instrukcja Windows](WINDOWS.pl.md)

**0.3.0-preview** odczytuje metadane NTFS i zapisuje odzyskaną zawartość w osobnym miejscu. Program nie zmienia źródłowego systemu plików. Podczas skanowania aktywnego woluminu Windows i inne procesy mogą nadal zapisywać na nim dane.

## Przed rozpoczęciem

- Jeśli to możliwe, użyj statycznego obrazu dysku. Gdy urządzenie regularnie traci połączenie lub zgłasza błędy odczytu, a dane są niezastąpione, przerwij kolejne próby skanowania i skorzystaj z pomocy specjalistów.
- Wybierz cel na innym dysku fizycznym. Aplikacja blokuje zapis lokalny, jeśli wykryje wspólny dysk lub nie może ustalić tożsamości nośników. Macierze RAID, dyski wirtualne i udziały sieciowe mogą korzystać ze wspólnej przestrzeni dyskowej. Przed potwierdzeniem celu SMB sprawdź, gdzie fizycznie leżą dane.
- Pracuj w zaufanym środowisku. Podczas operacji nie zmieniaj mapowania dysków, punktów montowania ani dowiązań do folderów. Ogranicz dostęp do raportów i odzyskanych plików.

## Jak odczytać wyniki

| Wynik | Znaczenie |
|---|---|
| Kandydat | Program potrafi odczytać mapę danych. Zawartość pliku mogła ulec uszkodzeniu już wcześniej. |
| Kandydat (uszk.) | Błąd dotyczy sektora poza używaną częścią rekordu MFT. Wszystkie sektory z aktywnymi atrybutami przeszły weryfikację. |
| Osierocony | Nie udało się potwierdzić ścieżki nadrzędnej. Zaznacz plik osobno. Jeśli odzysk się powiedzie, plik trafi do katalogu `Orphans`. |
| Uszkodzony lub nieczytelny | W rekordzie może brakować wiarygodnej nazwy lub mapy danych. Hipotetyczna ścieżka pomaga w wyszukiwaniu. Program nie użyje jej do wyznaczenia miejsca zapisu. |
| `verified-readback` | SHA-256 potwierdza zgodność zapisanych bajtów z odczytem podczas odzysku. Nie pozwala określić, czy oryginalny plik był sprawny. |
| `backup-same-size` | W kopii znajduje się plik o tym samym rozmiarze. Aby sprawdzić zawartość, użyj trybu **Porównaj z kopią** z włączoną weryfikacją SHA-256. |

## Czego program nie obsługuje

- Ogólnego odzysku skasowanych plików, odszyfrowywania BitLocker i EFS, kompresji NTFS, alternatywnych strumieni danych oraz plików wymagających nieobsługiwanych rekordów rozszerzeń lub `ATTRIBUTE_LIST`.
- Automatycznego wykrywania partycji, pełnej kontroli indeksów i alokacji, rekonstrukcji RAID ani naprawy systemu plików. Błędny offset partycji lub nieczytelna mapa MFT mogą uniemożliwić skanowanie.
- Wiernego odtworzenia uprawnień, właścicieli, znaczników czasu i dowiązań twardych. Program zapisuje główną zawartość pliku pod jedną ścieżką.
- Wznowienia zadania po zamknięciu programu. Plik `.partial` jest nieukończony. Obraz `.incomplete.raw` zawiera luki wypełnione zerami. Zachowaj jego raport `ranges.jsonl`.

Interfejs Windows, instalator i odzysk z urządzeń fizycznych w tej wersji nie przeszły pełnej weryfikacji. Zacznij od [próby na obrazie testowym](../tests/FIXTURE.md#próba-na-obrazie-testowym) i sprawdź uzyskane pliki.
