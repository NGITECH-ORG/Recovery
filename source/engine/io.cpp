#include "recovery.hpp"
#include <algorithm>
#include <array>
#include <codecvt>
#include <cstring>
#include <cwctype>
#include <cstddef>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <random>
#include <set>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>
#include <winnetwk.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <CommonCrypto/CommonDigest.h>
#include <cerrno>
#endif
namespace ngi {
std::string utf8(const std::wstring &s) {
#ifdef _WIN32
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0, nullptr,
                                nullptr);
    if (!n)
        throw Error("Invalid Unicode");
    std::string r(n, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), (int)s.size(), r.data(), n, nullptr,
                        nullptr);
    return r;
#else
    return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.to_bytes(s);
#endif
}
std::wstring wide(const std::string &s) {
#ifdef _WIN32
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    if (!n)
        throw Error("Invalid UTF-8");
    std::wstring r(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), r.data(), n);
    return r;
#else
    return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.from_bytes(s);
#endif
}
std::string pathstr(const fs::path &p) {
    return p.u8string();
}
fs::path path(const std::string &s) {
    return fs::u8path(s);
}
std::string json(const std::string &s) {
    std::ostringstream o;
    o << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\')
            o << '\\' << char(c);
        else if (c < 32)
            o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(c) << std::dec;
        else
            o << char(c);
    }
    o << '"';
    return o.str();
}
std::string csv(const std::string &s) { // neutralize spreadsheet formulas; preserve exact path in JSONL
    std::string r = "\"";
    if (!s.empty() &&
        (s[0] == '=' || s[0] == '+' || s[0] == '-' || s[0] == '@' || s[0] == '\t' || s[0] == '\r'))
        r += '\'';
    for (char c : s) {
        if (c == '"')
            r += '"';
        r += c;
    }
    return r + '"';
}
u64 checked_add(u64 a, u64 b) {
    if (b > ~u64(0) - a)
        throw Error("Integer overflow");
    return a + b;
}
u64 checked_mul(u64 a, u64 b) {
    if (a && b > ~u64(0) / a)
        throw Error("Integer overflow");
    return a * b;
}
void Control::check() const {
    while (paused && !stop)
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
    if (stop)
        throw Cancelled();
}
void Control::emit(const Progress &p) const {
    if (progress)
        progress(p);
}
#ifdef _WIN32
static Error winerr(const std::string &msg) {
    return Error(msg + " (Win32 " + std::to_string(GetLastError()) + ")");
}
struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE x = INVALID_HANDLE_VALUE) : h(x) {}
    ~Handle() {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    Handle(const Handle &) = delete;
};
static std::wstring lower(std::wstring s) {
    for (auto &c : s)
        c = std::towlower(c);
    return s;
}
static bool driveletter(const std::wstring &s) {
    return s.size() == 2 && ((s[0] >= L'A' && s[0] <= L'Z') || (s[0] >= L'a' && s[0] <= L'z')) &&
           s[1] == L':';
}
static std::wstring device(const fs::path &p) {
    auto s = p.wstring();
    if (driveletter(s))
        return L"\\\\.\\" + s;
    if (s.rfind(L"\\\\.\\", 0) != 0)
        return {};
    s = s.substr(4);
    if (driveletter(s))
        return L"\\\\.\\" + s;
    auto k = lower(s);
    const std::wstring prefix = L"physicaldrive";
    if (k.rfind(prefix, 0) == 0 && k.size() > prefix.size() && k.size() < prefix.size() + 10 &&
        std::all_of(k.begin() + prefix.size(), k.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
        return L"\\\\.\\" + s;
    throw Error("Unsupported raw device path");
}
bool raw_source(const fs::path &p) {
    return !device(p).empty();
}
static void reject_namespace(const fs::path &p) {
    auto s = p.wstring();
    if (!p.is_absolute())
        throw Error("An absolute Windows path is required");
    for (const auto &part : p)
        if (part == L".." || part == L".")
            throw Error("Relative path segments not accepted");
    if (s.rfind(L"\\\\.\\", 0) == 0 || s.rfind(L"\\\\?\\", 0) == 0 || s.rfind(L"\\??\\", 0) == 0)
        throw Error("Device namespaces forbidden for ordinary paths");
    if (s.find(L':', 2) != std::wstring::npos)
        throw Error("Alternate streams not accepted as paths");
}
bool is_reparse(const fs::path &p) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) {
        Handle h(CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                             OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                             nullptr));
        BY_HANDLE_FILE_INFORMATION info{};
        if (h.h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(h.h, &info))
            throw winerr("Cannot inspect path: " + pathstr(p));
        a = info.dwFileAttributes;
    }
    return (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}
static void no_reparse_chain(const fs::path &p) {
    reject_namespace(p);
    auto absolute = fs::absolute(p).lexically_normal();
    auto native = absolute.wstring();
    std::wstring share;
    if (native.rfind(L"\\\\", 0) == 0) {
        auto sep = native.find(L'\\', 2);
        if (sep == std::wstring::npos)
            throw Error("UNC must identify a share");
        auto end = native.find(L'\\', sep + 1);
        share = native.substr(0, end);
        if (share.size() <= sep + 1)
            throw Error("UNC must identify a share");
    }
    for (auto q = absolute; !q.empty();) {
        if (is_reparse(q))
            throw Error("Reparse point rejected: " + pathstr(q));
        if (!share.empty() &&
            (lower(q.wstring()) == lower(share) || lower(q.wstring()) == lower(share + L"\\")))
            break;
        auto parent = q.parent_path();
        if (parent == q)
            break;
        q = parent;
    }
}
class PlatformReader : public Reader {
    Handle handle;
    u64 length = 0;
    bool israw = false;
    size_t sector = 512;

  public:
    explicit PlatformReader(const fs::path &p)
        : handle([&]() {
              auto d = device(p);
              bool raw = !d.empty();
              if (!raw) {
                  no_reparse_chain(p);
                  if (!fs::is_regular_file(p))
                      throw Error("Source must be a regular image/file");
              }
              auto h = CreateFileW(raw ? d.c_str() : p.c_str(), GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
              if (h == INVALID_HANDLE_VALUE)
                  throw winerr("Read-only open failed");
              return h;
          }()) {
        // Member initialization occurs before the body; determine raw mode again.
        israw = raw_source(p);
        if (israw) {
            GET_LENGTH_INFORMATION l{};
            DWORD n;
            if (!DeviceIoControl(handle.h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &l, sizeof(l), &n,
                                 nullptr) ||
                l.Length.QuadPart <= 0)
                throw winerr("Cannot determine device length");
            length = l.Length.QuadPart;
            DISK_GEOMETRY g{};
            if (!DeviceIoControl(handle.h, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &g, sizeof(g), &n,
                                 nullptr))
                throw winerr("Cannot determine sector size");
            sector = g.BytesPerSector;
            if (sector < 512 || sector > 65536 || (sector & (sector - 1)) || length % sector)
                throw Error("Unsupported device sector geometry");
        } else {
            LARGE_INTEGER l;
            if (!GetFileSizeEx(handle.h, &l) || l.QuadPart < 0)
                throw winerr("Cannot determine file length");
            length = l.QuadPart;
        }
    }
    u64 size() const override {
        return length;
    }
    bool raw() const override {
        return israw;
    }
    void read(u64 off, void *out, size_t len) override {
        if (off > length || len > length - off)
            throw Error("Read beyond source");
        auto *dest = (unsigned char *)out;
        while (len) {
            auto take = std::min<size_t>(len, 1024 * 1024);
            u64 start = israw ? off - off % sector : off;
            auto skip = size_t(off - start);
            size_t n = israw ? ((skip + take + sector - 1) / sector) * sector : take;
            void *buf = israw ? VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : dest;
            if (!buf)
                throw winerr("Allocation");
            LARGE_INTEGER pos;
            pos.QuadPart = start;
            DWORD got = 0;
            bool ok = SetFilePointerEx(handle.h, pos, nullptr, FILE_BEGIN) &&
                      ReadFile(handle.h, buf, (DWORD)n, &got, nullptr) && got == n;
            if (ok && israw)
                std::memcpy(dest, (char *)buf + skip, take);
            if (israw)
                VirtualFree(buf, 0, MEM_RELEASE);
            if (!ok)
                throw winerr("Read failed at " + std::to_string(off));
            off += take;
            dest += take;
            len -= take;
        }
    }
};
static std::wstring final_path(const fs::path &p, DWORD mode) {
    Handle h(CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (h.h == INVALID_HANDLE_VALUE)
        throw winerr("Cannot identify path");
    std::vector<wchar_t> b(32768);
    DWORD n = GetFinalPathNameByHandleW(h.h, b.data(), (DWORD)b.size(), mode);
    if (!n || n >= b.size())
        throw winerr("Cannot resolve volume identity");
    return {b.data(), n};
}
static std::set<DWORD> disk_extents(const std::wstring &dev) {
    auto v = lower(dev);
    if (v.rfind(L"\\\\.\\physicaldrive", 0) == 0)
        return {DWORD(std::stoul(v.substr(17)))};
    Handle h(CreateFileW(dev.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, 0, nullptr));
    if (h.h == INVALID_HANDLE_VALUE)
        throw winerr("Cannot identify device");
    std::vector<unsigned char> b(65536);
    DWORD n = 0;
    if (!DeviceIoControl(h.h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, b.data(), (DWORD)b.size(), &n,
                         nullptr))
        throw winerr("Cannot determine physical disk extents");
    auto *e = reinterpret_cast<VOLUME_DISK_EXTENTS *>(b.data());
    if (n < offsetof(VOLUME_DISK_EXTENTS, Extents) || !e->NumberOfDiskExtents ||
        e->NumberOfDiskExtents > (n - size_t(offsetof(VOLUME_DISK_EXTENTS, Extents))) / sizeof(DISK_EXTENT))
        throw Error("Invalid disk extent response");
    std::set<DWORD> r;
    for (DWORD i = 0; i < e->NumberOfDiskExtents; ++i)
        r.insert(e->Extents[i].DiskNumber);
    return r;
}
struct Identity {
    std::set<DWORD> disks;
    std::wstring unc;
};
static Identity identity(const fs::path &p) {
    if (raw_source(p)) {
        return {disk_extents(device(p)), {}};
    }
    no_reparse_chain(p);
    auto f = final_path(p, VOLUME_NAME_DOS);
    auto l = lower(f);
    if (l.rfind(L"\\\\?\\unc\\", 0) == 0) {
        auto slash = l.find(L'\\', 8);
        if (slash == std::wstring::npos)
            throw Error("Invalid UNC identity");
        auto end = l.find(L'\\', slash + 1);
        return {{}, l.substr(0, end)};
    }
    if (l.rfind(L"\\\\?\\", 0) == 0 && l.size() > 6 && l[5] == L':') {
        auto root = l.substr(4, 3);
        if (GetDriveTypeW(root.c_str()) == DRIVE_REMOTE) {
            std::vector<unsigned char> b(65536);
            DWORD n = (DWORD)b.size();
            if (WNetGetUniversalNameW(f.substr(4).c_str(), UNIVERSAL_NAME_INFO_LEVEL, b.data(), &n) !=
                NO_ERROR)
                throw Error("Cannot resolve mapped network drive");
            auto unc = lower(((UNIVERSAL_NAME_INFOW *)b.data())->lpUniversalName);
            auto a = unc.find(L'\\', 2);
            if (a == std::wstring::npos)
                throw Error("Invalid mapped share");
            return {{}, unc.substr(0, unc.find(L'\\', a + 1))};
        }
    }
    auto g = final_path(p, VOLUME_NAME_GUID);
    auto e = g.find(L'}');
    if (g.rfind(L"\\\\?\\Volume{", 0) != 0 || e == std::wstring::npos)
        throw Error("Unresolved local volume");
    return {disk_extents(g.substr(0, e + 1)), {}};
}
void validate_read_directory(const fs::path &p) {
    no_reparse_chain(p);
    if (!fs::is_directory(p))
        throw Error("Backup root must be an existing directory");
}
void validate_destination(const fs::path &src, const fs::path &dst, bool confirm) {
    if (raw_source(dst) || !fs::is_directory(dst))
        throw Error("Destination must be an existing ordinary directory");
    auto a = identity(src), b = identity(dst);
    if (!a.unc.empty() && !b.unc.empty() && a.unc == b.unc)
        throw Error("Source and target use the same network share");
    if (!a.unc.empty() || !b.unc.empty()) {
        if (!confirm)
            throw Error("Remote storage independence must be explicitly confirmed");
    } else {
        for (auto d : a.disks)
            if (b.disks.count(d))
                throw Error("BLOCKED: destination shares a physical disk with source");
        if (a.disks.empty() || b.disks.empty())
            throw Error("Cannot prove destination independence");
    }
}
struct Output::Impl {
    Handle h;
    explicit Impl(const fs::path &p)
        : h(CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)) {
        if (h.h == INVALID_HANDLE_VALUE)
            throw winerr("Exclusive output create failed: " + pathstr(p));
    }
};
Output::Output(const fs::path &p) : p(new Impl(p)) {}
Output::~Output() = default;
void Output::write(const void *buf, size_t len) {
    if (!p || p->h.h == INVALID_HANDLE_VALUE)
        throw Error("Output closed");
    auto d = (const char *)buf;
    while (len) {
        DWORD n = (DWORD)std::min<size_t>(len, 1024 * 1024), got = 0;
        if (!WriteFile(p->h.h, d, n, &got, nullptr) || got != n)
            throw winerr("Destination write failed");
        d += n;
        len -= n;
    }
}
void Output::flush() {
    if (!FlushFileBuffers(p->h.h))
        throw winerr("Destination flush failed");
}
void Output::close() {
    if (p->h.h != INVALID_HANDLE_VALUE) {
        HANDLE h = p->h.h;
        p->h.h = INVALID_HANDLE_VALUE;
        if (!CloseHandle(h))
            throw winerr("Close failed");
    }
}
void publish(const fs::path &a, const fs::path &b) {
    if (!MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_WRITE_THROUGH))
        throw winerr("Publish failed (no overwrite)");
}
struct Hash::Impl {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    Bytes object;
    bool done = false;
    ~Impl() {
        if (hash)
            BCryptDestroyHash(hash);
        if (alg)
            BCryptCloseAlgorithmProvider(alg, 0);
    }
};
Hash::Hash() : p(new Impl) {
    if (BCryptOpenAlgorithmProvider(&p->alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw Error("SHA256 unavailable");
    DWORD n = 0, res = 0;
    if (BCryptGetProperty(p->alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&n, sizeof(n), &res, 0) < 0)
        throw Error("SHA256 init failed");
    p->object.resize(n);
    if (BCryptCreateHash(p->alg, &p->hash, p->object.data(), n, nullptr, 0, 0) < 0)
        throw Error("SHA256 create failed");
}
void Hash::add(const void *d, size_t n) {
    if (p->done)
        throw Error("Hash closed");
    auto b = (const unsigned char *)d;
    while (n) {
        ULONG k = (ULONG)std::min<size_t>(n, 1024 * 1024);
        if (BCryptHashData(p->hash, const_cast<PUCHAR>(b), k, 0) < 0)
            throw Error("SHA256 failed");
        b += k;
        n -= k;
    }
}
#else
bool raw_source(const fs::path &) {
    return false;
}
bool is_reparse(const fs::path &p) {
    return fs::is_symlink(fs::symlink_status(p));
}
class PlatformReader : public Reader {
    int fd = -1;
    u64 length = 0;

  public:
    explicit PlatformReader(const fs::path &p) {
        fd = ::open(p.c_str(), O_RDONLY | O_NOFOLLOW);
        if (fd < 0)
            throw Error("Read-only open failed: " + pathstr(p));
        struct stat st{};
        if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
            close(fd);
            fd = -1;
            throw Error("Regular images/files only on test host");
        }
        length = st.st_size;
    }
    ~PlatformReader() {
        if (fd >= 0)
            close(fd);
    }
    u64 size() const override {
        return length;
    }
    bool raw() const override {
        return false;
    }
    void read(u64 off, void *out, size_t len) override {
        if (off > length || len > length - off)
            throw Error("Read beyond source");
        auto d = (char *)out;
        while (len) {
            auto n = pread(fd, d, std::min<size_t>(len, 1024 * 1024), off);
            if (n <= 0)
                throw Error("Read failed at " + std::to_string(off));
            off += n;
            d += n;
            len -= n;
        }
    }
};
void validate_read_directory(const fs::path &p) {
    if (!fs::is_directory(p))
        throw Error("Backup root must be an existing directory");
    for (auto q = fs::absolute(p); !q.empty();) {
        if (is_reparse(q))
            throw Error("Reparse/symlink backup root rejected");
        auto parent = q.parent_path();
        if (parent == q)
            break;
        q = parent;
    }
}
void validate_destination(const fs::path &s, const fs::path &d, bool) {
    if (!fs::is_directory(d))
        throw Error("Destination must be existing directory");
    auto a = fs::canonical(s), b = fs::canonical(d);
    auto x = pathstr(a), y = pathstr(b);
    if (x == y || y.rfind(x + "/", 0) == 0 || x.rfind(y + "/", 0) == 0)
        throw Error("Overlapping test destinations");
    for (auto q = fs::absolute(d); q != q.root_path(); q = q.parent_path())
        if (is_reparse(q))
            throw Error("Symlink target rejected");
}
struct Output::Impl {
    int fd = -1;
    explicit Impl(const fs::path &p) : fd(::open(p.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600)) {
        if (fd < 0)
            throw Error("Exclusive output failed: " + pathstr(p));
    }
    ~Impl() {
        if (fd >= 0)
            ::close(fd);
    }
};
Output::Output(const fs::path &p) : p(new Impl(p)) {}
Output::~Output() = default;
void Output::write(const void *d, size_t n) {
    auto b = (const char *)d;
    while (n) {
        auto k = ::write(p->fd, b, std::min<size_t>(n, 1024 * 1024));
        if (k <= 0)
            throw Error("Output write failed");
        b += k;
        n -= k;
    }
}
void Output::flush() {
    if (fsync(p->fd))
        throw Error("Flush failed");
}
void Output::close() {
    if (p->fd >= 0) {
        int fd = p->fd;
        p->fd = -1;
        if (::close(fd))
            throw Error("Close failed");
    }
}
void publish(const fs::path &a, const fs::path &b) {
    if (link(a.c_str(), b.c_str()))
        throw Error("Publish failed (no overwrite)");
    if (unlink(a.c_str()))
        throw Error("Partial unlink failed");
}
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
struct Hash::Impl {
    CC_SHA256_CTX hash;
    bool done = false;
};
Hash::Hash() : p(new Impl) {
    CC_SHA256_Init(&p->hash);
}
void Hash::add(const void *d, size_t n) {
    if (p->done)
        throw Error("Hash closed");
    auto b = (const char *)d;
    while (n) {
        auto k = std::min<size_t>(n, 1024 * 1024);
        CC_SHA256_Update(&p->hash, b, (CC_LONG)k);
        b += k;
        n -= k;
    }
}
#endif
Hash::~Hash() = default;
std::string Hash::finish() {
    if (p->done)
        throw Error("Hash closed");
    p->done = true;
    unsigned char d[32];
#ifdef _WIN32
    if (BCryptFinishHash(p->hash, d, 32, 0) < 0)
        throw Error("SHA256 finish failed");
#else
    CC_SHA256_Final(d, &p->hash);
#endif
    std::ostringstream o;
    for (auto b : d)
        o << std::hex << std::setfill('0') << std::setw(2) << int(b);
    return o.str();
}
#ifndef _WIN32
#pragma clang diagnostic pop
#endif
std::unique_ptr<Reader> open_reader(const fs::path &p) {
    return std::make_unique<PlatformReader>(p);
}
std::unique_ptr<Reader> open_ntfs_reader(const fs::path &p) {
    if (!raw_source(p)) {
        auto name = pathstr(p.filename());
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (name.find(".incomplete.raw") != std::string::npos || name.find(".partial") != std::string::npos)
            throw Error("Incomplete NGITECH images are not accepted for NTFS recovery");
    }
    return open_reader(p);
}
std::string hash_file(const fs::path &p, const Control &c) {
    auto r = open_reader(p);
    Hash h;
    Bytes b(1024 * 1024);
    for (u64 off = 0; off < r->size();) {
        c.check();
        auto n = (size_t)std::min<u64>(b.size(), r->size() - off);
        r->read(off, b.data(), n);
        h.add(b.data(), n);
        off += n;
    }
    return h.finish();
}
fs::path session_directory(const fs::path &s, const fs::path &d, bool c) {
    return session_directory(s, d, c, "NGI-Recovery");
}
fs::path session_directory(const fs::path &s, const fs::path &d, bool c, const std::string &prefix) {
    validate_destination(s, d, c);
    std::random_device rd;
    for (int i = 0; i < 16; ++i) {
        auto ticks = std::chrono::system_clock::now().time_since_epoch().count();
        auto p = d / path(prefix + "-" + std::to_string(ticks) + "-" + std::to_string(rd()));
        std::error_code ec;
        if (fs::create_directory(p, ec))
            return p;
        if (ec)
            throw Error("Cannot create session: " + ec.message());
    }
    throw Error("Unable to create unique session directory");
}
void ensure_safe_dir(const fs::path &root, const fs::path &relative) {
    if (relative.is_absolute() || relative.has_root_name())
        throw Error("Invalid output directory");
    auto p = root;
    if (is_reparse(root))
        throw Error("Unsafe session root");
    for (const auto &part : relative) {
        if (part == "." || part == ".." || part.empty())
            throw Error("Unsafe path component");
        p /= part;
        std::error_code ec;
        fs::create_directory(p, ec);
        if (ec && !fs::is_directory(p))
            throw Error("Cannot create output directory: " + ec.message());
        if (is_reparse(p) || !fs::is_directory(p))
            throw Error("Unsafe output directory");
    }
}
fs::path safe_relative(const std::string &s) {
    fs::path result;
    std::istringstream in(s);
    std::string p;
    while (std::getline(in, p, '/')) {
        if (p.empty())
            continue;
        std::string t;
        const char *hex = "0123456789ABCDEF";
        for (size_t i = 0; i < p.size(); ++i) {
            unsigned char c = p[i];
            if (c < 32 || c == '%' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
                c == '>' || c == '|' || ((c == '.' || c == ' ') && i == p.size() - 1)) {
                t += '%';
                t += hex[c >> 4];
                t += hex[c & 15];
            } else
                t += char(c);
        }
        auto b = t.substr(0, t.find('.'));
        while (!b.empty() && b.back() == ' ')
            b.pop_back();
        std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return char(std::toupper(c)); });
        if (b == "CON" || b == "PRN" || b == "AUX" || b == "NUL" || b == "CONIN$" || b == "CONOUT$" ||
            (b.size() == 4 && (b.rfind("COM", 0) == 0 || b.rfind("LPT", 0) == 0) && b[3] >= '0' &&
             b[3] <= '9'))
            t = "%5F" + t;
        if (b == "COM¹" || b == "COM²" || b == "COM³" || b == "LPT¹" || b == "LPT²" || b == "LPT³")
            t = "%5F" + t;
        if (t.size() > 220) {
            Hash h;
            h.add(t.data(), t.size());
            t = "%LONG-" + h.finish();
        }
        result /= path(t);
    }
    if (result.empty() || result.is_absolute() || result.has_root_name())
        throw Error("Invalid output path");
    return result;
}
} // namespace ngi
