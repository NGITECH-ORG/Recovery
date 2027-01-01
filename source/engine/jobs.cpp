#include "recovery.hpp"
#include <algorithm>
#include <set>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace ngi {
namespace {
struct Log {
    Output jsonl, csv_report;
    explicit Log(const fs::path &sess) : jsonl(sess / "report.jsonl"), csv_report(sess / "report.csv") {
        const std::string header = "\xEF\xBB\xBFstatus,source,detail,output,bytes\r\n";
        csv_report.write(header.data(), header.size());
    }
    void put(const std::string &kind, const std::string &item, const std::string &detail = "",
             const std::string &result = "", u64 bytes = 0) {
        auto s = "{\"status\":" + json(kind) + ",\"source\":" + json(item) + ",\"detail\":" + json(detail) +
                 ",\"output\":" + json(result) + ",\"bytes\":" + std::to_string(bytes) + "}\n";
        jsonl.write(s.data(), s.size());
        jsonl.flush();
        auto row = csv(kind) + "," + csv(item) + "," + csv(detail) + "," + csv(result) + "," +
                   std::to_string(bytes) + "\r\n";
        csv_report.write(row.data(), row.size());
        if (kind == "completed" || kind == "completed-with-issues" || kind == "cancelled" || kind == "fatal")
            csv_report.flush();
    }
};
struct Item {
    fs::path full, relative;
    bool dir = false;
    u64 size = 0;
};
using Inventory = std::map<std::string, Item>;
void check_space(const fs::path &p, u64 n) {
    std::error_code e;
    auto size = fs::space(p, e);
    if (e)
        throw Error("Cannot verify free space: " + e.message());
    if (n > size.available)
        throw Error("Insufficient destination free space");
}
std::string key(const fs::path &p) {
    return p.generic_u8string();
}
static bool unsupported_file(const fs::path &p) {
#ifdef _WIN32
    auto a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES)
        throw Error("Cannot inspect attributes");
    if (a & (FILE_ATTRIBUTE_ENCRYPTED | FILE_ATTRIBUTE_REPARSE_POINT))
        return true;
    WIN32_FIND_STREAM_DATA stream{};
    auto h = FindFirstStreamW(p.c_str(), FindStreamInfoStandard, &stream, 0);
    if (h == INVALID_HANDLE_VALUE) {
        auto e = GetLastError();
        if (e == ERROR_HANDLE_EOF || e == ERROR_INVALID_FUNCTION || e == ERROR_NOT_SUPPORTED)
            return false;
        throw Error("Cannot inspect alternate streams: " + std::to_string(e));
    }
    bool ads = std::wstring(stream.cStreamName) != L"::$DATA";
    while (FindNextStreamW(h, &stream)) {
        if (std::wstring(stream.cStreamName) != L"::$DATA")
            ads = true;
    }
    auto e = GetLastError();
    FindClose(h);
    if (e != ERROR_HANDLE_EOF)
        throw Error("Incomplete alternate stream enumeration");
    return ads;
#else
    return is_reparse(p);
#endif
}
Inventory inventory(const fs::path &root, Log &log, JobResult &result, const Control &c) {
    Inventory items;
    auto add = [&](const fs::path &full, const fs::path &relative) {
        try {
            if (is_reparse(full)) {
                ++result.skipped;
                log.put("skipped", pathstr(full), "Reparse/symlink not followed");
                return false;
            }
            auto st = fs::status(full);
            if (fs::is_directory(st)) {
                items.emplace(key(relative), Item{full, relative, true, 0});
                return true;
            }
            if (fs::is_regular_file(st)) {
                if (unsupported_file(full)) {
                    ++result.skipped;
                    log.put("unsupported", pathstr(full), "ADS/encrypted/reparse file");
                    return false;
                }
                items.emplace(key(relative), Item{full, relative, false, fs::file_size(full)});
                return false;
            }
            ++result.skipped;
            log.put("skipped", pathstr(full), "Not an ordinary file");
        } catch (const std::exception &e) {
            ++result.errors;
            log.put("error", pathstr(full), e.what());
        }
        return false;
    };
    if (is_reparse(root))
        throw Error("Source root is a reparse point");
    if (fs::is_regular_file(root)) {
        add(root, root.filename());
        return items;
    }
    if (!fs::is_directory(root))
        throw Error("Expected source folder or file");
    std::vector<fs::path> queue{root};
    for (size_t i = 0; i < queue.size(); ++i) {
        c.check();
        auto dir = queue[i];
        std::error_code ec;
        fs::directory_iterator it(dir, ec), end;
        if (ec) {
            ++result.errors;
            log.put("enumeration-error", pathstr(dir), ec.message());
            continue;
        }
        for (; it != end;) {
            c.check();
            auto p = it->path();
            auto rel = p.lexically_relative(root);
            if (add(p, rel))
                queue.push_back(p);
            it.increment(ec);
            if (ec) {
                ++result.errors;
                log.put("enumeration-error", pathstr(dir), ec.message());
                break;
            }
        }
        if (i % 100 == 0)
            c.emit({"Inventory", pathstr(dir), i, 0, items.size(), result.errors});
    }
    return items;
}
fs::path final_unique(const fs::path &p, u64 id) {
    if (!fs::exists(p))
        return p;
    auto parent = p.parent_path();
    for (unsigned i = 0; i < 1000; ++i) {
        auto n =
            parent / path(pathstr(p.filename()) + ".ngi-" + std::to_string(id) + "-" + std::to_string(i));
        if (!fs::exists(n))
            return n;
    }
    throw Error("Too many destination collisions");
}
struct Writer {
    fs::path target, partial;
    Output out;
    Hash hash;
    u64 size = 0, written = 0;
    const Control &ctrl;
    bool verify;
    Writer(const fs::path &t, u64 id, u64 n, const Control &c, bool v)
        : target(final_unique(t, id)),
          partial(target.parent_path() /
                  path(pathstr(target.filename()) + ".ngi-" + std::to_string(id) + ".partial")),
          out(partial), size(n), ctrl(c), verify(v) {}
    void push(const void *p, size_t n) {
        ctrl.check();
        if (n > size - written)
            throw Error("More bytes than expected");
        out.write(p, n);
        hash.add(p, n);
        written += n;
    }
    std::string finish() {
        if (written != size)
            throw Error("Incomplete file");
        out.flush();
        out.close();
        auto h = hash.finish();
        if (verify && hash_file(partial, ctrl) != h)
            throw Error("Destination SHA256 mismatch");
        publish(partial, target);
        return h;
    }
};
u64 total_bytes(const Inventory &x) {
    u64 n = 0;
    for (auto &i : x)
        n = checked_add(n, i.second.size);
    return n;
}
std::string outcome(const Options &o) {
    return o.verify ? "sha256-readback; default stream/content only; ACL/timestamps not preserved"
                    : "written; SHA256 readback disabled; default stream/content only";
}
void begin(Log &l, const std::string &mode, const fs::path &src, const Options &o) {
    l.put("begin", pathstr(src),
          "NGITECH Recovery " NGI_VERSION "; " + mode + "; remote independence confirmed=" +
              (o.remote_confirm ? "yes" : "no") + "; source read-only; live data not atomic");
}
void end(Log &l, const JobResult &r, bool cancel = false) {
    l.put(cancel ? "cancelled" : (r.has_issues() ? "completed-with-issues" : "completed"), "",
          "ok=" + std::to_string(r.ok) + " errors=" + std::to_string(r.errors) + " skipped=" +
              std::to_string(r.skipped) + " mft_unreadable=" + std::to_string(r.mft_unreadable) +
              " mft_damaged=" + std::to_string(r.mft_damaged) +
              " already_present=" + std::to_string(r.already_present));
}
} // namespace
JobResult copy_tree(const fs::path &source, const fs::path &dest, const Options &o, const Control &c) {
    if (raw_source(source))
        throw Error("File copy requires a folder or file, e.g. F:\\Shares instead of F:");
    JobResult result;
    result.session = session_directory(source, dest, o.remote_confirm, "NGI-Copy");
    Log log(result.session);
    begin(log, "file copy", source, o);
    try {
        auto all = inventory(source, log, result, c);
        auto total = total_bytes(all);
        check_space(result.session, total);
        ensure_safe_dir(result.session, "data");
        auto base = result.session / "data";
        u64 done = 0, id = 0;
        for (auto &x : all) {
            c.check();
            auto &i = x.second;
            auto rel = safe_relative(key(i.relative));
            try {
                if (i.dir) {
                    ensure_safe_dir(base, rel);
                    continue;
                }
                validate_destination(source, result.session, o.remote_confirm);
                ensure_safe_dir(base, rel.parent_path());
                check_space(result.session, i.size);
                auto initial_time = fs::last_write_time(i.full);
                auto r = open_reader(i.full);
                if (r->size() != i.size)
                    throw Error("Source size changed since inventory");
                Writer w(base / rel, ++id, i.size, c, o.verify);
                Bytes b(1024 * 1024);
                for (u64 off = 0; off < i.size;) {
                    c.check();
                    auto n = (size_t)std::min<u64>(b.size(), i.size - off);
                    r->read(off, b.data(), n);
                    w.push(b.data(), n);
                    off += n;
                    c.emit({"Copy", x.first, done + off, total, result.ok, result.errors});
                }
                if (fs::file_size(i.full) != i.size || fs::last_write_time(i.full) != initial_time)
                    throw Error("Source changed during copy");
                auto h = w.finish();
                ++result.ok;
                log.put(o.verify ? "verified" : "written", pathstr(i.full), outcome(o) + "; SHA256=" + h,
                        pathstr(w.target), i.size);
            } catch (const Cancelled &) {
                throw;
            } catch (const std::exception &e) {
                ++result.errors;
                log.put("error", pathstr(i.full), e.what());
            }
            done += i.size;
        }
        end(log, result);
        return result;
    } catch (const Cancelled &) {
        end(log, result, true);
        throw;
    } catch (const std::exception &e) {
        log.put("fatal", pathstr(source), e.what());
        throw;
    }
}
JobResult compare_tree(const fs::path &src, const fs::path &backup, const fs::path &report_dest,
                       const Options &o, const Control &c) {
    if (raw_source(src) || raw_source(backup))
        throw Error("Compare requires ordinary folder/file paths, not raw devices");
    validate_destination(backup, report_dest, o.remote_confirm);
    JobResult result;
    result.session = session_directory(src, report_dest, o.remote_confirm, "NGI-Compare");
    Log log(result.session);
    begin(log, "compare to " + pathstr(backup), src, o);
    try {
        auto a = inventory(src, log, result, c), b = inventory(backup, log, result, c);
        u64 done = 0;
        for (auto &x : a) {
            c.check();
            auto it = b.find(x.first);
            auto &i = x.second;
            std::string state;
            try {
                if (it == b.end()) {
                    state = "missing-in-backup";
                    ++result.errors;
                } else if (i.dir != it->second.dir || i.size != it->second.size) {
                    state = "different-metadata";
                    ++result.errors;
                } else if (i.dir)
                    state = "directory-present";
                else if (o.verify) {
                    auto m = fs::last_write_time(i.full), n = fs::last_write_time(it->second.full);
                    auto h1 = hash_file(i.full, c);
                    auto h2 = hash_file(it->second.full, c);
                    if (fs::last_write_time(i.full) != m || fs::last_write_time(it->second.full) != n ||
                        fs::file_size(i.full) != i.size || fs::file_size(it->second.full) != i.size)
                        throw Error("File changed during comparison");
                    state = h1 == h2 ? "sha256-match" : "different-content";
                    if (h1 == h2)
                        ++result.ok;
                    else
                        ++result.errors;
                } else {
                    state = "same-size-only";
                    ++result.ok;
                }
                log.put(state, x.first, "", it == b.end() ? "" : pathstr(it->second.full), i.size);
            } catch (const Cancelled &) {
                throw;
            } catch (const std::exception &e) {
                ++result.errors;
                log.put("error", x.first, e.what());
            }
            c.emit({"Compare", x.first, ++done, a.size(), result.ok, result.errors});
        }
        for (auto &x : b)
            if (!a.count(x.first)) {
                c.check();
                ++result.skipped;
                log.put("extra-in-backup", x.first, "preserved");
            }
        end(log, result);
        return result;
    } catch (const Cancelled &) {
        end(log, result, true);
        throw;
    } catch (const std::exception &e) {
        log.put("fatal", pathstr(src), e.what());
        throw;
    }
}
RecordRef reference(const Record &r) {
    return {r.id, r.seq, r.full, r.valid && r.used && !r.extension && !r.full.empty()};
}
RecoveryPlan plan_recovery(const Catalog &all, const std::vector<RecordRef> &refs, const Control &c) {
    RecoveryPlan plan;
    std::map<u64, std::vector<u64>> children;
    for (const auto &x : all.records) {
        c.check();
        const auto &r = x.second;
        if (!r.valid || !r.used || r.extension || r.id < 16 || r.full.empty())
            continue;
        const Name *name = nullptr;
        for (const auto &n : r.names)
            if (n.name_space != 2) {
                name = &n;
                break;
            }
        if (!name && !r.names.empty())
            name = &r.names.front();
        if (!name || name->parent == r.id)
            continue;
        auto parent = all.records.find(name->parent);
        if (parent == all.records.end())
            continue;
        const auto &p = parent->second;
        if (p.valid && p.used && p.dir && !p.extension && p.seq == name->seq && (p.id == 5 || p.id >= 16))
            children[p.id].push_back(r.id);
    }
    std::vector<u64> queue;
    std::set<std::pair<u64, unsigned>> seen_refs;
    for (const auto &ref : refs) {
        c.check();
        if (!seen_refs.emplace(ref.id, ref.seq).second)
            continue;
        auto it = all.records.find(ref.id);
        if (!ref.known) {
            plan.rejected.emplace_back(
                ref, "Original damaged/unreadable or inactive record has no trusted identity");
            continue;
        }
        if (it == all.records.end() || !it->second.valid || !it->second.used || it->second.extension ||
            it->second.seq != ref.seq || it->second.full.empty() ||
            (!ref.full.empty() && it->second.full != ref.full) ||
            (it->second.id < 16 && it->second.id != 5)) {
            plan.rejected.emplace_back(ref, "Requested MFT reference missing, changed, or system record");
            continue;
        }
        if (plan.ids.insert(ref.id).second)
            queue.push_back(ref.id);
    }
    for (size_t i = 0; i < queue.size(); ++i) {
        c.check();
        auto id = queue[i];
        if (!all.records.at(id).dir)
            continue;
        auto found = children.find(id);
        if (found == children.end())
            continue;
        for (u64 child : found->second)
            if (plan.ids.insert(child).second)
                queue.push_back(child);
    }
    return plan;
}
namespace {
// No reads through symlinks/reparse points, no guess about inaccessible paths.
// A size match is not a content match and must be reported as such.
enum class BackupState { SameSize, Missing, Different, Unknown };
BackupState backup_state(const fs::path &base, const std::string &folder, const Record &r) {
    auto prefix = folder == "/" ? "/" : folder + "/";
    if (r.full.rfind(prefix, 0) != 0 || r.full.size() <= prefix.size())
        return BackupState::Unknown;
    auto logical = r.full.substr(prefix.size());
    fs::path rel;
    try {
        rel = safe_relative(logical);
    } catch (const Error &) {
        return BackupState::Unknown;
    }
    if (rel.generic_u8string() != logical)
        return BackupState::Unknown; // do not compare a sanitized alias
    auto p = base;
    for (auto it = rel.begin(); it != rel.end(); ++it) {
        p /= *it;
        std::error_code ec;
        auto s = fs::symlink_status(p, ec);
        if (s.type() == fs::file_type::not_found && (!ec || ec == std::errc::no_such_file_or_directory)) {
            // A disconnected/unavailable SMB root must not turn every file into a 'missing' file.
            std::error_code root_error;
            return fs::is_directory(base, root_error) && !root_error ? BackupState::Missing
                                                                     : BackupState::Unknown;
        }
        if (ec || fs::is_symlink(s))
            return BackupState::Unknown;
        try {
            if (is_reparse(p))
                return BackupState::Unknown;
        } catch (...) {
            return BackupState::Unknown;
        }
        auto next = it;
        ++next;
        if (next != rel.end() && !fs::is_directory(s))
            return BackupState::Different;
        if (next == rel.end()) {
            if (!fs::is_regular_file(s))
                return BackupState::Different;
            auto size = fs::file_size(p, ec);
            if (ec)
                return BackupState::Unknown;
            return size == r.data.size ? BackupState::SameSize : BackupState::Different;
        }
    }
    return BackupState::Unknown;
}
std::string ref_string(const RecordRef &r) {
    return std::to_string(r.id) + ":" + std::to_string(r.seq);
}
} // namespace
JobResult recover_selection(const fs::path &src, const fs::path &dest, u64 offset,
                            const RecoveryRequest &request, const Options &o, const Control &c) {
    if (request.selected.empty())
        throw Error("Select at least one MFT record");
    if (!request.backup_root.empty()) {
        if (request.selected.size() != 1)
            throw Error("Select exactly one directory for backup comparison");
        validate_read_directory(request.backup_root);
    }
    JobResult result;
    result.session = session_directory(src, dest, o.remote_confirm, "NGI-Restore");
    Log log(result.session);
    begin(log, "MFT recovery batch", src, o);
    try {
        auto reader = open_ntfs_reader(src);
        Ntfs ntfs(*reader, offset);
        if (request.volume_serial && ntfs.geometry().serial != *request.volume_serial)
            throw Error("NTFS volume serial changed; rescan the source");
        auto all = ntfs.scan(c);
        result.mft_unreadable = all.unreadable;
        result.mft_damaged = all.damaged;
        catalog_csv(all, result.session / "catalog.csv");
        catalog_csv(all, result.session / "mft-errors.csv", true);
        catalog_summary(all, src, result.session / "scan-summary.json");
        auto plan = plan_recovery(all, request.selected, c);
        for (const auto &bad : plan.rejected) {
            ++result.skipped;
            log.put("selection-rejected", bad.first.full, "MFT=" + ref_string(bad.first) + "; " + bad.second);
        }
        std::string folder;
        if (!request.backup_root.empty()) {
            auto id = request.selected.front().id;
            if (!plan.rejected.empty() || !plan.ids.count(id) || !all.records.at(id).dir)
                throw Error("Backup comparison requires one confirmed directory record");
            folder = all.records.at(id).full;
            validate_read_directory(request.backup_root); // check again after potentially long MFT rescan
            log.put("backup-scope", folder,
                    "Only missing/different-size files; same size is not SHA256 equality",
                    pathstr(request.backup_root));
        }
        std::vector<u64> work;
        u64 total = 0, considered = 0;
        for (auto id : plan.ids) {
            c.check();
            const auto &r = all.records.at(id);
            ++considered;
            if (considered % 100 == 0 || considered == plan.ids.size())
                c.emit({"Plan recovery", r.full, considered, plan.ids.size(), 0, 0});
            if (!r.valid || !r.used || r.extension || (!r.dir && r.id < 16) || !r.supported) {
                ++result.skipped;
                log.put("unsupported", r.full,
                        "MFT=" + std::to_string(r.id) + ":" + std::to_string(r.seq) + "; " +
                            (r.issue.empty() ? "NTFS system/unsupported record" : r.issue));
                continue;
            }
            if (!folder.empty()) {
                if (r.dir)
                    continue; // create only directories needed for files actually recovered
                auto state = backup_state(request.backup_root, folder, r);
                if (state == BackupState::SameSize) {
                    ++result.already_present;
                    log.put("backup-same-size", r.full, "Size only; content not verified", "", r.data.size);
                    continue;
                }
                if (state == BackupState::Unknown) {
                    ++result.skipped;
                    log.put("backup-unknown", r.full,
                            "Backup inaccessible or ambiguous; use normal recovery if needed");
                    continue;
                }
                log.put(state == BackupState::Missing ? "backup-missing" : "backup-different-size-or-type",
                        r.full, "Selected for recovery");
            }
            work.push_back(id);
            if (!r.dir)
                total = checked_add(total, r.data.size);
        }
        check_space(result.session, total);
        ensure_safe_dir(result.session, "data");
        auto base = result.session / "data";
        u64 done = 0;
        for (auto id : work) {
            c.check();
            const auto &r = all.records.at(id);
            try {
                if (r.full == "/")
                    continue;
                auto rel = safe_relative(r.full);
                if (r.dir) {
                    ensure_safe_dir(base, rel);
                    continue;
                }
                validate_destination(src, result.session, o.remote_confirm);
                ensure_safe_dir(base, rel.parent_path());
                check_space(result.session, r.data.size);
                Writer w(base / rel, r.id, r.data.size, c, o.verify);
                ntfs.recover(
                    r,
                    [&](const void *b, size_t n) {
                        w.push(b, n);
                        c.emit({"Restore", r.full, done + w.written, total, result.ok, result.errors});
                    },
                    c);
                auto hash = w.finish();
                ++result.ok;
                log.put(o.verify ? "verified-readback" : "written", r.full,
                        outcome(o) + "; MFT=" + ref_string(reference(r)) + "; " + r.issue +
                            "; SHA256=" + hash,
                        pathstr(w.target), r.data.size);
            } catch (const Cancelled &) {
                throw;
            } catch (const std::exception &e) {
                ++result.errors;
                log.put("error", r.full, "MFT=" + ref_string(reference(r)) + "; " + e.what());
                if (!r.dir)
                    result.failed_files.push_back(reference(r));
            }
            if (!r.dir)
                done += r.data.size;
            c.emit({"Restore", r.full, done, total, result.ok, result.errors});
        }
        if (all.unreadable || all.damaged)
            log.put("mft-warning", "MFT",
                    "Global scan, not file recovery failures: unreadable=" + std::to_string(all.unreadable) +
                        ", damaged=" + std::to_string(all.damaged));
        end(log, result);
        return result;
    } catch (const Cancelled &) {
        end(log, result, true);
        throw;
    } catch (const std::exception &e) {
        log.put("fatal", pathstr(src), e.what());
        throw;
    }
}
JobResult recover_tree(const fs::path &src, const fs::path &dest, u64 offset, u64 id, unsigned seq,
                       const Options &o, const Control &c) {
    RecoveryRequest req;
    req.selected.push_back({id, seq, {}, true});
    return recover_selection(src, dest, offset, req, o, c);
}
JobResult image_source(const fs::path &src, const fs::path &dest, const Options &o, const Control &c) {
    JobResult result;
    result.session = session_directory(src, dest, o.remote_confirm, "NGI-Image");
    Log log(result.session);
    begin(log, "RAW image (failed ranges filled with zero and explicitly marked)", src, o);
    try {
        auto r = open_reader(src);
        check_space(result.session, r->size());
        auto partial = result.session / "source.raw.partial";
        Output out(partial);
        Hash hash;
        Bytes buf(1024 * 1024);
        auto size = r->size();
        u64 off = 0;
        Output map(result.session / "ranges.jsonl");
        auto range = [&](u64 pos, u64 n, const std::string &s, const std::string &err) {
            auto l = "{\"offset\":" + std::to_string(pos) + ",\"length\":" + std::to_string(n) +
                     ",\"status\":" + json(s) + ",\"detail\":" + json(err) + "}\n";
            map.write(l.data(), l.size());
        };
        log.put("image-size", pathstr(src), "Image offsets in bytes; range errors use zero fill", "", size);
        while (off < size) {
            c.check();
            size_t n = (size_t)std::min<u64>(buf.size(), size - off);
            std::string read_error;
            try {
                r->read(off, buf.data(), n);
            } catch (const std::exception &e) {
                read_error = e.what();
            }
            if (read_error.empty()) {
                out.write(buf.data(), n);
                hash.add(buf.data(), n);
                range(off, n, "read", "");
            } else {
                for (size_t sub = 0; sub < n;) {
                    c.check();
                    size_t k = std::min<size_t>(4096, n - sub);
                    std::string err;
                    try {
                        r->read(off + sub, buf.data() + sub, k);
                    } catch (const std::exception &e) {
                        err = e.what();
                        std::fill_n(buf.data() + sub, k, 0);
                        ++result.errors;
                    }
                    out.write(buf.data() + sub, k);
                    hash.add(buf.data() + sub, k);
                    range(off + sub, k, err.empty() ? "read" : "missing-zero-filled", err);
                    sub += k;
                }
            }
            off += n;
            if (off % (256ULL * 1024 * 1024) == 0) {
                out.flush();
                map.flush();
            }
            c.emit({"Image", pathstr(src), off, size, 0, result.errors});
        }
        out.flush();
        out.close();
        map.flush();
        auto h = hash.finish();
        if (o.verify && hash_file(partial, c) != h)
            throw Error("Image SHA256 mismatch");
        auto final = result.session / (result.errors ? "source.incomplete.raw" : "source.raw");
        publish(partial, final);
        if (!result.errors)
            ++result.ok;
        log.put(result.errors ? "incomplete-zero-filled" : (o.verify ? "verified-readback" : "written"),
                pathstr(src), "SHA256=" + h, pathstr(final), size);
        end(log, result);
        return result;
    } catch (const Cancelled &) {
        end(log, result, true);
        throw;
    } catch (const std::exception &e) {
        log.put("fatal", pathstr(src), e.what());
        throw;
    }
}
} // namespace ngi
