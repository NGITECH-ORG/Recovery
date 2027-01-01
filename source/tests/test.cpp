#include "recovery.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
using namespace ngi;
namespace {
void require(bool b, const char *s) {
    if (!b)
        throw Error(s);
}
void put(Bytes &b, size_t p, u64 v, size_t n) {
    for (size_t i = 0; i < n; ++i)
        b.at(p + i) = uint8_t(v >> (i * 8));
}
void append(Bytes &b, const Bytes &x) {
    b.insert(b.end(), x.begin(), x.end());
}
Bytes resident(unsigned t, const Bytes &value) {
    size_t n = (24 + value.size() + 7) & ~size_t(7);
    Bytes b(n);
    put(b, 0, t, 4);
    put(b, 4, n, 4);
    put(b, 16, value.size(), 4);
    put(b, 20, 24, 2);
    std::copy(value.begin(), value.end(), b.begin() + 24);
    return b;
}
Bytes filename(u64 parent, unsigned seq, const std::string &name) {
    Bytes v(66 + name.size() * 2);
    put(v, 0, parent | (u64(seq) << 48), 8);
    v[64] = (uint8_t)name.size();
    v[65] = 1;
    for (size_t i = 0; i < name.size(); ++i)
        put(v, 66 + 2 * i, (unsigned char)name[i], 2);
    return resident(0x30, v);
}
Bytes nonresident(u64 size, u64 last, const Bytes &pairs) {
    size_t n = (64 + pairs.size() + 7) & ~size_t(7);
    Bytes b(n);
    put(b, 0, 0x80, 4);
    put(b, 4, n, 4);
    b[8] = 1;
    put(b, 24, last, 8);
    put(b, 32, 64, 2);
    put(b, 40, (last + 1) * 4096, 8);
    put(b, 48, size, 8);
    put(b, 56, size, 8);
    std::copy(pairs.begin(), pairs.end(), b.begin() + 64);
    return b;
}
Bytes rec(unsigned seq, bool dir, const Bytes &attrs) {
    Bytes b(1024);
    std::memcpy(b.data(), "FILE", 4);
    put(b, 4, 48, 2);
    put(b, 6, 3, 2);
    put(b, 16, seq, 2);
    put(b, 20, 56, 2);
    put(b, 22, dir ? 3 : 1, 2);
    put(b, 24, 56 + attrs.size() + 8, 4);
    put(b, 28, 1024, 4);
    std::copy(attrs.begin(), attrs.end(), b.begin() + 56);
    put(b, 56 + attrs.size(), 0xffffffff, 4);
    put(b, 48, 0xabcd, 2);
    for (unsigned i = 1; i <= 2; ++i) {
        put(b, 48 + 2 * i, b[i * 512 - 2] | (unsigned(b[i * 512 - 1]) << 8), 2);
        put(b, i * 512 - 2, 0xabcd, 2);
    }
    return b;
}
Bytes fixture() {
    Bytes b(4096 * 64);
    std::memcpy(b.data() + 3, "NTFS    ", 8);
    put(b, 11, 512, 2);
    b[13] = 8;
    put(b, 40, b.size() / 512, 8);
    put(b, 48, 4, 8);
    put(b, 56, 12, 8);
    b[64] = 246;
    put(b, 72, 1234, 8);
    put(b, 510, 0xaa55, 2);
    auto set = [&](unsigned id, const Bytes &r) {
        size_t off = id < 16 ? 4 * 4096 + id * 1024 : 20 * 4096 + (id - 16) * 1024;
        std::copy(r.begin(), r.end(), b.begin() + off);
    };
    auto mft = rec(1, false, nonresident(24 * 1024, 5, {0x11, 4, 4, 0x11, 2, 16, 0}));
    set(0, mft);
    std::copy(mft.begin(), mft.end(), b.begin() + 12 * 4096);
    set(5, rec(1, true, filename(5, 1, ".")));
    set(16, rec(2, true, filename(5, 1, "Sample-Files")));
    auto f = filename(16, 2, "test.txt");
    append(f, resident(0x80, {'H', 'e', 'l', 'l', 'o'}));
    set(17, rec(3, false, f));
    auto sparse = filename(16, 2, "sparse.bin");
    append(sparse, nonresident(9000, 2, {0x11, 1, 30, 0x01, 1, 0x11, 1, 2, 0}));
    set(18, rec(4, false, sparse));
    std::fill_n(b.begin() + 30 * 4096, 4096, 'A');
    std::fill_n(b.begin() + 32 * 4096, 4096, 'B');
    auto historical = filename(16, 99, "wrong-parent.txt");
    append(historical, resident(0x80, {'x'}));
    set(19, rec(5, false, historical));
    auto damaged = rec(6, false, f);
    damaged[510] = 0;
    set(20, damaged);
    auto unsupported = filename(16, 2, "complex.txt");
    append(unsupported, resident(0x20, {}));
    append(unsupported, resident(0x80, {'x'}));
    set(21, rec(7, false, unsupported));
    return b;
}
struct Mem : Reader {
    Bytes b;
    explicit Mem(Bytes v) : b(std::move(v)) {}
    u64 size() const override {
        return b.size();
    }
    bool raw() const override {
        return false;
    }
    void read(u64 off, void *out, size_t n) override {
        if (off > b.size() || n > b.size() - off)
            throw Error("OOB");
        std::memcpy(out, b.data() + off, n);
    }
};
struct BulkFail : Mem {
    explicit BulkFail(Bytes b) : Mem(std::move(b)) {}
    void read(u64 off, void *out, size_t n) override {
        if (n > 4096)
            throw Error("Synthetic bulk error");
        Mem::read(off, out, n);
    }
};
} // namespace
int main(int argc, char **argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--fixture") {
            auto b = fixture();
            Output f{fs::path(argv[2])};
            f.write(b.data(), b.size());
            f.flush();
            std::cout << "Synthetic parser fixture written. Not mountable NTFS.\n";
            return 0;
        }
        Control ctrl;
        auto bytes = fixture();
        Mem m(bytes);
        Ntfs n(m);
        auto c = n.scan(ctrl);
        require(c.scanned == 24, "scan count");
        BulkFail bulk_fail(bytes);
        Ntfs fallback(bulk_fail);
        auto fc = fallback.scan(ctrl);
        require(fc.scanned == c.scanned && fc.records.size() == c.records.size() && fc.damaged == c.damaged &&
                    fc.unreadable == c.unreadable,
                "per-record fallback does not count zero records as corruption");
        require(c.records.at(17).full == "/Sample-Files/test.txt", "MFT reconstructed path without index");
        require(c.records.at(19).status == "orphan", "parent sequence checked");
        require(!c.records.at(20).valid, "invalid fixup rejected");
        require(c.records.at(20).hint_path == "/Sample-Files/test.txt" &&
                    matches_record(c.records.at(20), "sample-files") &&
                    matches_record(c.records.at(20), "F:\\Sample-Files\\test.txt"),
                "damaged record remains searchable by its untrusted name and path");
        require(c.records.at(19).hint_path == "/Sample-Files/wrong-parent.txt" &&
                    matches_record(c.records.at(19), "Sample-Files"),
                "orphan discoverable through unverified parent, without altering restore path");
        require(matches_record(c.records.at(21), "sample-files"), "unsupported entries remain visible");
        auto torn_folder = bytes;
        torn_folder[20 * 4096 + 510] = 0;
        Mem tf(torn_folder);
        Ntfs tn(tf);
        auto tc = tn.scan(ctrl);
        require(!tc.records.at(16).valid && !reference(tc.records.at(16)).known &&
                    tc.records.at(17).full.rfind("/Orphans/", 0) == 0 &&
                    matches_record(tc.records.at(17), "sample-files") &&
                    matches_record(tc.records.at(16), "sample-files"),
                "damaged parent and valid children findable without trusting guessed ancestry");
        auto child = plan_recovery(tc, {reference(tc.records.at(17))}, ctrl);
        require(child.ids == std::set<u64>({17}), "child orphan can be selected independently");
        auto torn_slack = bytes;
        // First sector contains all active metadata; only the second sector is torn.
        torn_slack[20 * 4096 + 4 * 1024 + 510] = 0xcd;
        torn_slack[20 * 4096 + 4 * 1024 + 1022] = 0;
        Mem ts(torn_slack);
        Ntfs sn(ts);
        auto sc = sn.scan(ctrl);
        auto &sr = sc.records.at(20);
        require(sr.valid && sr.supported && sr.partial_fixup && sr.status == "candidate-damaged" &&
                    sc.damaged == 1,
                "damaged unused sector can retain verified active metadata");
        Bytes partial_out;
        sn.recover(
            sr,
            [&](const void *p, size_t k) {
                auto d = static_cast<const uint8_t *>(p);
                partial_out.insert(partial_out.end(), d, d + k);
            },
            ctrl);
        require(std::string(partial_out.begin(), partial_out.end()) == "Hello",
                "actual recovery from record with torn unused sector");
        require(ts.b == torn_slack, "partial fixup recovery does not modify source");
        auto torn_active = bytes;
        auto active = filename(16, 2, "large-resident.txt");
        append(active, resident(0x80, Bytes(510, 'x')));
        auto active_record = rec(6, false, active);
        active_record[1022] = 0;
        std::copy(active_record.begin(), active_record.end(), torn_active.begin() + 20 * 4096 + 4 * 1024);
        Mem ta(torn_active);
        Ntfs an(ta);
        auto ac = an.scan(ctrl);
        require(!ac.records.at(20).valid && !reference(ac.records.at(20)).known &&
                    matches_record(ac.records.at(20), "large-resident.txt"),
                "torn sector overlapping active DATA is never accepted for recovery");
        Record alias;
        alias.names.push_back({16, 2, 1, "Zażółć.txt"});
        require(matches_record(alias, "ZAŻÓŁĆ"), "Polish case-insensitive alias search");
        require(!c.records.at(21).supported, "attribute list explicitly unsupported");
        auto one = plan_recovery(
            c, {reference(c.records.at(16)), reference(c.records.at(17)), reference(c.records.at(17))}, ctrl);
        require(one.ids == std::set<u64>({16, 17, 18, 21}) && one.rejected.empty(),
                "folder expansion, no duplicate, wrong parent excluded");
        auto many = plan_recovery(c, {reference(c.records.at(17)), reference(c.records.at(18))}, ctrl);
        require(many.ids == std::set<u64>({17, 18}), "independent file selection");
        auto stale = reference(c.records.at(17));
        stale.seq++;
        auto renamed = reference(c.records.at(18));
        renamed.full += ".old";
        auto rejected = plan_recovery(c, {stale, renamed, reference(c.records.at(20))}, ctrl);
        require(rejected.ids.empty() && rejected.rejected.size() == 3,
                "stale sequence, changed path, damaged identity rejected");
        auto root_plan = plan_recovery(c, {reference(c.records.at(5))}, ctrl);
        require(root_plan.ids == std::set<u64>({5, 16, 17, 18, 21}),
                "root excludes system and illegitimate parent sequence");
        Bytes out;
        n.recover(
            c.records.at(17),
            [&](const void *p, size_t k) {
                auto d = (const uint8_t *)p;
                out.insert(out.end(), d, d + k);
            },
            ctrl);
        require(std::string(out.begin(), out.end()) == "Hello", "resident recovery");
        out.clear();
        n.recover(
            c.records.at(18),
            [&](const void *p, size_t k) {
                auto d = (const uint8_t *)p;
                out.insert(out.end(), d, d + k);
            },
            ctrl);
        require(out.size() == 9000 && out[0] == 'A' && out[4095] == 'A' && out[4096] == 0 && out[8191] == 0 &&
                    out[8192] == 'B' && out.back() == 'B',
                "fragmented sparse recovery");
        require(bytes == m.b, "source unchanged");
        auto mirror = bytes;
        mirror[4 * 4096] = 0;
        Mem backup_mft(mirror);
        Ntfs from_mirror(backup_mft);
        require(from_mirror.scan(ctrl).mirror, "MFTMirr bootstrap fallback");
        std::mt19937 rng(12345);
        for (int iteration = 0; iteration < 120; ++iteration) {
            auto mutation = bytes;
            for (int j = 0; j < 4; ++j)
                mutation[rng() % mutation.size()] = (uint8_t)rng();
            Mem mr(std::move(mutation));
            try {
                Ntfs fs(mr);
                auto result = fs.scan(ctrl, 24);
                (void)result;
            } catch (const Error &) {
            }
        }
        auto bad = bytes;
        bad[3] = 0;
        Mem corrupt(bad);
        bool blocked = false;
        try {
            Ntfs t(corrupt);
        } catch (const Error &) {
            blocked = true;
        }
        require(blocked, "bad boot blocked");
        auto changed = c.records.at(17);
        changed.seq++;
        blocked = false;
        try {
            n.recover(changed, [](const void *, size_t) {}, ctrl);
        } catch (const Error &) {
            blocked = true;
        }
        require(blocked, "wrong sequence blocked");
        Hash h;
        h.add("abc", 3);
        require(h.finish() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                "SHA256 vector");
        auto pp = safe_relative("/../CON/a:b/./file ");
        require(!pp.is_absolute() && pathstr(pp).find("../") == std::string::npos, "safe path");
        auto root = fs::canonical(fs::temp_directory_path()) /
                    path("ngi-test-" + std::to_string(std::random_device{}()));
        fs::create_directory(root);
        try {
            auto p = root / "test.raw";
            {
                Output f(p);
                f.write(bytes.data(), bytes.size());
                f.flush();
            }
            auto before = hash_file(p, ctrl);
            auto rdr = open_reader(p);
            Ntfs read(*rdr);
            auto cc = read.scan(ctrl);
            require(cc.records.at(17).full == c.records.at(17).full, "file reader");
            require(hash_file(p, ctrl) == before, "file hash unchanged");
            blocked = false;
            try {
                Output duplicate(p);
            } catch (const Error &) {
                blocked = true;
            }
            require(blocked, "no overwrite");
            auto dir = root / "source", dest = root / "destination";
            fs::create_directory(dir);
            fs::create_directory(dest);
            {
                Output f(dir / "simple.txt");
                f.write("hello", 5);
                f.flush();
            }
#ifdef _WIN32
            bool same = false;
            try {
                validate_destination(dir, dest, false);
            } catch (const Error &) {
                same = true;
            }
            require(same, "same disk blocked");
#else
            auto res = copy_tree(dir, dest, {}, ctrl);
            require(res.ok == 1 && !res.errors, "copy job");
            require(hash_file(res.session / "data" / "simple.txt", ctrl) ==
                        hash_file(dir / "simple.txt", ctrl),
                    "copy SHA");
            auto restore = recover_tree(p, dest, 0, 16, 2, {}, ctrl);
            require(restore.ok == 2 && restore.skipped == 1 && restore.errors == 0 &&
                        restore.mft_damaged == 1,
                    "restore subtree and unsupported file");
            require(hash_file(p, ctrl) == before, "restore source immutable");
            RecoveryRequest batch;
            batch.selected = {reference(c.records.at(17)), reference(c.records.at(18)),
                              reference(c.records.at(17)), reference(c.records.at(20))};
            batch.volume_serial = c.geom.serial;
            auto bres = recover_selection(p, dest, 0, batch, {}, ctrl);
            require(bres.ok == 2 && bres.errors == 0 && bres.skipped == 1 && bres.mft_damaged == 1,
                    "batch result separates global damage from restore errors");
            require(hash_file(bres.session / "data" / "Sample-Files" / "test.txt", ctrl) ==
                        hash_file(restore.session / "data" / "Sample-Files" / "test.txt", ctrl),
                    "multi-selection bytes match");
            auto backup = root / "existing-backup";
            fs::create_directory(backup);
            {
                Output f(backup / "test.txt");
                f.write("Hello", 5);
                f.flush();
            }
            RecoveryRequest gaps;
            gaps.selected = {reference(c.records.at(16))};
            gaps.volume_serial = c.geom.serial;
            gaps.backup_root = backup;
            auto gap = recover_selection(p, dest, 0, gaps, {}, ctrl);
            require(gap.ok == 1 && gap.already_present == 1 && gap.skipped == 1 && !gap.errors &&
                        gap.mft_damaged == 1,
                    "restore only missing files");
            require(!fs::exists(gap.session / "data" / "Sample-Files" / "test.txt") &&
                        fs::exists(gap.session / "data" / "Sample-Files" / "sparse.bin"),
                    "matching-size file not duplicated");
            {
                Output f(backup / "sparse.bin");
                f.write("x", 1);
                f.flush();
            }
            auto wrong_size = recover_selection(p, dest, 0, gaps, {}, ctrl);
            require(wrong_size.ok == 1 && wrong_size.already_present == 1 &&
                        fs::file_size(backup / "sparse.bin") == 1,
                    "different-sized backup restored separately, not overwritten");
            fs::remove(backup / "sparse.bin");
            fs::create_symlink(backup / "test.txt", backup / "sparse.bin");
            auto link = recover_selection(p, dest, 0, gaps, {}, ctrl);
            require(link.ok == 0 && link.already_present == 1 && link.skipped == 2,
                    "backup symlink not followed, unknown explicitly skipped");
            batch.volume_serial = c.geom.serial + 1;
            bool serial_blocked = false;
            try {
                recover_selection(p, dest, 0, batch, {}, ctrl);
            } catch (const Error &) {
                serial_blocked = true;
            }
            require(serial_blocked, "changed serial blocked");
            require(hash_file(p, ctrl) == before, "batch and backup restore source immutable");
            auto mutable_fixture = root / "changing-test.raw";
            {
                Output f(mutable_fixture);
                f.write(bytes.data(), bytes.size());
                f.flush();
            }
            Control change_ctrl;
            bool changed_during_plan = false;
            change_ctrl.progress = [&](const Progress &progress) {
                if (progress.phase == "Plan recovery" && !changed_during_plan) {
                    std::fstream f(mutable_fixture, std::ios::in | std::ios::out | std::ios::binary);
                    f.seekp(20 * 4096 + 1024 + 16);
                    f.put(char(8));
                    f.flush();
                    require(bool(f), "modify dedicated synthetic fixture");
                    changed_during_plan = true;
                }
            };
            RecoveryRequest file_request;
            file_request.selected = {reference(c.records.at(17))};
            auto failed_file = recover_selection(mutable_fixture, dest, 0, file_request, {}, change_ctrl);
            require(changed_during_plan && failed_file.errors == 1 && failed_file.ok == 0 &&
                        failed_file.failed_files.size() == 1 && failed_file.failed_files.front().id == 17 &&
                        failed_file.mft_damaged == 1,
                    "actual recovery failure separated from scan, retry ref returned");
            require(!fs::exists(failed_file.session / "data" / "Sample-Files" / "test.txt"),
                    "changed file not published");
            require(hash_file(p, ctrl) == before, "original synthetic fixture unchanged");
            auto img = image_source(p, dest, {}, ctrl);
            require(img.ok == 1 && hash_file(img.session / "source.raw", ctrl) == before,
                    "RAW image byte equality");
            auto report = root / "report";
            fs::create_directory(report);
            auto v = compare_tree(dir, res.session / "data", report, {}, ctrl);
            require(v.ok == 1 && v.errors == 0, "compare SHA");
#endif
            rdr.reset();
            fs::remove_all(root);
        } catch (...) {
            fs::remove_all(root);
            throw;
        }
        std::cout << "All recovery engine tests passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
