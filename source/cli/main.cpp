#include "recovery.hpp"
#include <iostream>
#include <map>
#include <sstream>
#include <csignal>
#ifdef _WIN32
#include <windows.h>
#endif
using namespace ngi;
namespace {
Control ctrl;
bool polish = false;
const char *tr(const char *en, const char *pl) {
    return polish ? pl : en;
}
const char *phase_name(const std::string &phase) {
    if (phase == "Inventory")
        return tr("Inventory", "Spis plików");
    if (phase == "Copy")
        return tr("Copy", "Kopiowanie");
    if (phase == "Compare")
        return tr("Compare", "Porównywanie");
    if (phase == "MFT scan")
        return tr("MFT scan", "Skan MFT");
    if (phase == "Plan recovery")
        return tr("Plan recovery", "Planowanie odzysku");
    if (phase == "Restore")
        return tr("Restore", "Odzyskiwanie");
    if (phase == "Image")
        return tr("Image", "Tworzenie obrazu");
    return phase.c_str();
}
#ifdef _WIN32
BOOL WINAPI interrupt(DWORD t) {
    if (t == CTRL_C_EVENT || t == CTRL_BREAK_EVENT) {
        ctrl.stop = true;
        return TRUE;
    }
    return FALSE;
}
#else
void interrupt(int) {
    ctrl.stop = true;
}
#endif
void help() {
    std::cout << "NGITECH Recovery " NGI_VERSION " (x64 Windows)\n"
              << tr("Usage:", "Użycie:") << "\n"
              << "  ngi-recovery [--lang en|pl] <command> [options]\n"
              << R"(  ngi-recovery scan    --source F: --dest G:\Reports [--offset 0] [--max-records 0]
  ngi-recovery find    --source F: --name Sample-Files [--offset 0]
  ngi-recovery recover --source F: --record 337072 --sequence 12 --dest G:\Restore [--offset 0]
  ngi-recovery recover --source F: --refs 337072:12,337073:5 --dest G:\Restore
  ngi-recovery recover --source F: --record 337072 --sequence 12 --backup G:\MatchingFolder --dest C:\Restore
  ngi-recovery copy    --source F:\Shares --dest G:\Recovery
  ngi-recovery compare --source F:\Shares --backup I:\ --dest G:\Reports
  ngi-recovery image   --source F: --dest G:\Images
)"
              << tr(
                     R"(Options: --remote-confirm (operator attests independent SMB storage)
         --metadata-only (compare size only / omit SHA256 readback)
         --allow-live (acknowledge non-atomic raw source for scan/find/recover/image)
All write tasks create unique session folders; no overwrite. Raw source examples:
F: or \\.\PhysicalDrive1 or a RAW image file. Offset is bytes to NTFS boot sector.
Exit: 0 clean/command success; 2 error; 3 completed with issues; 130 cancelled.
Preview: not validated on Windows Server 2016 or production disks.
)",
                     R"(Opcje: --remote-confirm (operator potwierdza fizycznie niezależny udział SMB)
       --metadata-only (porównanie rozmiaru / pominięcie odczytu SHA256 po zapisie)
       --allow-live (potwierdzenie nieatomowego odczytu aktywnego urządzenia)
Wszystkie operacje zapisu tworzą unikalny katalog sesji, bez nadpisywania.
Przykłady źródła: F: lub \\.\PhysicalDrive1 lub plik obrazu RAW.
Offset oznacza odległość od sektora startowego NTFS w bajtach.
Kody wyjścia: 0 sukces; 2 błąd; 3 zakończono z problemami; 130 przerwano.
Wersja testowa: brak walidacji na Windows Server 2016 i dyskach produkcyjnych.
Szczegóły diagnostyczne i kody raportów pozostają w języku angielskim.
)");
}
u64 number(const std::string &s) {
    if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos)
        throw Error(tr("Expected unsigned decimal integer", "Oczekiwano nieujemnej liczby całkowitej"));
    size_t pos = 0;
    auto n = std::stoull(s, &pos);
    if (pos != s.size())
        throw Error(tr("Invalid integer", "Nieprawidłowa liczba całkowita"));
    return n;
}
int run(const std::vector<std::string> &args) {
    if (args.size() < 2 || args[1] == "--help" || args[1] == "help") {
        help();
        return 0;
    }
    auto cmd = args[1];
    std::map<std::string, std::string> a;
    for (size_t i = 2; i < args.size(); ++i) {
        auto k = args[i];
        if (k == "--metadata-only" || k == "--remote-confirm" || k == "--allow-live") {
            if (!a.emplace(k, "1").second)
                throw Error(std::string(tr("Duplicate option: ", "Powtórzona opcja: ")) + k);
        } else {
            if (k != "--source" && k != "--dest" && k != "--backup" && k != "--offset" &&
                k != "--max-records" && k != "--name" && k != "--record" && k != "--sequence" &&
                k != "--refs")
                throw Error(std::string(tr("Unknown option: ", "Nieznana opcja: ")) + k);
            if (i + 1 == args.size() || args[i + 1].rfind("--", 0) == 0)
                throw Error(std::string(tr("Missing value: ", "Brak wartości: ")) + k);
            if (!a.emplace(k, args[++i]).second)
                throw Error(std::string(tr("Duplicate option: ", "Powtórzona opcja: ")) + k);
        }
    }
    auto require = [&](const std::string &k) {
        auto i = a.find(k);
        if (i == a.end() || i->second.empty())
            throw Error(std::string(tr("Required: ", "Wymagane: ")) + k);
        return i->second;
    };
    auto src = path(require("--source"));
    Options o{!a.count("--metadata-only"), bool(a.count("--remote-confirm"))};
    if (raw_source(src) && !a.count("--allow-live"))
        throw Error(tr("Raw/live source requires --allow-live; prefer a static image",
                       "Odczyt aktywnego urządzenia wymaga --allow-live; zalecany jest statyczny obraz"));
    u64 off = a.count("--offset") ? number(a["--offset"]) : 0;
    auto stamp = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    ctrl.progress = [&](const Progress &p) {
        auto now = std::chrono::steady_clock::now();
        if (now - stamp < std::chrono::milliseconds(400) && p.done != p.total)
            return;
        stamp = now;
        std::cerr << phase_name(p.phase) << " " << p.done << "/" << p.total << " OK=" << p.ok
                  << " errors=" << p.errors << " " << p.item << "\n";
    };
    JobResult r;
    if (cmd == "copy")
        r = copy_tree(src, path(require("--dest")), o, ctrl);
    else if (cmd == "compare")
        r = compare_tree(src, path(require("--backup")), path(require("--dest")), o, ctrl);
    else if (cmd == "image")
        r = image_source(src, path(require("--dest")), o, ctrl);
    else if (cmd == "recover") {
        RecoveryRequest req;
        auto add_ref = [&](const std::string &id, const std::string &sequence) {
            auto seq = number(sequence);
            if (seq > 65535)
                throw Error(tr("Sequence outside 16-bit range", "Sekwencja poza zakresem 16 bitów"));
            req.selected.push_back({number(id), (unsigned)seq, {}, true});
        };
        if (a.count("--refs")) {
            if (a.count("--record") || a.count("--sequence"))
                throw Error(tr("Use either --refs or --record/--sequence",
                               "Użyj albo --refs, albo --record/--sequence"));
            auto refs = require("--refs");
            if (refs.back() == ',')
                throw Error(tr("Invalid --refs list", "Nieprawidłowa lista --refs"));
            std::istringstream input(refs);
            std::string token;
            while (std::getline(input, token, ',')) {
                auto colon = token.find(':');
                if (colon == std::string::npos)
                    throw Error(tr("Expected MFT:sequence in --refs", "Oczekiwano MFT:sequence w --refs"));
                add_ref(token.substr(0, colon), token.substr(colon + 1));
            }
        } else
            add_ref(require("--record"), require("--sequence"));
        if (a.count("--backup"))
            req.backup_root = path(require("--backup"));
        r = recover_selection(src, path(require("--dest")), off, req, o, ctrl);
    } else if (cmd == "scan" || cmd == "find") {
        auto reader = open_ntfs_reader(src);
        Ntfs ntfs(*reader, off);
        auto c = ntfs.scan(ctrl, a.count("--max-records") ? number(a["--max-records"]) : 0);
        if (cmd == "scan") {
            auto sess = session_directory(src, path(require("--dest")), o.remote_confirm, "NGI-Scan");
            catalog_csv(c, sess / "catalog.csv");
            catalog_csv(c, sess / "mft-errors.csv", true);
            catalog_summary(c, src, sess / "scan-summary.json");
            std::cout << tr("Session: ", "Sesja: ") << pathstr(sess) << " records=" << c.scanned
                      << " unreadable=" << c.unreadable << " damaged=" << c.damaged << " mirror=" << c.mirror
                      << "\n";
        } else {
            RecordSearch query(require("--name"));
            for (auto &x : c.records)
                if (query.matches(x.second))
                    std::cout << x.first << ":" << x.second.seq << " " << x.second.status << " "
                              << x.second.full
                              << (x.second.hint_path.empty()
                                      ? ""
                                      : std::string(tr(" [UNVERIFIED PATH] ", " [HIPOTEZA ŚCIEŻKI] ")) +
                                            x.second.hint_path)
                              << "\n";
        }
        return c.unreadable || c.damaged ? 3 : 0;
    } else
        throw Error(std::string(tr("Unknown command: ", "Nieznane polecenie: ")) + cmd);
    std::cout << tr("Session: ", "Sesja: ") << pathstr(r.session) << "\nOK=" << r.ok << " errors=" << r.errors
              << " skipped=" << r.skipped << " already_present=" << r.already_present
              << " mft_unreadable=" << r.mft_unreadable << " mft_damaged=" << r.mft_damaged << "\n";
    return r.has_issues() ? 3 : 0;
}
int entry(std::vector<std::string> v) {
    try {
        // Language is optional, nonpersistent, and precedes the command.
        if (v.size() >= 2 && v[1] == "--lang") {
            if (v.size() < 3 || (v[2] != "en" && v[2] != "pl"))
                throw Error("--lang must be en or pl");
            polish = v[2] == "pl";
            v.erase(v.begin() + 1, v.begin() + 3);
        }
        return run(v);
    } catch (const Cancelled &) {
        std::cerr << tr("Cancelled", "Przerwano") << "\n";
        return 130;
    } catch (const std::exception &e) {
        std::cerr << tr("ERROR: ", "BŁĄD: ") << e.what() << "\n";
        return 2;
    }
}
} // namespace
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(interrupt, TRUE);
    std::vector<std::string> v;
    for (int i = 0; i < argc; ++i)
        v.push_back(utf8(argv[i]));
    return entry(v);
}
#else
int main(int argc, char **argv) {
    std::signal(SIGINT, interrupt);
    std::vector<std::string> v;
    for (int i = 0; i < argc; ++i)
        v.emplace_back(argv[i]);
    return entry(v);
}
#endif
