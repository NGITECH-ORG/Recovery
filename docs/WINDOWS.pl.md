# NGITECH Recovery dla Windows x64

[English](WINDOWS.md) · [Ograniczenia i bezpieczeństwo](LIMITATIONS.pl.md)

**0.3.0-preview to wersja testowa.** Jeśli to możliwe, pracuj na kopii lub statycznym obrazie NTFS. Program, raporty i odzyskane pliki przechowuj poza fizycznym dyskiem, z którego odzyskujesz dane. Aplikacja otwiera źródło tylko do odczytu. Windows i inne procesy mogą jednak zmieniać dane na aktywnym woluminie.

## Uruchomienie programu

- **Archiwum z kodem źródłowym.** Instrukcję kompilacji programu dla Windows znajdziesz w pliku `docs/BUILD.pl.md` wewnątrz ZIP-a ze źródłami.
- **Wersja portable.** Rozpakuj archiwum ze skompilowanym programem na sprawnym dysku i uruchom `NGITECH-Recovery.exe`.
- **Instalator.** Uruchom plik instalacyjny EXE, wybierz język polski lub angielski i przejdź przez kreator. Program zostanie zainstalowany dla Twojego konta w `%LOCALAPPDATA%\Programs\NGITECH Recovery`. Uruchomisz go z menu Start, a usuniesz w **Ustawieniach → Aplikacje**.

Gdy żadne zadanie nie jest aktywne, możesz zmienić **Język** w głównym oknie. Program zapamięta wybór. Język okien systemowych zależy od ustawień Windows. Niektóre komunikaty diagnostyczne pozostają po angielsku.

## Pierwszy odzysk na obrazie testowym

1. Kliknij **Obraz RAW…** i wskaż plik `fixtures\synthetic-mft.raw` z folderu skompilowanego programu. Otwórz go bezpośrednio w NGITECH Recovery. Nie montuj go w Windows.
2. W polu **Cel zapisu** wybierz istniejący folder na innym fizycznym dysku. Pozostaw **Offset [B]** równy `0` i zaznaczoną opcję **Weryfikuj SHA-256**.
3. Wybierz **Analiza NTFS / MFT** i kliknij **Uruchom**. Powstaną katalog rekordów i raporty. Odzysk plików uruchomisz osobno.
4. W polu **Szukaj MFT** wpisz `Sample-Files`. Przy filtrze **Wszystkie (także uszkodzone)** powinno pojawić się sześć rekordów. Jeden z nich został celowo uszkodzony.
5. Zaznacz tylko katalog o identyfikatorze **MFT:seq** `16:2`. Kliknij **Odzyskaj zaznaczone** i potwierdź źródło oraz cel zapisu.
6. Kliknij **Folder raportów**. W podkatalogu sesji `data\Sample-Files` powinny znaleźć się `test.txt` z tekstem `Hello` oraz `sparse.bin` o rozmiarze 9000 bajtów. Program pominie nieobsługiwany plik.

## Wybór źródła i celu

| Przykładowa ścieżka | Zastosowanie |
|---|---|
| `F:` | Bezpośredni odczyt woluminu. Windows może wymagać opcji **Uruchom jako administrator**. |
| `F:\SampleData` | Kopiowanie lub porównywanie plików widocznych w Windows. |
| `D:\Images\Sample.raw` | Analiza obrazu woluminu z offsetem zero. Dla obrazu całego dysku podaj początek partycji NTFS w bajtach. |
| `\\.\PhysicalDrive2` | Odczyt urządzenia fizycznego. Offset partycji NTFS trzeba podać ręcznie. |
| `\\backup-server\Recovery\Sample` | Zapis w istniejącym udziale SMB po potwierdzeniu, że korzysta z osobnego nośnika fizycznego. |

Sprawdź, na jakich fizycznych nośnikach znajdują się partycje, dyski wirtualne i udziały sieciowe. Dwie różne litery mogą wskazywać ten sam dysk. W trybie **Porównaj z kopią** zapisz raporty na nośniku niezależnym od obu porównywanych źródeł. Po uruchomieniu programu jako administrator mapowane dyski mogą być niedostępne.

## Wyszukiwanie i odzysk

- **Najpierw wpisz zapytanie, potem ustaw filtr.** Edycja zapytania przywraca widok wszystkich rekordów. Zmiana tekstu lub filtra czyści zaznaczenie. Aby zobaczyć uszkodzone rekordy bez czytelnej nazwy, wyczyść wyszukiwanie i wybierz **Błędy skanu MFT**.
- **Zaznacz pliki lub katalogi.** Użyj klawiszy Ctrl i Shift do wyboru wielu pozycji. **Zaznacz widoczne** lub Ctrl+A na liście zaznacza wszystkie widoczne wyniki. Wybór katalogu obejmuje też jego potwierdzone podkatalogi i pliki, nawet gdy filtr je ukrywa. Program przetworzy każdą pozycję tylko raz.
- **Sprawdź status.** Kandydat ma obsługiwaną mapę danych. Treść pliku może być uszkodzona. Odzysk kandydata z uszkodzonym rekordem jest możliwy, jeśli błąd dotyczy wyłącznie niewykorzystanej części rekordu. Program pomija rekordy bez wiarygodnej mapy danych.
- **Sprawdź niepewne ścieżki.** Oznaczenie `[HIPOTEZA]` wskazuje możliwą lokalizację pliku. Zaznacz osierocony plik osobno. Jeśli uda się go odzyskać, trafi do katalogu `Orphans`.
- **Odzyskaj braki z kopii.** Zaznacz jeden katalog MFT i wskaż odpowiadający mu folder w polu **Kopia (por.)**. Kliknij **Odzyskaj braki z kopii**. Do nowej sesji trafią pliki brakujące lub różniące się rozmiarem bądź typem. Program pominie pliki o takim samym rozmiarze bez porównywania treści. Niedostępne lub niejednoznaczne ścieżki kopii oznaczy jako `backup-unknown`.
- **Ponów błędy** ponawia nieudane operacje odzysku plików z ostatniego zakończonego zadania odzyskiwania w bieżącym oknie. Osobny licznik błędów skanu MFT dotyczy całego woluminu.

Tryb **Kopiuj widoczne pliki** zapisuje dostępne pliki w nowej sesji. **Porównaj z kopią** tworzy raport różnic między folderami. **Utwórz obraz sektorowy** odczytuje kolejne obszary źródła i rejestruje błędy odczytu. Pozostaw włączoną weryfikację SHA-256, aby sprawdzić zgodność zapisu z odczytanymi bajtami. Ten test nie wykrywa wcześniejszych uszkodzeń oryginału.

## PowerShell

Otwórz PowerShell w katalogu skompilowanego programu. Poniższe polecenia korzystają z obrazu testowego. Zamiast `G:\Recovery` wskaż istniejący katalog na osobnym dysku fizycznym.

```powershell
.\ngi-recovery.exe --lang pl --help
$image = (Resolve-Path -LiteralPath '.\fixtures\synthetic-mft.raw').Path
.\ngi-recovery.exe --lang pl find --source $image --name 'Sample-Files'
.\ngi-recovery.exe --lang pl recover --source $image --record 16 --sequence 2 --dest 'G:\Recovery'
```

Para `16:2` dotyczy wyłącznie obrazu testowego. Dla innych źródeł uruchom najpierw `find` lub `scan` i odczytaj właściwy numer rekordu oraz jego sekwencję. Aby odzyskać kilka rekordów, zastąp `--record 16 --sequence 2` listą identyfikatorów. Dla tego przykładu możesz użyć `--refs '17:3,18:4'`.

Opcję `--lang pl` podawaj przed nazwą polecenia. Domyślnym językiem jest angielski. Bezpośredni odczyt urządzenia wymaga `--allow-live`. Używaj `--remote-confirm` tylko po sprawdzeniu, że udział SMB znajduje się na niezależnym nośniku.

Kod wyjścia `0` oznacza powodzenie, `2` błąd, `3` zakończenie z problemami, a `130` anulowanie. Dla obrazu testowego spodziewaj się kodu `3` ze względu na uszkodzony rekord.

## Wyniki i raporty

Każda operacja zapisu tworzy nowy katalog sesji. Przycisk **Folder raportów** otwiera ostatni z nich. Zabezpiecz raporty, ponieważ mogą zawierać poufne nazwy plików i folderów.

| Plik | Zawartość |
|---|---|
| `catalog.csv` | Rekordy MFT, statusy i ewentualne hipotezy ścieżek |
| `mft-errors.csv` | Rekordy uszkodzone, nieczytelne i częściowo zweryfikowane |
| `scan-summary.json` | Parametry woluminu i liczniki skanu |
| `report.csv`, `report.jsonl` | Wyniki operacji na plikach, ścieżki i dostępne sumy kontrolne |
| `ranges.jsonl` | Zakresy obrazu odczytane poprawnie lub z błędami |

**Wstrzymaj** i **Wznów** działają w obrębie bieżącej sesji. Po wybraniu **Zatrzymaj** program czeka na zakończenie trwającej operacji odczytu lub zapisu. Po anulowaniu lub zamknięciu programu rozpocznij nową sesję. Pliki z końcówką `.partial` są niedokończone. Obraz z końcówką `.incomplete.raw` zawiera zera w miejscach błędów odczytu.
