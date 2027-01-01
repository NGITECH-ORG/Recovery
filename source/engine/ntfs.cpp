#include "recovery.hpp"
#include <algorithm>
#include <cstring>
#include <cwctype>
#include <limits>
#include <set>
#include <sstream>
namespace ngi {
namespace {
u64 le(const Bytes &b, size_t at, size_t n) {
    if (n > 8 || at > b.size() || n > b.size() - at)
        throw Error("Truncated NTFS field");
    u64 x = 0;
    for (size_t i = 0; i < n; ++i)
        x |= u64(b[at + i]) << (i * 8);
    return x;
}
i64 signed_le(const Bytes &b, size_t at, size_t n) {
    u64 x = le(b, at, n);
    if (!n)
        throw Error("Empty signed field");
    if (n < 8 && (x & (u64(1) << (n * 8 - 1))))
        x |= (~u64(0)) << (n * 8);
    if (x <= u64(std::numeric_limits<i64>::max()))
        return i64(x);
    return -1 - i64(~x);
}
bool power(u64 x) {
    return x && !(x & (x - 1));
}
std::string utf16(const Bytes &b, size_t off, size_t count) {
    std::string s;
    for (size_t i = 0; i < count; ++i) {
        auto cp = le(b, off + 2 * i, 2);
        if (cp >= 0xd800 && cp <= 0xdbff) {
            if (++i >= count)
                throw Error("Invalid UTF16 surrogate");
            auto lo = le(b, off + 2 * i, 2);
            if (lo < 0xdc00 || lo > 0xdfff)
                throw Error("Invalid UTF16 surrogate");
            cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
        } else if (cp >= 0xdc00 && cp <= 0xdfff)
            throw Error("Invalid UTF16 surrogate");
        if (!cp || cp == '/' || cp == '\\')
            throw Error("Unsafe NTFS filename");
        if (cp < 0x80)
            s += char(cp);
        else if (cp < 0x800) {
            s += char(0xc0 | (cp >> 6));
            s += char(0x80 | (cp & 63));
        } else if (cp < 0x10000) {
            s += char(0xe0 | (cp >> 12));
            s += char(0x80 | ((cp >> 6) & 63));
            s += char(0x80 | (cp & 63));
        } else {
            s += char(0xf0 | (cp >> 18));
            s += char(0x80 | ((cp >> 12) & 63));
            s += char(0x80 | ((cp >> 6) & 63));
            s += char(0x80 | (cp & 63));
        }
    }
    return s;
}
// A torn sector outside the declared used bytes cannot affect parsed attributes.
// All sectors containing active metadata must have valid update sequences.
bool fixup(Bytes &b, u64 sector) {
    if (b.size() < 48 || std::memcmp(b.data(), "FILE", 4))
        throw Error("Missing FILE signature");
    auto pos = le(b, 4, 2), n = le(b, 6, 2);
    if (!sector || b.size() % sector || n != b.size() / sector + 1 || pos < 8 || pos + 2 * n > sector - 2)
        throw Error("Invalid update sequence array");
    auto token = le(b, pos, 2);
    auto used = le(b, 24, 4);
    bool partial = false;
    // Validate before altering bytes so failure leaves original diagnostic data available.
    for (u64 i = 1; i < n; ++i) {
        auto e = i * sector - 2;
        if (le(b, e, 2) != token) {
            if (i == 1 || used > (i - 1) * sector)
                throw Error("FILE fixup mismatch");
            partial = true;
        }
    }
    for (u64 i = 1; i < n; ++i) {
        auto e = i * sector - 2;
        if (le(b, e, 2) == token) {
            b[e] = b[pos + 2 * i];
            b[e + 1] = b[pos + 2 * i + 1];
        }
    }
    return partial;
}
// Recover plausible FILE_NAME attributes for FIND/DISPLAY only, not for extraction.
// A failed fixup may leave readable but stale/incorrect bytes, including names.
void diagnostic_names(const Bytes &b, Record &r) {
    if (b.size() < 56 || std::memcmp(b.data(), "FILE", 4))
        return;
    auto first = le(b, 20, 2), used = le(b, 24, 4);
    if (first < 48 || first % 8 || used > b.size() || first > used)
        return;
    r.seq = unsigned(le(b, 16, 2));
    r.used = (le(b, 22, 2) & 1) != 0;
    r.dir = (le(b, 22, 2) & 2) != 0;
    r.extension = le(b, 32, 8) != 0;
    for (size_t p = size_t(first); p + 24 <= used;) {
        auto type = le(b, p, 4), len = le(b, p + 4, 4);
        if (type == 0xffffffff || len < 24 || len % 8 || len > used - p)
            break;
        if (type == 0x30 && le(b, p + 8, 1) == 0) {
            auto vl = le(b, p + 16, 4), off = le(b, p + 20, 2);
            if (off >= 24 && off <= len && vl >= 66 && vl <= len - off) {
                size_t v = p + size_t(off);
                auto ref = le(b, v, 8), count = le(b, v + 64, 1), ns = le(b, v + 65, 1);
                if (count && ns <= 3 && 66 + count * 2 <= vl) {
                    try {
                        Name n{ref & 0xffffffffffffULL, unsigned(ref >> 48), unsigned(ns),
                               utf16(b, v + 66, size_t(count))};
                        if (std::none_of(r.names.begin(), r.names.end(), [&](const Name &x) {
                                return x.parent == n.parent && x.seq == n.seq && x.text == n.text;
                            }))
                            r.names.push_back(std::move(n));
                    } catch (const Error &) {
                    }
                }
            }
        }
        p += size_t(len);
    }
}
std::vector<Run> runs(const Bytes &b, size_t off, size_t end, u64 start, u64 last, u64 volume_clusters) {
    if (last < start || last == ~u64(0))
        throw Error("Invalid VCN range");
    std::vector<Run> r;
    u64 vcn = start, lcn = 0;
    bool terminated = false;
    while (off < end) {
        unsigned h = b[off++];
        if (!h) {
            terminated = true;
            break;
        }
        unsigned ls = h & 15, os = h >> 4;
        if (!ls || ls > 8 || os > 8 || ls + os > end - off)
            throw Error("Invalid mapping pair");
        u64 n = le(b, off, ls);
        off += ls;
        if (!n || n > last + 1 - vcn)
            throw Error("Invalid run length");
        if (os) {
            auto d = signed_le(b, off, os);
            if (d < 0) {
                u64 delta = u64(-(d + 1)) + 1;
                if (delta > lcn)
                    throw Error("Negative LCN");
                lcn -= delta;
            } else
                lcn = checked_add(lcn, u64(d));
            if (lcn >= volume_clusters || n > volume_clusters - lcn)
                throw Error("Run outside partition");
        }
        r.push_back({vcn, n, os ? lcn : 0, !os});
        off += os;
        vcn += n;
        if (r.size() > 1000000)
            throw Error("Excessive mapping pairs");
    }
    if (!terminated || vcn != last + 1)
        throw Error("Incomplete mapping pairs");
    return r;
}
std::string reason(const std::string &a, const std::string &b) {
    return a.empty() ? b : a + "; " + b;
}
} // namespace
Ntfs::Ntfs(Reader &r, u64 start) : reader(r) {
    if (start > r.size() || r.size() - start < 512)
        throw Error("Invalid partition offset");
    auto b = r.read(start, 512);
    if (std::memcmp(b.data() + 3, "NTFS    ", 8) || le(b, 510, 2) != 0xaa55)
        throw Error("Not an NTFS boot sector (check partition offset; BitLocker unsupported)");
    geom.offset = start;
    geom.sector = le(b, 11, 2);
    auto spc = le(b, 13, 1);
    if (!power(geom.sector) || geom.sector < 512 || geom.sector > 4096 || !power(spc) || spc > 128)
        throw Error("Unsupported NTFS geometry");
    geom.cluster = checked_mul(geom.sector, spc);
    geom.length = checked_mul(le(b, 40, 8), geom.sector);
    if (geom.length < geom.cluster || geom.length > r.size() - start)
        throw Error("NTFS partition extends outside source");
    geom.mft = le(b, 48, 8);
    geom.mirror = le(b, 56, 8);
    geom.serial = le(b, 72, 8);
    auto rc = signed_le(b, 64, 1);
    if (rc < 0) {
        if (rc < -20)
            throw Error("Invalid record size");
        geom.record = u64(1) << (-rc);
    } else
        geom.record = checked_mul(u64(rc), geom.cluster);
    if (!power(geom.record) || geom.record < geom.sector || geom.record > 65536 || geom.record % geom.sector)
        throw Error("Unsupported MFT record size");
    auto load = [&](u64 lcn) {
        u64 off = checked_mul(lcn, geom.cluster);
        if (off > geom.length || geom.record > geom.length - off)
            throw Error("MFT bootstrap outside partition");
        auto rec = parse(reader.read(checked_add(start, off), (size_t)geom.record), 0);
        if (!rec.valid || !rec.used || !rec.supported || !rec.data.present || rec.data.resident ||
            rec.data.size < geom.record || rec.data.initialized < rec.data.size ||
            rec.data.size % geom.record || rec.data.runs.empty() || rec.data.runs.front().sparse ||
            rec.data.runs.front().lcn != geom.mft)
            throw Error("Unsupported or damaged MFT bootstrap: " + rec.issue);
        for (auto &x : rec.data.runs)
            if (x.sparse)
                throw Error("Sparse MFT unsupported");
        return rec.data;
    };
    try {
        mft = load(geom.mft);
    } catch (const Error &) {
        mft = load(geom.mirror);
        mirror_used = true;
    }
    if (mft.size / geom.record > 10000000)
        throw Error("MFT exceeds safety limit (10 million records)");
}
Record Ntfs::parse(Bytes b, u64 id, bool keep) {
    Record r;
    r.id = id;
    try {
        r.partial_fixup = fixup(b, geom.sector);
        auto flags = le(b, 22, 2), attr = le(b, 20, 2), used = le(b, 24, 4), allocated = le(b, 28, 4);
        if (attr < 48 || attr % 8 || used > b.size() || allocated != b.size() || attr > used ||
            used - attr < 4)
            throw Error("Invalid FILE bounds");
        r.seq = (unsigned)le(b, 16, 2);
        r.used = (flags & 1) != 0;
        r.dir = (flags & 2) != 0;
        r.extension = le(b, 32, 8) != 0;
        r.supported = true;
        bool end = false;
        for (size_t p = (size_t)attr; p < used;) {
            if (used - p < 4)
                throw Error("Truncated attribute terminator");
            u64 type = le(b, p, 4);
            if (type == 0xffffffff) {
                end = true;
                break;
            }
            if (used - p < 16)
                throw Error("Truncated attribute header");
            auto len = le(b, p + 4, 4), non = le(b, p + 8, 1), nl = le(b, p + 9, 1), no = le(b, p + 10, 2),
                 af = le(b, p + 12, 2);
            if (len < (non ? 64 : 24) || len % 8 || len > used - p || non > 1)
                throw Error("Invalid attribute length");
            if (nl && (no < (non ? 64 : 24) || no > len || nl * 2 > len - no))
                throw Error("Invalid attribute name");
            auto unsupported = [&](const std::string &s) {
                r.supported = false;
                r.issue = reason(r.issue, s);
            };
            if (type == 0x20)
                unsupported("ATTRIBUTE_LIST / extension required");
            if (type == 0xc0)
                unsupported("Reparse point");
            if (type == 0x100)
                unsupported("Logged utility stream / possible EFS");
            u64 value = 0, vl = 0;
            if (!non) {
                vl = le(b, p + 16, 4);
                value = le(b, p + 20, 2);
                if (value < 24 || value > len || vl > len - value)
                    throw Error("Invalid resident value");
                value += p;
            }
            if (type == 0x10 && !non && vl >= 36) {
                auto f = le(b, value + 32, 4);
                if (f & 0x4000)
                    unsupported("Encrypted file attribute");
                if (f & 0x400)
                    unsupported("Reparse file attribute");
                if (f & 0x800)
                    unsupported("Compressed file attribute");
            }
            if (type == 0x30) {
                if (non || vl < 66)
                    throw Error("Bad FILE_NAME");
                auto ref = le(b, value, 8), n = le(b, value + 64, 1), ns = le(b, value + 65, 1);
                if (!n || ns > 3 || 66 + 2 * n > vl)
                    throw Error("Invalid FILE_NAME bounds");
                r.names.push_back({ref & 0xffffffffffffULL, unsigned(ref >> 48), unsigned(ns),
                                   utf16(b, value + 66, (size_t)n)});
            }
            if (type == 0x80) {
                if (nl) {
                    unsupported("ADS not supported");
                } else if (r.data.present) {
                    unsupported("Multiple unnamed DATA segments");
                } else {
                    r.data.present = true;
                    r.data.resident = !non;
                    if (af & (0x0001 | 0x4000))
                        unsupported("Compressed or encrypted DATA");
                    if (!non) {
                        r.data.size = r.data.initialized = vl;
                        if (keep)
                            r.data.value.assign(b.begin() + value, b.begin() + value + vl);
                    } else {
                        auto first = le(b, p + 16, 8), last = le(b, p + 24, 8), ro = le(b, p + 32, 2),
                             compression = le(b, p + 34, 2);
                        r.data.size = le(b, p + 48, 8);
                        r.data.initialized = le(b, p + 56, 8);
                        if (compression)
                            unsupported("NTFS compressed DATA");
                        if (first != 0) {
                            unsupported("DATA extent starts after VCN 0");
                        } else if (ro < 64 || ro >= len || r.data.initialized > r.data.size)
                            throw Error("Invalid DATA header");
                        else {
                            r.data.runs = runs(b, p + ro, p + len, first, last, geom.length / geom.cluster);
                            if (checked_mul(checked_add(last, 1), geom.cluster) < r.data.size)
                                throw Error("Runlist shorter than logical length");
                        }
                    }
                }
            }
            p += (size_t)len;
        }
        if (!end)
            throw Error("Missing attribute terminator");
        if (!r.dir && !r.data.present)
            r.supported = false, r.issue = reason(r.issue, "No unnamed DATA");
        if (r.extension)
            r.supported = false, r.issue = reason(r.issue, "Extension record");
        if (!r.used)
            r.supported = false, r.issue = reason(r.issue, "Deleted/historical record (not recovered)");
        r.valid = true;
        r.status = r.supported ? (r.partial_fixup ? "candidate-damaged" : "candidate") : "unsupported";
        if (r.partial_fixup)
            r.issue = reason(r.issue, "Fixup mismatch outside used FILE bytes; active metadata validated");
    } catch (const std::exception &e) {
        r.valid = false;
        r.supported = false;
        r.status = "damaged";
        r.issue = e.what();
        diagnostic_names(b, r);
        if (!r.names.empty())
            r.issue = reason(r.issue, "Unverified filename metadata; display only");
    }
    return r;
}
void Ntfs::stream(const Data &d, u64 off, void *out, size_t len) {
    if (!d.present || off > d.size || len > d.size - off)
        throw Error("Read beyond DATA stream");
    auto dest = (unsigned char *)out;
    if (d.resident) {
        if (off > d.value.size() || len > d.value.size() - off)
            throw Error("Missing resident DATA");
        std::memcpy(dest, d.value.data() + off, len);
        return;
    }
    while (len) {
        if (off >= d.initialized) {
            std::memset(dest, 0, len);
            return;
        }
        u64 vcn = off / geom.cluster, within = off % geom.cluster;
        auto it = std::upper_bound(d.runs.begin(), d.runs.end(), vcn,
                                   [](u64 v, const Run &run) { return v < run.vcn; });
        if (it == d.runs.begin())
            throw Error("Missing DATA mapping");
        --it;
        if (vcn - it->vcn >= it->count)
            throw Error("Gap in DATA mapping");
        auto avail = checked_mul(it->count - (vcn - it->vcn), geom.cluster) - within;
        size_t n = (size_t)std::min<u64>({u64(len), avail, d.initialized - off});
        if (it->sparse)
            std::memset(dest, 0, n);
        else {
            auto physical =
                checked_add(checked_mul(checked_add(it->lcn, vcn - it->vcn), geom.cluster), within);
            if (physical > geom.length || n > geom.length - physical)
                throw Error("DATA outside partition");
            reader.read(checked_add(geom.offset, physical), dest, n);
        }
        dest += n;
        off += n;
        len -= n;
    }
}
Record Ntfs::record(u64 id) {
    u64 off = checked_mul(id, geom.record);
    Bytes b((size_t)geom.record);
    stream(mft, off, b.data(), b.size());
    return parse(std::move(b), id);
}
Catalog Ntfs::scan(const Control &ctrl, u64 max) {
    Catalog c;
    c.geom = geom;
    c.mirror = mirror_used;
    u64 total = mft.size / geom.record;
    if (max)
        total = std::min(total, max);
    Progress p{"MFT scan", "", 0, total, 0, 0};
    const u64 batch = std::max<u64>(1, 1024 * 1024 / geom.record);
    for (u64 base = 0; base < total;) {
        ctrl.check();
        u64 count = std::min(batch, total - base);
        Bytes block((size_t)(count * geom.record));
        bool bulk = true;
        try {
            stream(mft, base * geom.record, block.data(), block.size());
        } catch (const Error &) {
            bulk = false;
        }
        for (u64 i = 0; i < count; ++i) {
            ctrl.check();
            Record r;
            auto id = base + i;
            try {
                Bytes b;
                if (bulk) {
                    auto j = (size_t)(i * geom.record);
                    b.assign(block.begin() + j, block.begin() + j + geom.record);
                } else {
                    b.resize((size_t)geom.record);
                    stream(mft, checked_mul(id, geom.record), b.data(), b.size());
                }
                // Uninitialized zero records are not a corruption report, even in the per-record fallback.
                if (std::all_of(b.begin(), b.end(), [](unsigned char x) { return !x; })) {
                    ++c.scanned;
                    continue;
                }
                r = parse(std::move(b), id, false);
            } catch (const std::exception &e) {
                r.id = id;
                r.status = "unreadable";
                r.issue = e.what();
                ++c.unreadable;
            }
            if (!r.valid || r.partial_fixup) {
                ++p.errors;
                if (r.status == "damaged" || r.partial_fixup)
                    ++c.damaged;
            } else
                ++p.ok;
            c.records.emplace(id, std::move(r));
            ++c.scanned;
        }
        base += count;
        p.done = base;
        ctrl.emit(p);
    }
    reconstruct(c);
    return c;
}
void reconstruct(Catalog &c) {
    auto name = [](const Record &r) -> const Name * {
        for (auto &n : r.names)
            if (n.name_space != 2)
                return &n;
        return r.names.empty() ? nullptr : &r.names.front();
    };
    std::map<u64, int> state;
    std::function<std::string(u64, unsigned)> resolve = [&](u64 id, unsigned depth) -> std::string {
        auto it = c.records.find(id);
        if (it == c.records.end())
            return {};
        auto &r = it->second;
        if (!r.valid || r.extension)
            return {};
        if (state[id] == 2)
            return r.full;
        if (state[id] == 1 || depth > 256)
            return {};
        state[id] = 1;
        const Name *n = name(r);
        if (id == 5 && r.dir && r.used)
            r.full = "/";
        else if (n) {
            auto parent = c.records.find(n->parent);
            std::string prefix;
            if (parent != c.records.end() && parent->second.dir && parent->second.used &&
                parent->second.seq == n->seq && n->parent != id)
                prefix = resolve(n->parent, depth + 1);
            if (prefix.empty()) {
                r.full = "/Orphans/" + std::to_string(id) + "/" + n->text;
                r.issue = reason(r.issue, "Unresolved parent or parent cycle");
                if (r.supported)
                    r.status = "orphan";
            } else {
                r.full = prefix + (prefix.back() == '/' ? "" : "/") + n->text;
                if (prefix.rfind("/Orphans/", 0) == 0) {
                    if (r.supported)
                        r.status = "orphan";
                    r.issue = reason(r.issue, "Unresolved ancestor");
                }
            }
            if (std::count_if(r.names.begin(), r.names.end(),
                              [](const Name &x) { return x.name_space != 2; }) > 1)
                r.issue = reason(r.issue, "Multiple names/hardlinks; primary path only");
        } else {
            r.full = "/Orphans/" + std::to_string(id);
            if (r.supported)
                r.status = "orphan";
            r.issue = reason(r.issue, "No filename");
        }
        state[id] = 2;
        return r.full;
    };
    for (auto &x : c.records)
        resolve(x.first, 0);

    // Independent best-effort name reconstruction, including torn directory records
    // and parent references whose sequence cannot be verified. Never used by recovery.
    std::map<u64, int> hint_state;
    std::function<std::string(u64, unsigned)> hint = [&](u64 id, unsigned depth) -> std::string {
        auto it = c.records.find(id);
        if (it == c.records.end() || depth > 256)
            return {};
        auto &r = it->second;
        if (!r.full.empty() && r.full.rfind("/Orphans/", 0) != 0)
            return r.full;
        if (hint_state[id] == 2)
            return r.hint_path;
        if (hint_state[id] == 1)
            return {};
        hint_state[id] = 1;
        auto n = name(r);
        if (n && !r.extension) {
            auto p = c.records.find(n->parent);
            std::string prefix;
            if (p != c.records.end() && p->second.dir && n->parent != id)
                prefix = hint(n->parent, depth + 1);
            // A relative fragment is intentional: don't invent a root/parent path.
            r.hint_path = prefix.empty() ? n->text : prefix + (prefix.back() == '/' ? "" : "/") + n->text;
        }
        hint_state[id] = 2;
        return r.hint_path;
    };
    for (auto &x : c.records)
        hint(x.first, 0);
}
namespace {
std::wstring normalize_search(const std::string &s) {
    auto w = wide(s);
    static const std::wstring upper = L"ĄĆĘŁŃÓŚŹŻ", lower = L"ąćęłńóśźż";
    for (auto &ch : w) {
        if (ch == L'\\')
            ch = L'/';
        else if (ch >= L'A' && ch <= L'Z')
            ch += L'a' - L'A';
        else if (ch > 127) {
            auto i = upper.find(ch);
            ch = i == std::wstring::npos ? std::towlower(ch) : lower[i];
        }
    }
    return w;
}
} // namespace
RecordSearch::RecordSearch(const std::string &query) : q(normalize_search(query)) {
    auto start = q.find_first_not_of(L" \t\r\n"), end = q.find_last_not_of(L" \t\r\n");
    if (start == std::wstring::npos) {
        q.clear();
        return;
    }
    q = q.substr(start, end - start + 1);
    if (q.size() > 2 && q[1] == L':' && q[2] == L'/')
        q.erase(0, 2);
}
bool RecordSearch::matches(const Record &r) const {
    if (q.empty())
        return true;
    auto has = [&](const std::string &s) {
        if (s.empty())
            return false;
        try {
            return normalize_search(s).find(q) != std::wstring::npos;
        } catch (const std::exception &) {
            return false;
        }
    };
    if (has(r.full) || has(r.hint_path) || has(r.status) || has(r.issue) ||
        has(std::to_string(r.id) + ":" + std::to_string(r.seq)))
        return true;
    for (const auto &n : r.names)
        if (has(n.text))
            return true;
    return false;
}
bool matches_record(const Record &r, const std::string &query) {
    return RecordSearch(query).matches(r);
}
void Ntfs::recover(const Record &expected, const std::function<void(const void *, size_t)> &write,
                   const Control &c) {
    auto r = record(expected.id);
    if (!r.valid || !expected.valid || !r.used || !r.supported || r.dir || r.seq != expected.seq ||
        !expected.supported || r.data.size != expected.data.size)
        throw Error("Record changed or unsupported");
    auto same = [&](const Record &a, const Record &b) {
        if (a.seq != b.seq || !a.valid || !b.valid || a.partial_fixup != b.partial_fixup ||
            a.used != b.used || a.supported != b.supported || a.data.size != b.data.size ||
            a.data.initialized != b.data.initialized || a.data.resident != b.data.resident ||
            a.data.runs.size() != b.data.runs.size() || a.names.size() != b.names.size())
            return false;
        for (size_t i = 0; i < a.names.size(); ++i) {
            auto &x = a.names[i];
            auto &y = b.names[i];
            if (x.parent != y.parent || x.seq != y.seq || x.text != y.text || x.name_space != y.name_space)
                return false;
        }
        for (size_t i = 0; i < a.data.runs.size(); ++i) {
            auto &x = a.data.runs[i];
            auto &y = b.data.runs[i];
            if (x.vcn != y.vcn || x.lcn != y.lcn || x.count != y.count || x.sparse != y.sparse)
                return false;
        }
        return true;
    };
    if (!same(r, expected))
        throw Error("Record mapping changed since scan");
    Bytes b(1024 * 1024);
    for (u64 off = 0; off < r.data.size;) {
        c.check();
        auto n = (size_t)std::min<u64>(b.size(), r.data.size - off);
        stream(r.data, off, b.data(), n);
        write(b.data(), n);
        off += n;
    }
    auto after = record(expected.id);
    if (!same(r, after) || r.data.value != after.data.value)
        throw Error("Record changed during recovery");
}
void catalog_csv(const Catalog &c, const fs::path &out, bool scan_errors_only) {
    Output f(out);
    auto line = [&](const std::string &s) { f.write(s.data(), s.size()); };
    line("\xEF\xBB\xBFmft,sequence,in_use,directory,bytes,status,path,issue,hint_path,partial_fixup,filename_"
         "hints\r\n");
    for (auto &x : c.records) {
        auto &r = x.second;
        if (scan_errors_only && r.status != "unreadable" && r.status != "damaged" && !r.partial_fixup)
            continue;
        std::string names;
        for (const auto &n : r.names)
            names += (names.empty() ? "" : " | ") + n.text;
        line(std::to_string(r.id) + "," + std::to_string(r.seq) + "," + std::to_string(r.used) + "," +
             std::to_string(r.dir) + "," + std::to_string(r.data.size) + "," + csv(r.status) + "," +
             csv(r.full) + "," + csv(r.issue) + "," + csv(r.hint_path) + "," +
             std::to_string(r.partial_fixup) + "," + csv(names) + "\r\n");
    }
    f.flush();
}
void catalog_summary(const Catalog &c, const fs::path &source, const fs::path &output) {
    Output f(output);
    auto s = "{\n  \"version\": \"" NGI_VERSION "\",\n  \"source\": " + json(pathstr(source)) +
             ",\n  \"warning\": \"MFT only; no index or allocation audit; data integrity not established; "
             "live reads non-atomic\",\n  \"volume_serial\": " +
             std::to_string(c.geom.serial) + ",\n  \"partition_offset\": " + std::to_string(c.geom.offset) +
             ",\n  \"partition_bytes\": " + std::to_string(c.geom.length) +
             ",\n  \"sector_bytes\": " + std::to_string(c.geom.sector) +
             ",\n  \"cluster_bytes\": " + std::to_string(c.geom.cluster) +
             ",\n  \"record_bytes\": " + std::to_string(c.geom.record) +
             ",\n  \"scanned\": " + std::to_string(c.scanned) +
             ",\n  \"catalog_records\": " + std::to_string(c.records.size()) +
             ",\n  \"unreadable\": " + std::to_string(c.unreadable) +
             ",\n  \"damaged\": " + std::to_string(c.damaged) +
             ",\n  \"bootstrap_from_mirror\": " + (c.mirror ? "true" : "false") + "\n}\n";
    f.write(s.data(), s.size());
    f.flush();
}

} // namespace ngi
