# NGITECH Recovery

[English](README.md) · [Instrukcja Windows](docs/WINDOWS.pl.md) · [Ograniczenia i bezpieczeństwo](docs/LIMITATIONS.pl.md) · [Historia wydania](RELEASE-NOTES.md)

NGITECH Recovery to narzędzie Windows x64 do analizy metadanych NTFS, odzyskiwania obsługiwanej zawartości plików, kopiowania plików i weryfikacji kopii. Udostępnia natywny **polski i angielski interfejs graficzny**, interfejs wiersza poleceń, instalator graficzny oraz wersję portable.

**0.3.0-preview — oprogramowanie eksperymentalne.** Aplikacja otwiera źródło odzysku wyłącznie do odczytu; nie jest narzędziem naprawy NTFS ani zamiennikiem sprawdzonej kopii zapasowej. Jeżeli to możliwe, pracuj na oddzielnym, statycznym obrazie lub kopii testowej uszkodzonego woluminu. Nie instaluj aplikacji ani nie zapisuj odzyskanych danych na uszkodzonym dysku fizycznym.

## Pobieranie i instalacja

Skorzystaj z sekcji **Releases** repozytorium po udostępnieniu wydania zweryfikowanego przez wydawcę.

- **Instalator Windows x64** (.exe): graficzny kreator instalacji w języku polskim i angielskim, wraz z deinstalacją.
- **Archiwum portable Windows x64** (.zip): rozpakuj na sprawnym dysku i uruchom NGITECH-Recovery.exe. Archiwum zawiera GUI, CLI, dokumentację oraz syntetyczny obraz testowy.

Przed uruchomieniem sprawdź opublikowane sumy kontrolne SHA-256. Wersje preview nie są przedstawiane jako pliki podpisane cyfrowo. Suma kontrolna nie jest podpisem cyfrowym, dlatego sprawdź również pochodzenie pliku. Nie wyłączaj zabezpieczeń Windows. Szczegóły i kroki testowe znajdziesz w [instrukcji Windows](docs/WINDOWS.pl.md).

## Funkcje

- **Analiza NTFS/MFT:** odczyt woluminu lub surowego obrazu NTFS; sprawdzanie boot sector, fixup i mapowania MFT; rekonstrukcja ścieżek z rekordów FILE_NAME. Wyszukiwanie po nazwach, ścieżkach, identyfikatorach MFT i niepotwierdzonych hipotezach ścieżek. Uszkodzone i nieobsługiwane rekordy pozostają widoczne.
- **Odzysk:** wybór jednego lub wielu plików/katalogów, odczyt zweryfikowanych poddrzew bez duplikatów, ponowna walidacja tożsamości i mapowania danych przed odzyskiem obsługiwanych strumieni resident/non-resident, również sparse. Częściowo błędny fixup MFT jest dopuszczany, jeśli aktywne metadane przeszły walidację.
- **Odzysk brakujących plików:** wybór jednego katalogu MFT i odpowiadającego mu folderu w kopii. Odzysk wpisów brakujących lub różniących się rozmiarem/typem; nie jest to porównanie integralności treści.
- **Kopia plików** do nowego katalogu sesji z opcjonalną weryfikacją SHA-256 przez ponowny odczyt.
- **Porównanie drzew plików** według ścieżki względnej, typu, rozmiaru lub SHA-256; raport różnic bez usuwania danych.
- **Tworzenie obrazu RAW** z raportem błędnych zakresów i jawnym oznaczeniem luk wypełnionych zerami jako obrazu niekompletnego.
- **Natywny GUI:** wybór języka, źródła i celu, filtrowanie MFT, wielokrotny wybór, ponowienie rzeczywiście nieudanych operacji ostatniego odzysku w bieżącym oknie, postęp, pauza/wznowienie oraz anulowanie.

Nieobsługiwane: ogólny odzysk usuniętych plików, odszyfrowywanie EFS/BitLocker, kompresja NTFS, pełne ATTRIBUTE_LIST i rozszerzenia atrybutów, ADS, automatyczne wykrywanie partycji, pełny audyt indeksów i alokacji, naprawa w miejscu oraz pełna kopia systemowa. Aplikacja nie gwarantuje prawidłowej historycznej treści odzyskanego pliku.

## Bezpieczny pierwszy test

1. Na sprawnym, wydzielonym komputerze testowym Windows x64 wybierz dołączony syntetyczny obraz lub inny obraz NTFS przeznaczony do testów. Nie montuj syntetycznego obrazu.
2. Wybierz cel na innym fizycznym dysku. Aplikacja Windows sprawdza lokalne tożsamości dysków oraz wymaga jawnego potwierdzenia operatora dla SMB, gdzie fizycznej niezależności nie może ustalić samodzielnie.
3. Wybierz analizę NTFS/MFT, offset 0 dla obrazu woluminu i uruchom analizę.
4. Wyszukaj **07-BUDOWA** w obrazie syntetycznym. Wybierz katalog, plik lub wiele widocznych rekordów i uruchom odzysk. Pozostaw włączoną weryfikację SHA-256.
5. Sprawdź nowy katalog sesji oraz raporty CSV/JSONL. Przeanalizuj wpisy pominięte, uszkodzone i nieobsługiwane; zweryfikuj treść względem niezależnej prawidłowej kopii lub manifestu.

Przed rozważeniem odzysku rzeczywistych danych zapoznaj się z [ograniczeniami i testami odbiorczymi](docs/LIMITATIONS.pl.md) oraz [historią testów](docs/TEST_RESULTS.md). Poprawny test syntetyczny nie potwierdza bezpieczeństwa pracy z produkcyjnym nośnikiem.

## O NGITECH

Projekt NGITECH Sp. z o.o. · [Organizacja GitHub](https://github.com/NGITECH-ORG) · [Zgłaszanie problemów bezpieczeństwa](SECURITY.md)

Aplikacja ma być dostępna do **bezpłatnego pobrania**. Kod źródłowy projektu pozostaje prywatny; nie jest to wydanie open source ani udzielenie prawa dostępu do kodu źródłowego, modyfikacji lub redystrybucji kodu.
