#pragma once

// GUI-only localization. Engine records and report/CLI machine-readable values
// are deliberately kept in their original form.
#include <string>
#include <string_view>
#include <utility>

namespace ngi::ui {
enum class Language { Polish, English };

struct Text {
    std::string pl, en;
    const std::string &get(Language language) const {
        return language == Language::Polish ? pl : en;
    }
    Text &operator+=(const Text &other) {
        pl += other.pl;
        en += other.en;
        return *this;
    }
    Text &operator+=(const std::string &common) {
        pl += common;
        en += common;
        return *this;
    }
};

inline Text tx(std::string pl, std::string en) {
    return {std::move(pl), std::move(en)};
}
inline Text same(const std::string &s) {
    return {s, s};
}
inline Text operator+(Text first, const Text &second) {
    return first += second;
}
inline Text operator+(Text first, const std::string &common) {
    return first += common;
}

inline Text record_status(const std::string &s) {
    if (s == "candidate")
        return tx("Kandydat", "Candidate");
    if (s == "candidate-damaged")
        return tx("Kandydat (uszk.)", "Candidate (damaged)");
    if (s == "unsupported")
        return tx("Nieobsługiwany", "Unsupported");
    if (s == "damaged")
        return tx("Uszkodzony", "Damaged");
    if (s == "unreadable")
        return tx("Nieczytelny", "Unreadable");
    if (s == "orphan")
        return tx("Osierocony", "Orphan");
    return same(s);
}

inline Text phase(const std::string &s) {
    if (s == "MFT scan")
        return tx("Analiza MFT", "MFT scan");
    if (s == "Inventory")
        return tx("Spis plików", "Inventory");
    if (s == "Copy")
        return tx("Kopiowanie", "Copy");
    if (s == "Compare")
        return tx("Porównywanie", "Compare");
    if (s == "Plan recovery")
        return tx("Planowanie odzysku", "Plan recovery");
    if (s == "Restore")
        return tx("Odzyskiwanie", "Restore");
    if (s == "Image")
        return tx("Tworzenie obrazu", "Image");
    return same(s);
}

struct Translation {
    std::string_view en, pl;
};
// Only exact engine message fragments and explicitly identified diagnostic
// prefixes are translated. Never replace arbitrary words in paths or names.
inline std::string diagnostic_fragment(std::string_view s) {
    static constexpr Translation exact[] = {
        {"Truncated NTFS field", "Niepełne pole NTFS"},
        {"Empty signed field", "Puste pole liczby ze znakiem"},
        {"Invalid UTF16 surrogate", "Nieprawidłowa para UTF-16"},
        {"Unsafe NTFS filename", "Niebezpieczna nazwa pliku NTFS"},
        {"Missing FILE signature", "Brak sygnatury FILE"},
        {"Invalid update sequence array", "Nieprawidłowa tablica sekwencji aktualizacji"},
        {"FILE fixup mismatch", "Niezgodność fixup rekordu FILE"},
        {"Invalid VCN range", "Nieprawidłowy zakres VCN"},
        {"Invalid mapping pair", "Nieprawidłowa para mapowania"},
        {"Invalid run length", "Nieprawidłowa długość zakresu"},
        {"Negative LCN", "Ujemny LCN"},
        {"Run outside partition", "Zakres poza partycją"},
        {"Excessive mapping pairs", "Zbyt wiele par mapowania"},
        {"Incomplete mapping pairs", "Niekompletne pary mapowania"},
        {"Invalid partition offset", "Nieprawidłowy offset partycji"},
        {"Not an NTFS boot sector (check partition offset; BitLocker unsupported)",
         "Brak sektora rozruchowego NTFS (sprawdź offset; BitLocker nieobsługiwany)"},
        {"Unsupported NTFS geometry", "Nieobsługiwana geometria NTFS"},
        {"NTFS partition extends outside source", "Partycja NTFS wykracza poza źródło"},
        {"Invalid record size", "Nieprawidłowy rozmiar rekordu"},
        {"Unsupported MFT record size", "Nieobsługiwany rozmiar rekordu MFT"},
        {"MFT bootstrap outside partition", "Rekord początkowy MFT poza partycją"},
        {"Sparse MFT unsupported", "MFT typu sparse nie jest obsługiwana"},
        {"MFT exceeds safety limit (10 million records)",
         "MFT przekracza limit bezpieczeństwa (10 milionów rekordów)"},
        {"Invalid FILE bounds", "Nieprawidłowe granice rekordu FILE"},
        {"Truncated attribute terminator", "Niepełny znacznik końca atrybutu"},
        {"Truncated attribute header", "Niepełny nagłówek atrybutu"},
        {"Invalid attribute length", "Nieprawidłowa długość atrybutu"},
        {"Invalid attribute name", "Nieprawidłowa nazwa atrybutu"},
        {"Invalid resident value", "Nieprawidłowa wartość atrybutu rezydentnego"},
        {"Bad FILE_NAME", "Błędny atrybut FILE_NAME"},
        {"Invalid FILE_NAME bounds", "Nieprawidłowe granice FILE_NAME"},
        {"Invalid DATA header", "Nieprawidłowy nagłówek DATA"},
        {"Runlist shorter than logical length", "Mapa zakresów krótsza od rozmiaru logicznego"},
        {"Missing attribute terminator", "Brak znacznika końca atrybutu"},
        {"Read beyond DATA stream", "Odczyt poza strumieniem DATA"},
        {"Missing resident DATA", "Brak rezydentnych danych DATA"},
        {"Missing DATA mapping", "Brak mapowania DATA"},
        {"Gap in DATA mapping", "Luka w mapowaniu DATA"},
        {"DATA outside partition", "DATA poza partycją"},
        {"Record changed or unsupported", "Rekord zmienił się lub nie jest obsługiwany"},
        {"Record mapping changed since scan", "Mapowanie rekordu zmieniło się od analizy"},
        {"Record changed during recovery", "Rekord zmienił się podczas odzysku"},
        {"ATTRIBUTE_LIST / extension required", "Wymagany ATTRIBUTE_LIST lub rekord rozszerzenia"},
        {"Reparse point", "Punkt ponownej analizy (reparse point)"},
        {"Logged utility stream / possible EFS", "Strumień narzędziowy; możliwe EFS"},
        {"Encrypted file attribute", "Atrybut szyfrowania pliku"},
        {"Reparse file attribute", "Atrybut reparse pliku"},
        {"Compressed file attribute", "Atrybut kompresji pliku"},
        {"ADS not supported", "Strumienie ADS nie są obsługiwane"},
        {"Multiple unnamed DATA segments", "Wiele nienazwanych segmentów DATA"},
        {"Compressed or encrypted DATA", "Skompresowane lub zaszyfrowane DATA"},
        {"NTFS compressed DATA", "Skompresowane DATA NTFS"},
        {"DATA extent starts after VCN 0", "Zakres DATA zaczyna się za VCN 0"},
        {"No unnamed DATA", "Brak nienazwanego DATA"},
        {"Extension record", "Rekord rozszerzenia"},
        {"Deleted/historical record (not recovered)", "Rekord usunięty/historyczny (bez odzysku)"},
        {"Fixup mismatch outside used FILE bytes; active metadata validated",
         "Niezgodny fixup poza używaną częścią FILE; aktywne metadane zweryfikowane"},
        {"Unverified filename metadata; display only",
         "Niezweryfikowane metadane nazwy pliku; tylko do wyświetlenia"},
        {"Unresolved parent or parent cycle", "Nieustalony katalog nadrzędny lub pętla rodziców"},
        {"Unresolved ancestor", "Nieustalony katalog nadrzędny"},
        {"Multiple names/hardlinks; primary path only", "Wiele nazw/dowiązań twardych; tylko ścieżka główna"},
        {"Fixup mismatch outside used FILE bytes", "Niezgodny fixup poza używaną częścią FILE"},
        {"active metadata validated", "aktywne metadane zweryfikowane"},
        {"Unverified filename metadata", "Niezweryfikowane metadane nazwy pliku"},
        {"display only", "tylko do wyświetlenia"},
        {"Multiple names/hardlinks", "Wiele nazw/dowiązań twardych"},
        {"primary path only", "tylko ścieżka główna"},
        {"NTFS volume serial changed", "Numer seryjny woluminu NTFS zmienił się"},
        {"rescan the source", "wykonaj ponowną analizę"},
        {"No filename", "Brak nazwy pliku"},
        {"Invalid Unicode", "Nieprawidłowy Unicode"},
        {"Invalid UTF-8", "Nieprawidłowe UTF-8"},
        {"Integer overflow", "Przepełnienie liczby całkowitej"},
        {"Unsupported raw device path", "Nieobsługiwana ścieżka urządzenia RAW"},
        {"An absolute Windows path is required", "Wymagana bezwzględna ścieżka Windows"},
        {"Relative path segments not accepted", "Względne segmenty ścieżki są niedozwolone"},
        {"Device namespaces forbidden for ordinary paths",
         "Przestrzeń nazw urządzenia niedozwolona dla zwykłej ścieżki"},
        {"Alternate streams not accepted as paths",
         "Alternatywne strumienie nie są akceptowane jako ścieżki"},
        {"UNC must identify a share", "Ścieżka UNC musi wskazywać udział"},
        {"Source must be a regular image/file", "Źródło musi być zwykłym obrazem/plikiem"},
        {"Unsupported device sector geometry", "Nieobsługiwana geometria sektorów urządzenia"},
        {"Read beyond source", "Odczyt poza obszarem źródła"},
        {"Invalid disk extent response", "Nieprawidłowa odpowiedź o zakresach dysku"},
        {"Invalid UNC identity", "Nieprawidłowa tożsamość UNC"},
        {"Cannot resolve mapped network drive", "Nie można ustalić mapowanego dysku sieciowego"},
        {"Invalid mapped share", "Nieprawidłowy mapowany udział"},
        {"Unresolved local volume", "Nieustalony wolumin lokalny"},
        {"Backup root must be an existing directory", "Kopia musi wskazywać istniejący katalog"},
        {"Destination must be an existing ordinary directory", "Cel musi być istniejącym zwykłym katalogiem"},
        {"Destination must be existing directory", "Cel musi być istniejącym katalogiem"},
        {"Source and target use the same network share",
         "Źródło i cel używają tego samego udziału sieciowego"},
        {"Remote storage independence must be explicitly confirmed",
         "Niezależność zdalnego celu wymaga jawnego potwierdzenia"},
        {"BLOCKED: destination shares a physical disk with source",
         "ZABLOKOWANO: cel znajduje się na tym samym dysku fizycznym co źródło"},
        {"Cannot prove destination independence", "Nie można potwierdzić niezależności celu"},
        {"Output closed", "Wyjście zamknięte"},
        {"SHA256 unavailable", "SHA-256 niedostępny"},
        {"SHA256 init failed", "Błąd inicjalizacji SHA-256"},
        {"SHA256 create failed", "Błąd utworzenia SHA-256"},
        {"Hash closed", "Obliczanie skrótu zakończone"},
        {"SHA256 failed", "Błąd SHA-256"},
        {"SHA256 finish failed", "Błąd zakończenia SHA-256"},
        {"Incomplete NGITECH images are not accepted for NTFS recovery",
         "Niekompletne obrazy NGITECH nie są akceptowane do odzyskiwania NTFS"},
        {"Unable to create unique session directory", "Nie można utworzyć unikatowego katalogu sesji"},
        {"Invalid output directory", "Nieprawidłowy katalog wyjściowy"},
        {"Unsafe session root", "Niebezpieczny katalog sesji"},
        {"Unsafe path component", "Niebezpieczny element ścieżki"},
        {"Unsafe output directory", "Niebezpieczny katalog wyjściowy"},
        {"Invalid output path", "Nieprawidłowa ścieżka wyjściowa"},
        {"Insufficient destination free space", "Za mało wolnego miejsca w katalogu docelowym"},
        {"Cannot inspect attributes", "Nie można sprawdzić atrybutów"},
        {"Incomplete alternate stream enumeration", "Niepełny spis alternatywnych strumieni"},
        {"Source root is a reparse point", "Katalog źródłowy jest punktem reparse"},
        {"Expected source folder or file", "Oczekiwano katalogu lub pliku źródłowego"},
        {"Too many destination collisions", "Zbyt wiele kolizji nazw w katalogu docelowym"},
        {"More bytes than expected", "Więcej bajtów niż oczekiwano"},
        {"Incomplete file", "Niekompletny plik"},
        {"Destination SHA256 mismatch", "Niezgodność SHA-256 danych docelowych"},
        {"File copy requires a folder or file, e.g. F:\\Shares instead of F:",
         "Kopiowanie plików wymaga katalogu lub pliku, np. F:\\Shares zamiast F:"},
        {"Source size changed since inventory", "Rozmiar źródła zmienił się od wykonania spisu"},
        {"Source changed during copy", "Źródło zmieniło się podczas kopiowania"},
        {"Compare requires ordinary folder/file paths, not raw devices",
         "Porównanie wymaga zwykłych ścieżek katalogów/plików, nie urządzeń RAW"},
        {"File changed during comparison", "Plik zmienił się podczas porównania"},
        {"Select at least one MFT record", "Zaznacz przynajmniej jeden rekord MFT"},
        {"Select exactly one directory for backup comparison",
         "Zaznacz dokładnie jeden katalog do porównania z kopią"},
        {"NTFS volume serial changed; rescan the source",
         "Numer seryjny woluminu NTFS zmienił się; wykonaj ponowną analizę"},
        {"Backup comparison requires one confirmed directory record",
         "Porównanie z kopią wymaga jednego potwierdzonego rekordu katalogu"},
        {"Image SHA256 mismatch", "Niezgodność SHA-256 obrazu"},
        {"Choose task mode", "Wybierz tryb zadania"},
    };
    for (const auto &t : exact)
        if (s == t.en)
            return std::string(t.pl);
    static constexpr Translation prefix[] = {
        {"Unsupported or damaged MFT bootstrap: ", "Nieobsługiwany lub uszkodzony rekord początkowy MFT: "},
        {"Cannot inspect path: ", "Nie można sprawdzić ścieżki: "},
        {"Reparse point rejected: ", "Odrzucono punkt reparse: "},
        {"Cannot determine device length", "Nie można ustalić rozmiaru urządzenia"},
        {"Cannot determine sector size", "Nie można ustalić rozmiaru sektora"},
        {"Cannot determine file length", "Nie można ustalić rozmiaru pliku"},
        {"Read-only open failed", "Błąd otwarcia w trybie tylko do odczytu"},
        {"Read failed at ", "Błąd odczytu przy offsecie "},
        {"Cannot identify path", "Nie można ustalić tożsamości ścieżki"},
        {"Cannot resolve volume identity", "Nie można ustalić tożsamości woluminu"},
        {"Cannot identify device", "Nie można ustalić tożsamości urządzenia"},
        {"Cannot determine physical disk extents", "Nie można ustalić zakresów dysków fizycznych"},
        {"Exclusive output create failed: ", "Błąd wyłącznego utworzenia pliku docelowego: "},
        {"Destination write failed", "Błąd zapisu w katalogu docelowym"},
        {"Destination flush failed", "Błąd opróżnienia bufora danych docelowych"},
        {"Close failed", "Błąd zamknięcia"},
        {"Publish failed (no overwrite)", "Błąd publikacji (bez nadpisywania)"},
        {"Cannot create session: ", "Nie można utworzyć sesji: "},
        {"Cannot create output directory: ", "Nie można utworzyć katalogu wyjściowego: "},
        {"Cannot verify free space: ", "Nie można sprawdzić wolnego miejsca: "},
        {"Cannot inspect alternate streams: ", "Nie można sprawdzić alternatywnych strumieni: "},
        {"Allocation", "Alokacja pamięci"},
    };
    for (const auto &t : prefix)
        if (s.substr(0, t.en.size()) == t.en)
            return std::string(t.pl) + std::string(s.substr(t.en.size()));
    return std::string(s); // Preserve unknown OS/engine diagnostic text verbatim.
}

inline Text diagnostic(const std::string &s) {
    // Match whole compound diagnostics before splitting '; '-joined NTFS issues.
    auto pl = diagnostic_fragment(s);
    if (pl == s && s.find("; ") != std::string::npos) {
        pl.clear();
        size_t pos = 0;
        while (pos < s.size()) {
            auto end = s.find("; ", pos);
            if (!pl.empty())
                pl += "; ";
            pl += diagnostic_fragment(
                std::string_view(s).substr(pos, end == std::string::npos ? end : end - pos));
            if (end == std::string::npos)
                break;
            pos = end + 2;
        }
    }
    return {std::move(pl), s};
}
} // namespace ngi::ui
