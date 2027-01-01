#include "recovery.hpp"
#include "i18n.hpp"
#include <windows.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <algorithm>
#include <thread>
#include <sstream>
#include <cwctype>
#include <iomanip>
#include <initializer_list>
#include <iterator>
#include <cwchar>
using namespace ngi;
using namespace ngi::ui;
namespace {
Language language = Language::English;
constexpr auto preference_key = L"Software\\NGITECH\\Recovery";
constexpr auto preference_name = L"Language";
Language read_language() {
    wchar_t saved[16]{};
    DWORD bytes = sizeof(saved);
    if (RegGetValueW(HKEY_CURRENT_USER, preference_key, preference_name, RRF_RT_REG_SZ, nullptr, saved,
                     &bytes) == ERROR_SUCCESS) {
        if (wcscmp(saved, L"pl") == 0)
            return Language::Polish;
        if (wcscmp(saved, L"en") == 0)
            return Language::English;
    }
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_POLISH ? Language::Polish : Language::English;
}
bool write_language() {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, preference_key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return false;
    const auto *selected = language == Language::Polish ? L"pl" : L"en";
    auto result = RegSetValueExW(key, preference_name, 0, REG_SZ, reinterpret_cast<const BYTE *>(selected),
                                 3 * sizeof(wchar_t));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}
const char *tr(const char *pl, const char *en) {
    return language == Language::Polish ? pl : en;
}
const wchar_t *tr(const wchar_t *pl, const wchar_t *en) {
    return language == Language::Polish ? pl : en;
}

constexpr UINT WM_PROGRESS = WM_APP + 1, WM_DONE = WM_APP + 2;
enum Id {
    SOURCE = 100,
    SRC_FOLDER,
    SRC_FILE,
    DEST,
    DEST_FOLDER,
    BACKUP,
    BACKUP_FOLDER,
    OFFSET,
    VERIFY,
    REMOTE,
    MODE,
    START,
    PAUSE,
    STOP,
    SEARCH,
    LIST,
    RECOVER,
    OPEN_REPORT,
    LABEL_SOURCE,
    LABEL_DEST,
    LABEL_BACKUP,
    LABEL_OFFSET,
    LABEL_SEARCH,
    STATUS,
    BAR,
    INTRO,
    SRC_VOLUME,
    FILTER,
    ALL_VISIBLE,
    MISSING,
    RETRY,
    SELECTION_INFO,
    LABEL_LANGUAGE,
    LANGUAGE_SELECTOR
};
HWND win = nullptr;
HFONT font = nullptr, heading = nullptr;
HWND source, dest, backup, offset, verify, remote, mode, start, pause, stop, search, list, recover,
    open_report, status, bar, filter, all_visible, missing, retry, selection_info, language_selector;
std::thread worker;
std::shared_ptr<Control> control;
std::shared_ptr<Catalog> catalog;
std::vector<const Record *> rows;
fs::path report_path, scanned_source;
u64 scanned_offset = 0;
std::vector<RecordRef> retry_files;
fs::path retry_source;
u64 retry_offset = 0;
std::optional<u64> retry_serial;
enum class Action { Run, Selection, Missing, Retry };
bool running = false;
bool closing = false;
std::string progress_phase;
std::chrono::steady_clock::time_point progress_start;
Text current_status = tx(
    "Wpisz F: (wolumin), ścieżkę folderu lub obraz RAW. Wybierz inny fizyczny dysk na cel. Wersja testowa.",
    "Enter F: (volume), a folder path or RAW image. Choose a different physical disk as destination. Preview "
    "version.");
struct Finished {
    Text message;
    std::shared_ptr<Catalog> scanned;
    fs::path report, src;
    u64 offset = 0;
    bool recovery_complete = false;
    std::vector<RecordRef> failed_files;
    std::optional<u64> serial;
};
std::wstring value(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(h, s.data(), n + 1);
    s.resize(n);
    return s;
}
void set(HWND h, const std::string &s) {
    try {
        SetWindowTextW(h, wide(s).c_str());
    } catch (...) {
        SetWindowTextW(h, tr(L"Błąd kodowania tekstu", L"Text encoding error"));
    }
}
void set_status(Text message) {
    current_status = std::move(message);
    set(status, current_status.get(language));
}
void show_error(const std::string &detail, const wchar_t *title) {
    try {
        MessageBoxW(win, wide(diagnostic(detail).get(language)).c_str(), title, MB_OK | MB_ICONWARNING);
    } catch (...) {
        MessageBoxW(win, tr(L"Błąd kodowania komunikatu", L"Unable to decode the error message"), title,
                    MB_OK | MB_ICONWARNING);
    }
}
HWND ctrl(const wchar_t *cls, const wchar_t *title, DWORD style, int id, DWORD ex = 0) {
    auto h = CreateWindowExW(ex, cls, title, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, win,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    return h;
}
void move(int id, int x, int y, int w, int h) {
    MoveWindow(GetDlgItem(win, id), x, y, std::max(1, w), h, TRUE);
}
void layout(int w, int h) {
    int x = 20, right = w - 20, width = right - x;
    move(INTRO, x, 13, width - 255, 28);
    move(LABEL_LANGUAGE, right - 235, 17, 100, 25);
    move(LANGUAGE_SELECTOR, right - 130, 13, 130, 160);
    move(LABEL_SOURCE, x, 48, 112, 23);
    move(SOURCE, x + 114, 47, width - 114 - 276, 26);
    move(SRC_VOLUME, right - 270, 47, 70, 26);
    move(SRC_FOLDER, right - 194, 47, 94, 26);
    move(SRC_FILE, right - 94, 47, 94, 26);
    move(LABEL_DEST, x, 83, 112, 23);
    move(DEST, x + 114, 80, width - 114 - 94 - 6, 26);
    move(DEST_FOLDER, right - 94, 80, 94, 26);
    move(LABEL_BACKUP, x, 116, 112, 23);
    move(BACKUP, x + 114, 113, width - 114 - 94 - 6, 26);
    move(BACKUP_FOLDER, right - 94, 113, 94, 26);
    move(LABEL_OFFSET, x, 150, 112, 23);
    move(OFFSET, x + 114, 145, 120, 26);
    move(VERIFY, x + 240, 145, 220, 26);
    move(REMOTE, x + 465, 145, width - 465, 26);
    move(MODE, x, 183, 240, 200);
    move(START, x + 250, 182, 105, 30);
    move(PAUSE, x + 365, 182, 105, 30);
    move(STOP, x + 480, 182, 105, 30);
    move(OPEN_REPORT, right - 147, 182, 147, 30);
    move(LABEL_SEARCH, x, 226, 100, 25);
    move(SEARCH, x + 102, 222, width - 102 - 270, 26);
    move(FILTER, right - 262, 222, 262, 180);
    move(ALL_VISIBLE, x, 256, 150, 28);
    move(RECOVER, x + 157, 256, 195, 28);
    move(MISSING, x + 359, 256, 175, 28);
    move(RETRY, x + 541, 256, 145, 28);
    move(SELECTION_INFO, x + 697, 260, width - 697, 25);
    move(LIST, x, 291, width, std::max(90, h - 391));
    move(BAR, x, h - 88, width, 15);
    move(STATUS, x, h - 67, width, 62);
}
void col(int i, const wchar_t *title, int width) {
    LVCOLUMNW c{};
    c.mask = LVCF_TEXT | LVCF_WIDTH;
    c.pszText = const_cast<wchar_t *>(title);
    c.cx = width;
    ListView_InsertColumn(list, i, &c);
}
void update_selection() {
    if (!list || !selection_info)
        return;
    auto count = ListView_GetSelectedCount(list);
    set(selection_info, catalog && rows.empty() ? tr("Brak wyników", "No results")
                                                : tr("Wybrano: ", "Selected: ") + std::to_string(count) +
                                                      " / " + std::to_string(rows.size()));
    EnableWindow(recover, !running && count > 0);
    bool single_folder = false;
    if (count == 1) {
        int i = ListView_GetNextItem(list, -1, LVNI_SELECTED);
        if (i >= 0 && size_t(i) < rows.size()) {
            auto r = rows[i];
            single_folder = r->dir && r->valid && r->used && !r->extension && !r->full.empty();
        }
    }
    EnableWindow(missing, !running && single_folder);
    EnableWindow(retry, !running && !retry_files.empty());
    EnableWindow(all_visible, !running && !rows.empty());
    if (retry)
        SetWindowTextW(
            retry,
            (tr(L"Ponów błędy (", L"Retry failed (") + std::to_wstring(retry_files.size()) + L")").c_str());
}
void fill_combo(HWND combo, std::initializer_list<const wchar_t *> items) {
    int selected = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (auto item : items)
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)item);
    SendMessageW(combo, CB_SETCURSEL, selected >= 0 ? selected : 0, 0);
}
void apply_language() {
    struct Label {
        int id;
        const wchar_t *pl, *en;
    };
    static constexpr Label labels[] = {
        {INTRO, L"NGITECH Recovery  /  źródło tylko do odczytu", L"NGITECH Recovery  /  read-only source"},
        {LABEL_LANGUAGE, L"Język", L"Language"},
        {LABEL_SOURCE, L"Źródło", L"Source"},
        {SRC_VOLUME, L"Dyski…", L"Drives…"},
        {SRC_FOLDER, L"Folder…", L"Folder…"},
        {SRC_FILE, L"Obraz RAW…", L"RAW image…"},
        {LABEL_DEST, L"Cel zapisu", L"Destination"},
        {DEST_FOLDER, L"Wybierz…", L"Browse…"},
        {LABEL_BACKUP, L"Kopia (por.)", L"Backup"},
        {BACKUP_FOLDER, L"Wybierz…", L"Browse…"},
        {LABEL_OFFSET, L"Offset [B]", L"Offset [B]"},
        {VERIFY, L"Weryfikuj SHA-256", L"Verify SHA-256"},
        {REMOTE, L"Potwierdzam niezależny cel SMB", L"Confirm independent SMB destination"},
        {START, L"Uruchom", L"Run"},
        {STOP, L"Zatrzymaj", L"Stop"},
        {OPEN_REPORT, L"Folder raportów", L"Report folder"},
        {LABEL_SEARCH, L"Szukaj MFT", L"Search MFT"},
        {ALL_VISIBLE, L"Zaznacz widoczne", L"Select visible"},
        {RECOVER, L"Odzyskaj zaznaczone", L"Recover selected"},
        {MISSING, L"Odzyskaj braki z kopii", L"Recover missing files"},
    };
    for (const auto &label : labels)
        SetWindowTextW(GetDlgItem(win, label.id), tr(label.pl, label.en));
    SetWindowTextW(pause, running && control && control->paused.load() ? tr(L"Wznów", L"Resume")
                                                                       : tr(L"Wstrzymaj", L"Pause"));
    fill_combo(mode, {tr(L"Analiza NTFS / MFT", L"NTFS / MFT scan"),
                      tr(L"Kopiuj widoczne pliki", L"Copy visible files"),
                      tr(L"Porównaj z kopią", L"Compare with backup"),
                      tr(L"Utwórz obraz sektorowy", L"Create sector image")});
    fill_combo(filter, {tr(L"Wszystkie (także uszkodzone)", L"All (including damaged)"),
                        tr(L"Możliwy odzysk", L"Recovery candidates"), tr(L"Problemy MFT", L"MFT issues"),
                        tr(L"Katalogi", L"Directories"), tr(L"Błędy skanu MFT", L"MFT scan errors"),
                        tr(L"Błędy ostatniego odzysku", L"Last recovery failures")});
    const wchar_t *columns[] = {tr(L"Nazwa pliku / katalogu", L"File / directory name"),
                                tr(L"Status", L"Status"),
                                tr(L"Rozmiar [B]", L"Size [B]"),
                                L"MFT:seq",
                                tr(L"Ścieżka MFT / hipoteza", L"MFT path / hypothesis"),
                                tr(L"Uwagi", L"Details")};
    for (int i = 0; i < (int)std::size(columns); ++i) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT;
        column.pszText = const_cast<wchar_t *>(columns[i]);
        ListView_SetColumn(list, i, &column);
    }
    // Virtual list cells are requested again without dropping the selection,
    // paths, search query or scan results.
    InvalidateRect(list, nullptr, TRUE);
    if (!rows.empty())
        ListView_RedrawItems(list, 0, (int)rows.size() - 1);
    set(status, current_status.get(language));
    update_selection();
}
std::set<std::string> translated_status_matches(const std::wstring &search_term) {
    std::set<std::string> matched;
    auto first = search_term.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos)
        return matched;
    auto q = search_term.substr(first, search_term.find_last_not_of(L" \t\r\n") - first + 1);
    // Translate the fixed set of status codes once per query, not for each MFT
    // record. The original RecordSearch also checks raw codes, paths and notes.
    for (const char *code :
         {"candidate", "candidate-damaged", "unsupported", "damaged", "unreadable", "orphan"}) {
        for (auto locale : {Language::Polish, Language::English}) {
            auto label = wide(record_status(code).get(locale));
            if (q.size() > label.size())
                continue;
            for (size_t i = 0; i + q.size() <= label.size(); ++i) {
                if (CompareStringOrdinal(label.data() + i, (int)q.size(), q.data(), (int)q.size(), TRUE) ==
                    CSTR_EQUAL) {
                    matched.emplace(code);
                    break;
                }
            }
        }
    }
    return matched;
}
void refresh() {
    ListView_SetItemState(list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    rows.clear();
    if (catalog) {
        auto search_term = value(search);
        RecordSearch query(utf8(search_term));
        auto translated_matches = translated_status_matches(search_term);
        auto view = (int)SendMessageW(filter, CB_GETCURSEL, 0, 0);
        std::set<std::pair<u64, unsigned>> failed;
        if (view == 5)
            for (const auto &f : retry_files)
                failed.emplace(f.id, f.seq);
        for (auto &x : catalog->records) {
            auto &r = x.second;
            bool recoverable = r.valid && r.used && !r.extension && r.supported &&
                               (r.id == 5 || r.id >= 16) && !r.full.empty();
            bool problem = r.status == "damaged" || r.status == "unreadable" || r.partial_fixup ||
                           !r.hint_path.empty() ||
                           (r.used && !r.extension && (!r.supported || r.status == "orphan"));
            if ((view == 1 && !recoverable) || (view == 2 && !problem) ||
                (view == 3 && !(r.valid && r.used && !r.extension && r.dir)) ||
                (view == 4 && r.status != "damaged" && r.status != "unreadable" && !r.partial_fixup) ||
                (view == 5 && !failed.count({r.id, r.seq})))
                continue;
            if (translated_matches.count(r.status) || query.matches(r))
                rows.push_back(&r);
        }
    }
    ListView_SetItemCountEx(list, (int)rows.size(), LVSICF_NOINVALIDATEALL);
    InvalidateRect(list, nullptr, TRUE);
    update_selection();
}
void browse(HWND edit, bool folder, const wchar_t *title) {
    IFileDialog *dialog = nullptr;
    auto hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
        return;
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetTitle(title);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                       (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    if (SUCCEEDED(dialog->Show(win))) {
        IShellItem *item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
                SetWindowTextW(edit, p);
                CoTaskMemFree(p);
            }
            item->Release();
        }
    }
    dialog->Release();
}
void busy(bool b) {
    running = b;
    for (int id : {SOURCE,        SRC_FOLDER,  SRC_FILE, SRC_VOLUME, DEST,   DEST_FOLDER, BACKUP,
                   BACKUP_FOLDER, OFFSET,      VERIFY,   REMOTE,     MODE,   START,       RECOVER,
                   OPEN_REPORT,   ALL_VISIBLE, MISSING,  RETRY,      SEARCH, FILTER,      LANGUAGE_SELECTOR})
        EnableWindow(GetDlgItem(win, id), !b);
    EnableWindow(pause, b);
    EnableWindow(stop, b);
    if (!b)
        SetWindowTextW(pause, tr(L"Wstrzymaj", L"Pause"));
    update_selection();
}
u64 parse_offset() {
    auto s = utf8(value(offset));
    if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos)
        throw Error(tr("Offset musi być liczbą bajtów", "Offset must be a byte count"));
    return std::stoull(s);
}
void launch(Action action) {
    if (running)
        return;
    try {
        auto src = fs::path(value(source)), dst = fs::path(value(dest)), bak = fs::path(value(backup));
        int op = (int)SendMessageW(mode, CB_GETCURSEL, 0, 0);
        if (src.empty() || dst.empty())
            throw Error(tr("Wybierz źródło i istniejący katalog docelowy",
                           "Choose a source and an existing destination directory"));
        auto off = parse_offset();
        Options options{SendMessageW(verify, BM_GETCHECK, 0, 0) == BST_CHECKED,
                        SendMessageW(remote, BM_GETCHECK, 0, 0) == BST_CHECKED};
        RecoveryRequest request;
        if (action != Action::Run) {
            if (!catalog || src != scanned_source || off != scanned_offset)
                throw Error(tr("Źródło/offset zmieniono. Wykonaj ponowny skan.",
                               "Source or offset changed. Scan again."));
            if (action == Action::Retry) {
                if (retry_files.empty() || src != retry_source || off != retry_offset ||
                    retry_serial != std::optional<u64>(catalog->geom.serial))
                    throw Error(tr("Brak błędów odzysku z tego źródła do ponowienia.",
                                   "There are no failed recoveries from this source to retry."));
                request.selected = retry_files;
            } else {
                for (int i = ListView_GetNextItem(list, -1, LVNI_SELECTED); i >= 0;
                     i = ListView_GetNextItem(list, i, LVNI_SELECTED)) {
                    if (size_t(i) < rows.size())
                        request.selected.push_back(reference(*rows[i]));
                }
                if (request.selected.empty())
                    throw Error(tr("Zaznacz pliki lub katalogi (Ctrl, Shift, Ctrl+A).",
                                   "Select files or directories (Ctrl, Shift, Ctrl+A)."));
            }
            request.volume_serial = catalog->geom.serial;
            if (action == Action::Missing) {
                if (request.selected.size() != 1 || !request.selected.front().known ||
                    !catalog->records.at(request.selected.front().id).dir)
                    throw Error(tr("Zaznacz dokładnie jeden katalog MFT, którego kopię chcesz porównać.",
                                   "Select exactly one MFT directory to compare with a backup."));
                if (bak.empty())
                    throw Error(tr("W polu Kopia (por.) wskaż istniejącą kopię dokładnie tego katalogu.",
                                   "In Backup, select the existing backup of that exact directory."));
                validate_read_directory(bak);
                request.backup_root = bak;
            }
            op = 4;
        }
        if (op == 2 && bak.empty())
            throw Error(tr("Wybierz folder istniejącej kopii", "Choose an existing backup folder"));
        if (raw_source(src) &&
            MessageBoxW(win,
                        tr(L"Praca na aktywnym urządzeniu nie gwarantuje spójności czasowej. Zalecany jest "
                           L"obraz. Kontynuować odczyt?",
                           L"Reading a live device cannot guarantee consistency over time. An image is "
                           L"recommended. Continue reading?"),
                        tr(L"Źródło live", L"Live source"),
                        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            return;
        validate_destination(src, dst, options.remote_confirm);
        if (op == 2)
            validate_destination(bak, dst, options.remote_confirm);
        std::wstring warning =
            tr(L"Źródło: ", L"Source: ") + src.wstring() +
            tr(L"\nCel (nowy katalog sesji): ", L"\nDestination (new session directory): ") + dst.wstring() +
            tr(L"\n\nBez nadpisywania. ", L"\n\nNo overwriting. ");
        if (options.remote_confirm)
            warning += tr(L"\nPotwierdzasz niezależność fizyczną zasobów SMB. ",
                          L"\nYou are confirming physical independence of the SMB storage. ");
        if (op == 4) {
            warning += tr(L"\nWybrano rekordów: ", L"\nSelected records: ") +
                       std::to_wstring(request.selected.size()) +
                       tr(L". Katalogi obejmują podkatalogi; duplikaty są eliminowane.",
                          L". Directories include subdirectories; duplicates are eliminated.");
            if (request.selected.size() == 1 && request.backup_root.empty()) {
                auto &ref = request.selected.front();
                warning += tr(L"\nObiekt MFT: ", L"\nMFT object: ") + std::to_wstring(ref.id) + L":" +
                           std::to_wstring(ref.seq) + L" " + wide(ref.full);
            }
            if (!request.backup_root.empty())
                warning += tr(L"\nKatalog MFT: ", L"\nMFT directory: ") +
                           wide(request.selected.front().full) +
                           tr(L"\nOdpowiadająca kopia: ", L"\nCorresponding backup: ") +
                           request.backup_root.wstring() +
                           tr(L"\nOdzysk tylko braków i różnego rozmiaru. Identyczny rozmiar nie oznacza "
                              L"identycznej treści.",
                              L"Recover only missing files and files of different sizes. Equal size does not "
                              L"prove equal content.");
        }
        std::error_code ec;
        auto available = fs::space(dst, ec);
        if (ec)
            throw Error(
                tr("Nie można sprawdzić miejsca docelowego: ", "Cannot check destination free space: ") +
                ec.message());
        warning += tr(L"\nWolne miejsce: ", L"\nFree space: ") +
                   std::to_wstring(available.available / (1024ULL * 1024 * 1024)) + L" GiB.";
        warning += tr(L"\nRozpocząć?", L"\nStart?");
        if (MessageBoxW(win, warning.c_str(), tr(L"Potwierdź zadanie", L"Confirm task"),
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        control = std::make_shared<Control>();
        auto c = control;
        c->progress = [last = std::chrono::steady_clock::time_point{}](const Progress &p) mutable {
            auto now = std::chrono::steady_clock::now();
            if (now - last < std::chrono::milliseconds(150) && p.done != p.total)
                return;
            last = now;
            auto data = new Progress(p);
            if (!PostMessageW(win, WM_PROGRESS, 0, (LPARAM)data))
                delete data;
        };
        busy(true);
        progress_phase.clear();
        SendMessageW(bar, PBM_SETPOS, 0, 0);
        set_status(tx("Uruchamianie zadania…", "Starting task…"));
        worker = std::thread([=] {
            auto f = new Finished();
            try {
                JobResult r;
                if (op == 0) {
                    auto rd = open_ntfs_reader(src);
                    Ntfs n(*rd, off);
                    auto cat = std::make_shared<Catalog>(n.scan(*c));
                    auto sess = session_directory(src, dst, options.remote_confirm, "NGI-Scan");
                    catalog_csv(*cat, sess / "catalog.csv");
                    catalog_csv(*cat, sess / "mft-errors.csv", true);
                    catalog_summary(*cat, src, sess / "scan-summary.json");
                    f->scanned = cat;
                    f->src = src;
                    f->offset = off;
                    f->report = sess;
                    f->message = tx("Skan zakończony: ", "Scan complete: ") + std::to_string(cat->scanned) +
                                 tx(" rekordów; nieczytelne: ", " records; unreadable: ") +
                                 std::to_string(cat->unreadable) + tx(", uszkodzone: ", ", damaged: ") +
                                 std::to_string(cat->damaged) + tx(". Katalog: ", ". Directory: ") +
                                 pathstr(sess);
                } else {
                    if (op == 1)
                        r = copy_tree(src, dst, options, *c);
                    else if (op == 2)
                        r = compare_tree(src, bak, dst, options, *c);
                    else if (op == 3)
                        r = image_source(src, dst, options, *c);
                    else if (op == 4)
                        r = recover_selection(src, dst, off, request, options, *c);
                    else
                        throw Error("Choose task mode");
                    f->report = r.session;
                    f->message = tx("Zakończono: OK=", "Completed: OK=") + std::to_string(r.ok) +
                                 tx(", błędy operacji=", ", operation errors=") + std::to_string(r.errors) +
                                 tx(", pominięte=", ", skipped=") + std::to_string(r.skipped);
                    if (op == 4) {
                        f->recovery_complete = true;
                        f->failed_files = std::move(r.failed_files);
                        f->src = src;
                        f->offset = off;
                        f->serial = request.volume_serial;
                        f->message += tx(", w kopii (rozmiar)=", ", in backup (size)=") +
                                      std::to_string(r.already_present) +
                                      tx("\r\nMFT cały dysk: uszkodzone=", "\r\nEntire disk MFT: damaged=") +
                                      std::to_string(r.mft_damaged) + tx(", nieczytelne=", ", unreadable=") +
                                      std::to_string(r.mft_unreadable);
                    }
                    f->message += "\r\n" + pathstr(r.session);
                }
            } catch (const Cancelled &) {
                f->message = tx("Przerwano. Pliki częściowe i raport pozostają w katalogu sesji.",
                                "Cancelled. Partial files and reports remain in the session directory.");
            } catch (const std::exception &e) {
                f->message = tx("Błąd: ", "Error: ") + diagnostic(e.what()) +
                             tx(". Sprawdź najnowszy katalog sesji w celu.",
                                ". Check the latest session directory in the destination.");
            }
            if (!PostMessageW(win, WM_DONE, 0, (LPARAM)f))
                delete f;
        });
    } catch (const std::exception &e) {
        show_error(e.what(), tr(L"Nie można rozpocząć", L"Unable to start"));
    }
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        win = h;
        font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Segoe UI");
        heading = CreateFontW(-23, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                              CLEARTYPE_QUALITY, 0, L"Segoe UI");
        auto intro = ctrl(L"STATIC", L"", 0, INTRO);
        SendMessageW(intro, WM_SETFONT, (WPARAM)heading, TRUE);
        ctrl(L"STATIC", L"", 0, LABEL_LANGUAGE);
        language_selector = ctrl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP, LANGUAGE_SELECTOR);
        SendMessageW(language_selector, CB_ADDSTRING, 0, (LPARAM)L"Polski");
        SendMessageW(language_selector, CB_ADDSTRING, 0, (LPARAM)L"English");
        SendMessageW(language_selector, CB_SETCURSEL, language == Language::Polish ? 0 : 1, 0);
        ctrl(L"STATIC", L"", 0, LABEL_SOURCE);
        source = ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, SOURCE, WS_EX_CLIENTEDGE);
        ctrl(L"BUTTON", L"", WS_TABSTOP, SRC_VOLUME);
        ctrl(L"BUTTON", L"", WS_TABSTOP, SRC_FOLDER);
        ctrl(L"BUTTON", L"", WS_TABSTOP, SRC_FILE);
        ctrl(L"STATIC", L"", 0, LABEL_DEST);
        dest = ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, DEST, WS_EX_CLIENTEDGE);
        ctrl(L"BUTTON", L"", WS_TABSTOP, DEST_FOLDER);
        ctrl(L"STATIC", L"", 0, LABEL_BACKUP);
        backup = ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, BACKUP, WS_EX_CLIENTEDGE);
        ctrl(L"BUTTON", L"", WS_TABSTOP, BACKUP_FOLDER);
        ctrl(L"STATIC", L"", 0, LABEL_OFFSET);
        offset = ctrl(L"EDIT", L"0", ES_NUMBER | WS_TABSTOP, OFFSET, WS_EX_CLIENTEDGE);
        verify = ctrl(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, VERIFY);
        SendMessageW(verify, BM_SETCHECK, BST_CHECKED, 0);
        remote = ctrl(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, REMOTE);
        mode = ctrl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP, MODE);
        start = ctrl(L"BUTTON", L"", BS_DEFPUSHBUTTON | WS_TABSTOP, START);
        pause = ctrl(L"BUTTON", L"", WS_TABSTOP, PAUSE);
        stop = ctrl(L"BUTTON", L"", WS_TABSTOP, STOP);
        open_report = ctrl(L"BUTTON", L"", WS_TABSTOP, OPEN_REPORT);
        ctrl(L"STATIC", L"", 0, LABEL_SEARCH);
        search = ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, SEARCH, WS_EX_CLIENTEDGE);
        filter = ctrl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP, FILTER);
        all_visible = ctrl(L"BUTTON", L"", WS_TABSTOP, ALL_VISIBLE);
        recover = ctrl(L"BUTTON", L"", WS_TABSTOP, RECOVER);
        missing = ctrl(L"BUTTON", L"", WS_TABSTOP, MISSING);
        retry = ctrl(L"BUTTON", L"", WS_TABSTOP, RETRY);
        selection_info = ctrl(L"STATIC", L"", 0, SELECTION_INFO);
        list = ctrl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | WS_TABSTOP, LIST,
                    WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(list,
                                          LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
        col(0, L"", 245);
        col(1, L"", 185);
        col(2, L"", 110);
        col(3, L"", 100);
        col(4, L"", 460);
        col(5, L"", 430);
        bar = ctrl(PROGRESS_CLASSW, L"", PBS_SMOOTH, BAR);
        SendMessageW(bar, PBM_SETRANGE32, 0, 1000);
        status = ctrl(L"STATIC", L"", 0, STATUS);
        apply_language();
        busy(false);
        return 0;
    }
    case WM_SIZE:
        layout(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_GETMINMAXINFO: {
        auto p = (MINMAXINFO *)lp;
        p->ptMinTrackSize = {1000, 600};
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case LANGUAGE_SELECTOR:
            if (HIWORD(wp) == CBN_SELCHANGE && !running) {
                int selected = (int)SendMessageW(language_selector, CB_GETCURSEL, 0, 0);
                if (selected == 0 || selected == 1) {
                    language = selected == 0 ? Language::Polish : Language::English;
                    apply_language();
                    if (!write_language())
                        MessageBoxW(win,
                                    tr(L"Język zmieniono, ale nie można zapisać ustawienia dla następnego "
                                       L"uruchomienia.",
                                       L"Language changed, but the preference could not be saved for the "
                                       L"next launch."),
                                    tr(L"Ustawienia", L"Settings"), MB_OK | MB_ICONWARNING);
                }
            }
            break;
        case SRC_VOLUME: {
            HMENU menu = CreatePopupMenu();
            DWORD mask = GetLogicalDrives();
            for (int i = 0; i < 26; ++i) {
                if (!(mask & (1u << i)))
                    continue;
                wchar_t root[] = {wchar_t(L'A' + i), L':', L'\\', 0};
                UINT t = GetDriveTypeW(root);
                if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE)
                    continue;
                wchar_t label[128]{}, fsname[32]{};
                GetVolumeInformationW(root, label, 128, nullptr, nullptr, nullptr, fsname, 32);
                std::wstring text = std::wstring(root) + L"  " + label + L"  " + fsname;
                AppendMenuW(menu, MF_STRING, 1000 + i, text.c_str());
            }
            RECT rect{};
            GetWindowRect(GetDlgItem(win, SRC_VOLUME), &rect);
            int choice = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, rect.left, rect.bottom, 0,
                                             win, nullptr);
            DestroyMenu(menu);
            if (choice >= 1000 && choice < 1026) {
                wchar_t letter[] = {wchar_t(L'A' + choice - 1000), L':', 0};
                SetWindowTextW(source, letter);
            }
            break;
        }
        case SRC_FOLDER:
            browse(source, true, tr(L"Wybierz folder źródłowy", L"Choose source folder"));
            break;
        case SRC_FILE:
            browse(source, false, tr(L"Wybierz obraz RAW", L"Choose RAW image"));
            break;
        case DEST_FOLDER:
            browse(dest, true, tr(L"Wybierz katalog docelowy", L"Choose destination directory"));
            break;
        case BACKUP_FOLDER:
            browse(backup, true, tr(L"Wybierz folder kopii", L"Choose backup folder"));
            break;
        case START:
            launch(Action::Run);
            break;
        case RECOVER:
            launch(Action::Selection);
            break;
        case ALL_VISIBLE:
            if (!running && !rows.empty()) {
                ListView_SetItemState(list, -1, LVIS_SELECTED, LVIS_SELECTED);
                update_selection();
                SetFocus(list);
            }
            break;
        case MISSING:
            launch(Action::Missing);
            break;
        case RETRY:
            launch(Action::Retry);
            break;
        case FILTER:
            if (HIWORD(wp) == CBN_SELCHANGE)
                refresh();
            break;
        case PAUSE:
            if (control) {
                control->paused = !control->paused.load();
                SetWindowTextW(pause, control->paused ? tr(L"Wznów", L"Resume") : tr(L"Wstrzymaj", L"Pause"));
            }
            break;
        case STOP:
            if (control)
                control->stop = true;
            break;
        case SEARCH:
            if (HIWORD(wp) == EN_CHANGE) {
                // Starting a search must not silently inherit a restrictive filter.
                SendMessageW(filter, CB_SETCURSEL, 0, 0);
                refresh();
            }
            break;
        case OPEN_REPORT:
            if (!report_path.empty())
                ShellExecuteW(h, L"open", report_path.c_str(), nullptr, nullptr, SW_SHOWDEFAULT);
            break;
        }
        return 0;
    case WM_NOTIFY: {
        auto *nm = (NMHDR *)lp;
        if (nm->idFrom == LIST && (nm->code == LVN_ITEMCHANGED || nm->code == LVN_ODSTATECHANGED))
            update_selection();
        if (nm->idFrom == LIST && nm->code == LVN_KEYDOWN) {
            auto *key = (NMLVKEYDOWN *)lp;
            if (!running && key->wVKey == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                ListView_SetItemState(list, -1, LVIS_SELECTED, LVIS_SELECTED);
                update_selection();
            }
        }
        if (nm->idFrom == LIST && nm->code == LVN_GETDISPINFOW) {
            auto *info = (NMLVDISPINFOW *)lp;
            int i = info->item.iItem;
            if (i >= 0 && size_t(i) < rows.size() && (info->item.mask & LVIF_TEXT)) {
                auto r = rows[i];
                std::string s;
                switch (info->item.iSubItem) {
                case 0:
                    if (r->full.empty() && !r->hint_path.empty())
                        s = "? " + r->hint_path.substr(r->hint_path.find_last_of('/') + 1);
                    else if (r->full.empty())
                        s = "[MFT " + std::to_string(r->id) + "]";
                    else if (r->full == "/")
                        s = "/";
                    else
                        s = r->full.substr(r->full.find_last_of('/') + 1);
                    if (r->dir)
                        s = tr("[K] ", "[D] ") + s;
                    break;
                case 1:
                    s = record_status(r->status).get(language) + (r->partial_fixup ? " *" : "") +
                        (r->dir ? tr(" / kat.", " / dir") : "");
                    break;
                case 2:
                    s = r->dir || !r->valid ? "—" : std::to_string(r->data.size);
                    break;
                case 3:
                    s = std::to_string(r->id) + ":" + std::to_string(r->seq);
                    break;
                case 4:
                    s = r->full;
                    if (!r->hint_path.empty())
                        s = tr("[HIPOTEZA] ", "[HYPOTHESIS] ") + r->hint_path + (s.empty() ? "" : " | " + s);
                    break;
                default:
                    s = diagnostic(r->issue).get(language);
                    if (!r->hint_path.empty()) {
                        if (!s.empty())
                            s += " | ";
                        s += tr("Ścieżka hipotetyczna; nie jest używana do zapisu",
                                "Hypothetical path; not used for writing");
                    }
                }
                try {
                    auto w = wide(s);
                    if (info->item.pszText && info->item.cchTextMax > 0)
                        lstrcpynW(info->item.pszText, w.c_str(), info->item.cchTextMax);
                } catch (...) {
                }
            }
        }
        return 0;
    }
    case WM_PROGRESS: {
        std::unique_ptr<Progress> p((Progress *)lp);
        if (p->total)
            SendMessageW(bar, PBM_SETPOS, (WPARAM)std::min<long double>(1000, 1000.0L * p->done / p->total),
                         0);
        auto now = std::chrono::steady_clock::now();
        if (progress_phase != p->phase) {
            progress_phase = p->phase;
            progress_start = now;
        }
        auto seconds = std::chrono::duration<double>(now - progress_start).count();
        std::ostringstream metrics;
        if (seconds > 1.0 && p->done && p->total > p->done &&
            (p->phase == "Copy" || p->phase == "Restore" || p->phase == "Image")) {
            auto speed = p->done / seconds;
            metrics << " | ~" << std::fixed << std::setprecision(1) << speed / (1024 * 1024)
                    << " MiB/s | ETA ~" << std::setprecision(0) << (p->total - p->done) / speed / 60
                    << " min";
        }
        set_status(phase(p->phase) + " | " + std::to_string(p->done) + " / " + std::to_string(p->total) +
                   " | OK " + std::to_string(p->ok) + tx(" | błędy ", " | errors ") +
                   std::to_string(p->errors) + metrics.str() + "\r\n" + p->item);
        return 0;
    }
    case WM_DONE: {
        std::unique_ptr<Finished> f((Finished *)lp);
        if (worker.joinable())
            worker.join();
        busy(false);
        if (f->scanned) {
            rows.clear();
            ListView_SetItemCountEx(list, 0, 0);
            catalog = f->scanned;
            scanned_source = f->src;
            scanned_offset = f->offset;
            retry_files.clear();
            SendMessageW(filter, CB_SETCURSEL, 0, 0);
            refresh();
        }
        if (f->recovery_complete) {
            retry_files = std::move(f->failed_files);
            retry_source = f->src;
            retry_offset = f->offset;
            retry_serial = f->serial;
            if (SendMessageW(filter, CB_GETCURSEL, 0, 0) == 5)
                refresh();
        }
        update_selection();
        if (!f->report.empty())
            report_path = f->report;
        set_status(std::move(f->message));
        if (closing)
            DestroyWindow(h);
        return 0;
    }
    case WM_CLOSE:
        if (running) {
            if (MessageBoxW(h,
                            tr(L"Zatrzymać zadanie i zamknąć po zakończeniu bieżącego odczytu?",
                               L"Stop the task and close after the current read completes?"),
                            tr(L"Zamknij", L"Close"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                closing = true;
                control->stop = true;
            }
            return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        DeleteObject(font);
        DeleteObject(heading);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    language = read_language();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX c{sizeof(c), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&c);
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = proc;
    wc.lpszClassName = L"NGITECHRecovery";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    auto title = wide(std::string("NGITECH Recovery ") + NGI_VERSION);
    auto w = CreateWindowW(wc.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                           1180, 720, nullptr, nullptr, instance, nullptr);
    if (!w) {
        CoUninitialize();
        return 1;
    }
    ShowWindow(w, show);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(w, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    CoUninitialize();
    return 0;
}
