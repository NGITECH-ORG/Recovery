# NGITECH Recovery

[English](README.md) · [Instrukcja Windows](docs/WINDOWS.pl.md) · [Ograniczenia](docs/LIMITATIONS.pl.md) · [Nowości](RELEASE-NOTES.md)

NGITECH Recovery to bezpłatny program dla Windows x64 do wyszukiwania plików na woluminach NTFS, odzyskiwania wybranych katalogów i porównywania kopii zapasowych. Odczytuje bezpośrednio główną tabelę plików NTFS (MFT), dzięki czemu może odnaleźć pliki niewidoczne w uszkodzonym indeksie katalogu. Interfejs graficzny i pomoc wiersza poleceń są dostępne po polsku i angielsku.

**0.3.0-preview** to wersja testowa. Jeśli to możliwe, pracuj na kopii lub obrazie dysku. Program, odzyskane pliki i raporty umieść na sprawnym nośniku fizycznie niezależnym od uszkodzonego dysku.

## Pierwsze uruchomienie

- **Kod źródłowy** — archiwum `NGITECH-Recovery-0.3.0-preview-build.zip` zawiera projekt C++. Instrukcję kompilacji programu i opcjonalnego instalatora znajdziesz w pliku `docs/BUILD.pl.md` w tym archiwum.
- **Aplikacja Windows** — uruchom instalator albo rozpakuj wersję portable i otwórz `NGITECH-Recovery.exe`. Oba warianty opisuje [instrukcja Windows](docs/WINDOWS.pl.md).

## Wyszukiwanie i odzyskiwanie plików

1. Wybierz **Analiza NTFS / MFT**, wskaż wolumin lub obraz RAW i wybierz osobny nośnik na raporty.
2. Kliknij **Uruchom**. Analiza tworzy katalog rekordów bez kopiowania zawartości plików.
3. Wpisz nazwę lub fragment ścieżki. Filtr **Wszystkie (także uszkodzone)** pokazuje również rekordy uszkodzone, osierocone i nieobsługiwane. Oznaczenie **[HIPOTEZA]** wskazuje niepotwierdzoną ścieżkę.
4. Zaznacz pliki lub katalog i kliknij **Odzyskaj zaznaczone**. Program zapisze odzyskane pliki w nowym katalogu sesji i wymieni pominięte pozycje w raporcie.

Program pozwala też porównywać foldery według rozmiaru lub SHA-256, odzyskiwać braki w kopii, kopiować dostępne pliki i tworzyć obrazy RAW. Źródło otwiera tylko do odczytu. Skuteczność odzysku zależy od stanu metadanych i możliwości odczytu bloków danych.

[Próba na obrazie testowym](tests/FIXTURE.md#próba-na-obrazie-testowym) · [Bezpieczeństwo i prywatność](SECURITY.md) · [Zależności](THIRD_PARTY_NOTICES.md)

NGITECH Sp. z o.o. · [ngitech.org](https://ngitech.org/)
