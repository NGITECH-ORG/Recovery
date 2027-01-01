# Kompilacja NGITECH Recovery z kodu źródłowego

[English](BUILD.md) · [Instrukcja użytkownika Windows](WINDOWS.pl.md)

Rozpakuj `NGITECH-Recovery-0.3.0-preview-build.zip` na sprawnym dysku. Zachowaj strukturę katalogów. Kompilację i testy przeprowadź poza dyskiem, z którego zamierzasz odzyskiwać dane.

## Windows 10 lub 11 x64

Zainstaluj Visual Studio lub Visual Studio Build Tools. Wybierz pakiet **Programowanie aplikacji klasycznych w języku C++** (Desktop development with C++), narzędzia MSVC x64/x86, Windows SDK i narzędzia CMake. Skrypt dobiera zestaw narzędzi do aktywnej instalacji Visual Studio.

| Visual Studio | Narzędzia MSVC | Minimalna wersja CMake | Katalog kompilacji |
|---|---|---|---|
| 2022 | v143 | 3.21 | `build-windows-x64-vs17` |
| 2026 | v145 | 4.2 | `build-windows-x64-vs18` |

Otwórz **Developer Command Prompt** wybranej wersji Visual Studio. Przejdź do katalogu zawierającego `CMakeLists.txt` i `build-windows.cmd`. Wykonaj jedno z poniższych poleceń.

**Wersja przenośna ZIP**

```cmd
build-windows.cmd
```

**Wersja przenośna ZIP i instalator graficzny** (wymaga [Inno Setup](https://jrsoftware.org/inno-setup/downloads) w wersji 6.3 lub nowszej)

```cmd
build-windows.cmd -Installer
```

Skrypt kompiluje interfejs graficzny i narzędzie wiersza poleceń w trybie Release, uruchamia testy CTest, a następnie pakuje aplikację. Aby utworzyć te same pliki bezpośrednio z poziomu PowerShell, wykonaj poniższe polecenie w katalogu projektu.

```powershell
powershell.exe -NoProfile -File .\packaging\build-windows.ps1 -Installer
```

## Wyniki kompilacji i pierwszy test

Dla wersji `0.3.0-preview` otwórz katalog `dist\NGITECH-Recovery-0.3.0-preview-win-x64\`. Skrypt odczytuje numer wersji z pliku `VERSION.txt`. Jeśli katalog wynikowy już istnieje, skrypt utworzy kolejny z dodatkowym oznaczeniem.

| Plik | Zawartość |
|---|---|
| `NGITECH-Recovery-0.3.0-preview-win-x64.zip` | Wersja przenośna, instrukcje i syntetyczny obraz testowy |
| `NGITECH-Recovery-0.3.0-preview-setup-win-x64.exe` | Instalator graficzny generowany z opcją `-Installer` |
| `SHA256SUMS.txt` | Sumy kontrolne SHA-256 utworzonych pakietów |

Rozpakuj wersję przenośną. Uruchom `NGITECH-Recovery.exe`, aby otworzyć okno programu, lub wpisz `.\ngi-recovery.exe --lang pl --help` w PowerShell. Pierwszą próbę przeprowadź zgodnie z [instrukcją testu na sztucznym obrazie](../tests/FIXTURE.md#próba-na-obrazie-testowym). Wybierz katalog docelowy na innym dysku fizycznym.

## Rozwiązywanie problemów

- **MSB8020 lub brak v143 w Visual Studio 2026.** Otwórz nowe okno Developer Command Prompt dla VS 2026 i ponownie uruchom skrypt. Sprawdź w konsoli wybraną instalację i zestaw narzędzi. W Visual Studio Installer doinstaluj v145 dla VS 2026 lub v143 dla VS 2022.
- **Brak generatora CMake.** Wykonaj `where.exe cmake.exe` oraz `cmake.exe --version`. Sprawdź, czy pierwsza znaleziona wersja spełnia wymagania z tabeli.
- **Brak ISCC.exe.** Wskaż ścieżkę do kompilatora Inno Setup. Dostosuj poniższy przykład do swojej instalacji.

```cmd
build-windows.cmd -Installer -InnoSetupCompiler "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

## Opcjonalne testy na macOS

Po zainstalowaniu Xcode Command Line Tools oraz CMake w wersji 3.20 lub nowszej wykonaj w katalogu projektu poniższe polecenia.

```sh
cmake -S . -B build-local -DCMAKE_BUILD_TYPE=Release
cmake --build build-local --parallel
ctest --test-dir build-local --output-on-failure
```

Testy obejmują silnik, tłumaczenia komunikatów i obsługę wiersza poleceń. Sprawdzenie interfejsu graficznego, dostępu do urządzeń Windows i instalatora wymaga systemu Windows.
