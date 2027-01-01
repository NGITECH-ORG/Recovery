#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <stdexcept>
namespace ngi {
namespace fs = std::filesystem;
using u64 = std::uint64_t;
using i64 = std::int64_t;
using Bytes = std::vector<std::uint8_t>;
struct Error : std::runtime_error {
    using runtime_error::runtime_error;
};
struct Cancelled : Error {
    Cancelled() : Error("Cancelled / Przerwano") {}
};
std::string utf8(const std::wstring &);
std::wstring wide(const std::string &);
std::string pathstr(const fs::path &);
fs::path path(const std::string &);
std::string json(const std::string &);
std::string csv(const std::string &);
u64 checked_add(u64, u64);
u64 checked_mul(u64, u64);
struct Progress {
    std::string phase, item;
    u64 done = 0, total = 0, ok = 0, errors = 0;
};
struct Control {
    std::atomic<bool> stop{false}, paused{false};
    std::function<void(const Progress &)> progress;
    void check() const;
    void emit(const Progress &) const;
};
class Reader {
  public:
    virtual ~Reader() = default;
    virtual u64 size() const = 0;
    virtual void read(u64 off, void *out, size_t len) = 0;
    virtual bool raw() const = 0;
    Bytes read(u64 off, size_t len) {
        Bytes b(len);
        read(off, b.data(), len);
        return b;
    }
};
std::unique_ptr<Reader> open_reader(const fs::path &);
std::unique_ptr<Reader> open_ntfs_reader(const fs::path &);
bool raw_source(const fs::path &);
bool is_reparse(const fs::path &);
void validate_read_directory(const fs::path &);
// Revalidate independent physical disk for local targets; explicit attestation for remote targets.
void validate_destination(const fs::path &source, const fs::path &dest, bool confirm_remote);
fs::path session_directory(const fs::path &source, const fs::path &dest, bool confirm_remote);
fs::path session_directory(const fs::path &source, const fs::path &dest, bool confirm_remote,
                           const std::string &prefix);
void ensure_safe_dir(const fs::path &root, const fs::path &relative);
fs::path safe_relative(const std::string &ntfs_path);
class Output {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Output(const fs::path &);
    ~Output();
    Output(const Output &) = delete;
    Output &operator=(const Output &) = delete;
    void write(const void *, size_t);
    void flush();
    void close();
};
void publish(const fs::path &partial, const fs::path &dest);
class Hash {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Hash();
    ~Hash();
    void add(const void *, size_t);
    std::string finish();
};
std::string hash_file(const fs::path &, const Control &);
struct Run {
    u64 vcn = 0, count = 0, lcn = 0;
    bool sparse = false;
};
struct Name {
    u64 parent = 0;
    unsigned seq = 0, name_space = 0;
    std::string text;
};
struct Data {
    bool present = false, resident = false;
    u64 size = 0, initialized = 0;
    Bytes value;
    std::vector<Run> runs;
};
struct Record {
    u64 id = 0;
    unsigned seq = 0;
    bool used = false, dir = false, valid = false, extension = false;
    std::vector<Name> names;
    Data data;
    std::string full, status, issue;
    // Diagnostic only; never used as a restore path or trusted identity.
    std::string hint_path;
    bool partial_fixup = false;
    bool supported = false;
};
struct Geometry {
    u64 offset = 0, length = 0, sector = 0, cluster = 0, record = 0, mft = 0, mirror = 0, serial = 0;
};
struct Catalog {
    Geometry geom;
    std::map<u64, Record> records;
    u64 unreadable = 0, damaged = 0, scanned = 0;
    bool mirror = false;
};
class Ntfs {
    Reader &reader;
    Geometry geom;
    Data mft;
    bool mirror_used = false;
    Record parse(Bytes, u64, bool keep_resident = true);
    void stream(const Data &, u64, void *, size_t);

  public:
    explicit Ntfs(Reader &, u64 offset = 0);
    const Geometry &geometry() const {
        return geom;
    }
    Record record(u64 id);
    Catalog scan(const Control &, u64 max_records = 0);
    void recover(const Record &, const std::function<void(const void *, size_t)> &, const Control &);
};
void reconstruct(Catalog &);
class RecordSearch {
    std::wstring q;

  public:
    explicit RecordSearch(const std::string &query);
    bool matches(const Record &) const;
};
bool matches_record(const Record &, const std::string &query);
void catalog_csv(const Catalog &, const fs::path &, bool scan_errors_only = false);
void catalog_summary(const Catalog &, const fs::path &source, const fs::path &output);
struct RecordRef {
    u64 id = 0;
    unsigned seq = 0;
    std::string full;  // optional exact path from the previous scan
    bool known = true; // false when the original record was not identifiable
};
RecordRef reference(const Record &);
struct RecoveryRequest {
    std::vector<RecordRef> selected;
    std::optional<u64> volume_serial;
    fs::path backup_root; // if set, selected must contain one directory matching this backup root
};
struct RecoveryPlan {
    std::set<u64> ids;
    std::vector<std::pair<RecordRef, std::string>> rejected;
};
RecoveryPlan plan_recovery(const Catalog &, const std::vector<RecordRef> &, const Control &);
struct JobResult {
    fs::path session;
    u64 ok = 0, errors = 0, skipped = 0;
    u64 mft_unreadable = 0, mft_damaged = 0, already_present = 0;
    std::vector<RecordRef> failed_files;
    bool has_issues() const {
        return errors || skipped || mft_unreadable || mft_damaged;
    }
};
struct Options {
    bool verify = true, remote_confirm = false;
};
JobResult copy_tree(const fs::path &, const fs::path &, const Options &, const Control &);
JobResult compare_tree(const fs::path &, const fs::path &, const fs::path &report_dest, const Options &,
                       const Control &);
JobResult recover_selection(const fs::path &, const fs::path &, u64 offset, const RecoveryRequest &,
                            const Options &, const Control &);
JobResult recover_tree(const fs::path &, const fs::path &, u64 offset, u64 record_id, unsigned sequence,
                       const Options &, const Control &);
JobResult image_source(const fs::path &, const fs::path &, const Options &, const Control &);
} // namespace ngi
