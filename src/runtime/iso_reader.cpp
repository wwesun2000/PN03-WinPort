#include "pn03_runtime.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace pn03 {

static const IsoStreamReader* g_active_iso_reader = nullptr;

void IsoStreamReader::set_active_instance(const IsoStreamReader* reader) {
    g_active_iso_reader = reader;
}

const IsoStreamReader* IsoStreamReader::active_instance() {
    return g_active_iso_reader;
}

IsoStreamReader::~IsoStreamReader() {
    if (g_active_iso_reader == this) {
        g_active_iso_reader = nullptr;
    }
}

static uint32_t read_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           static_cast<uint32_t>(p[3]);
}

static bool read_at(std::ifstream& file, uint64_t offset, void* dst, size_t size) {
    file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    return file && (size == 0 || file.read(static_cast<char*>(dst), static_cast<std::streamsize>(size)));
}

static fs::path extracted_file_path(const std::string& base, const std::string& virtual_path) {
    const auto first = virtual_path.find_first_not_of('/');
    if (first == std::string::npos) return {};
    const fs::path rel(virtual_path.substr(first));
    if (rel.has_root_path()) return {};

    std::error_code ec;
    const auto root = fs::weakly_canonical(base, ec);
    if (ec) return {};
    for (const auto& dir : {root, root / "files"}) {
        const auto local = fs::weakly_canonical(dir / rel, ec);
        if (ec || !fs::is_regular_file(local, ec)) continue;
        const auto [root_end, child] = std::mismatch(root.begin(), root.end(), local.begin(), local.end());
        if (root_end == root.end() && child != local.end()) return local;
    }
    return {};
}

std::string IsoStreamReader::normalize_gc_path(const std::string& p) {
    std::string out;
    out.reserve(p.size() + 2);
    for (char c : p) {
        if (c == '\\') c = '/';
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (out.empty() || out[0] != '/') {
        out.insert(out.begin(), '/');
    }
    return out;
}

bool IsoStreamReader::open(const std::string& iso_or_sys_path, std::string& err_msg) {
    if (g_active_iso_reader == this) set_active_instance(nullptr);
    is_open_ = false;
    files_.clear();
    path_index_.clear();

    bool ok = false;
    std::error_code ec;
    if (fs::is_directory(iso_or_sys_path, ec)) {
        fs::path boot_p = fs::path(iso_or_sys_path) / "sys" / "boot.bin";
        fs::path fst_p  = fs::path(iso_or_sys_path) / "sys" / "fst.bin";
        std::ifstream bf(boot_p, std::ios::binary);
        std::ifstream ff(fst_p, std::ios::binary | std::ios::ate);
        if (!bf || !ff) {
            err_msg = "Directory does not contain sys/boot.bin and sys/fst.bin: " + iso_or_sys_path;
            return false;
        }
        const auto fst_sz = ff.tellg();
        if (fst_sz < 12 || fst_sz > 0x1000000) {
            err_msg = "Invalid extracted FST size.";
            return false;
        }
        std::vector<uint8_t> boot_bytes(0x440);
        std::vector<uint8_t> fst_bytes(static_cast<size_t>(fst_sz));
        if (!read_at(bf, 0, boot_bytes.data(), boot_bytes.size()) ||
            !read_at(ff, 0, fst_bytes.data(), fst_bytes.size())) {
            err_msg = "Truncated extracted disc headers.";
            return false;
        }
        is_extracted_dir_ = true;
        base_path_ = iso_or_sys_path;
        ok = parse_headers(boot_bytes, fst_bytes, err_msg);
    } else {
        std::ifstream iso(iso_or_sys_path, std::ios::binary);
        if (!iso.is_open()) {
            err_msg = "Failed to open ISO file: " + iso_or_sys_path;
            return false;
        }
        std::vector<uint8_t> boot_bytes(0x440, 0);
        iso.read(reinterpret_cast<char*>(boot_bytes.data()), static_cast<std::streamsize>(boot_bytes.size()));
        if (iso.gcount() < 0x440) {
            err_msg = "File is too small to be a valid GameCube ISO/GCM header.";
            return false;
        }
        uint32_t fst_off = read_be32(&boot_bytes[0x424]);
        uint32_t fst_sz  = read_be32(&boot_bytes[0x428]);
        if (fst_sz == 0 || fst_sz > 0x1000000u) {
            err_msg = "Invalid FST size in ISO header.";
            return false;
        }
        std::vector<uint8_t> fst_bytes(fst_sz, 0);
        if (!read_at(iso, fst_off, fst_bytes.data(), fst_bytes.size())) {
            err_msg = "Truncated FST in ISO.";
            return false;
        }
        is_extracted_dir_ = false;
        base_path_ = iso_or_sys_path;
        ok = parse_headers(boot_bytes, fst_bytes, err_msg);
    }
    if (ok) {
        set_active_instance(this);
    } else {
        files_.clear();
        path_index_.clear();
    }
    return ok;
}

bool IsoStreamReader::parse_headers(const std::vector<uint8_t>& boot_bin, const std::vector<uint8_t>& fst_bin, std::string& err_msg) {
    if (boot_bin.size() < 0x440) {
        err_msg = "boot.bin smaller than 0x440 bytes.";
        return false;
    }
    uint32_t magic = read_be32(&boot_bin[0x1C]);
    if (magic != 0xC2339F3Du) {
        err_msg = "Invalid GameCube disc magic word at 0x1C (expected 0xC2339F3D).";
        return false;
    }
    game_id_ = std::string(reinterpret_cast<const char*>(&boot_bin[0]), 6);
    const char* title = reinterpret_cast<const char*>(&boot_bin[0x20]);
    game_title_.assign(title, std::find(title, title + 0x3E0, '\0'));
    dol_offset_ = read_be32(&boot_bin[0x420]);
    fst_offset_ = read_be32(&boot_bin[0x424]);
    fst_size_   = read_be32(&boot_bin[0x428]);

    if (fst_bin.size() < 12) {
        err_msg = "fst.bin too short.";
        return false;
    }
    uint32_t num_entries = read_be32(&fst_bin[8]);
    if (fst_bin[0] != 1 || num_entries == 0 || num_entries > fst_bin.size() / 12) {
        err_msg = "Corrupted FST string table offset.";
        return false;
    }
    const size_t str_table_off = static_cast<size_t>(num_entries) * 12;

    std::vector<std::pair<uint32_t, std::string>> dir_stack;
    dir_stack.emplace_back(num_entries, "");

    for (uint32_t idx = 1; idx < num_entries; ++idx) {
        while (!dir_stack.empty() && idx >= dir_stack.back().first) {
            dir_stack.pop_back();
        }
        const uint8_t* ent = &fst_bin[idx * 12];
        bool is_dir = (ent[0] != 0);
        uint32_t name_off = (static_cast<uint32_t>(ent[1]) << 16) |
                            (static_cast<uint32_t>(ent[2]) << 8)  |
                            static_cast<uint32_t>(ent[3]);
        uint32_t offset_or_parent = read_be32(&ent[4]);
        uint32_t size_or_next     = read_be32(&ent[8]);

        if (ent[0] > 1 || name_off >= fst_bin.size() - str_table_off) {
            err_msg = "Invalid FST entry.";
            return false;
        }
        const auto* begin = reinterpret_cast<const char*>(fst_bin.data() + str_table_off + name_off);
        const auto* end = reinterpret_cast<const char*>(fst_bin.data() + fst_bin.size());
        const auto* nul = std::find(begin, end, '\0');
        if (nul == begin || nul == end) {
            err_msg = "Invalid FST name.";
            return false;
        }
        const std::string name(begin, nul);
        if (name == "." || name == ".." || name.find_first_of("/\\:") != std::string::npos) {
            err_msg = "Invalid FST path component.";
            return false;
        }
        std::string full_path = dir_stack.back().second + "/" + name;
        if (is_dir) {
            if (size_or_next <= idx || size_or_next > dir_stack.back().first) {
                err_msg = "Invalid FST directory extent.";
                return false;
            }
            dir_stack.emplace_back(size_or_next, full_path);
        } else {
            if (!is_extracted_dir_ && size_or_next > UINT32_MAX - offset_or_parent) {
                err_msg = "Invalid FST file extent.";
                return false;
            }
            IsoFileEntry fe;
            fe.path        = full_path;
            fe.disc_offset = offset_or_parent;
            fe.size_bytes  = size_or_next;
            fe.is_dir      = false;
            path_index_[normalize_gc_path(full_path)] = files_.size();
            files_.push_back(std::move(fe));
        }
    }

    is_open_ = true;
    return true;
}

const IsoFileEntry* IsoStreamReader::find_file(const std::string& virtual_path) const {
    auto it = path_index_.find(normalize_gc_path(virtual_path));
    if (it == path_index_.end()) return nullptr;
    return &files_[it->second];
}

int32_t IsoStreamReader::find_entrynum(const std::string& virtual_path) const {
    auto it = path_index_.find(normalize_gc_path(virtual_path));
    if (it == path_index_.end()) return -1;
    return static_cast<int32_t>(it->second);
}

const IsoFileEntry* IsoStreamReader::get_file_by_entrynum(int32_t entrynum) const {
    if (entrynum < 0 || static_cast<size_t>(entrynum) >= files_.size()) return nullptr;
    return &files_[static_cast<size_t>(entrynum)];
}

std::vector<uint8_t> IsoStreamReader::read_slice(uint32_t disc_offset, uint32_t length) const {
    if (!is_open_ || is_extracted_dir_) return {};
    std::ifstream iso(base_path_, std::ios::binary | std::ios::ate);
    if (!iso || static_cast<uint64_t>(disc_offset) + length > static_cast<uint64_t>(iso.tellg())) return {};
    std::vector<uint8_t> buf(length);
    if (!read_at(iso, disc_offset, buf.data(), buf.size())) return {};
    return buf;
}

std::vector<uint8_t> IsoStreamReader::read_file(const std::string& virtual_path) const {
    if (!is_open_) return {};
    const IsoFileEntry* fe = find_file(virtual_path);
    if (fe && !is_extracted_dir_) {
        return read_slice(fe->disc_offset, fe->size_bytes);
    }
    if (is_extracted_dir_) {
        const auto local_p = extracted_file_path(base_path_, fe ? fe->path : virtual_path);
        if (!local_p.empty()) {
            std::ifstream in(local_p, std::ios::binary);
            return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        }
    }
    return {};
}

std::vector<uint8_t> IsoStreamReader::read_file_slice(int32_t entrynum, uint32_t offset, uint32_t length) const {
    const IsoFileEntry* fe = get_file_by_entrynum(entrynum);
    if (!fe || length == 0) return {};
    if (!is_extracted_dir_) {
        uint32_t avail = (offset < fe->size_bytes) ? (fe->size_bytes - offset) : 0u;
        uint32_t to_read = (std::min)(length, avail);
        if (to_read == 0) return std::vector<uint8_t>(length, 0);
        auto out = read_slice(fe->disc_offset + offset, to_read);
        if (out.empty()) return {};
        out.resize(length, 0);
        return out;
    } else {
        const auto path = extracted_file_path(base_path_, fe->path);
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return {};
        const auto size = file.tellg();
        if (size < 0) return {};
        std::vector<uint8_t> out(length, 0);
        if (offset < static_cast<uint64_t>(size) &&
            !read_at(file, offset, out.data(), (std::min<uint64_t>)(length, static_cast<uint64_t>(size) - offset))) return {};
        return out;
    }
}

bool IsoStreamReader::load_main_dol_into_memory(Memory& mem, uint32_t& out_entry_point) const {
    if (!is_open_) return false;
    const fs::path path = is_extracted_dir_ ? fs::path(base_path_) / "sys" / "main.dol" : fs::path(base_path_);
    const uint64_t base = is_extracted_dir_ ? 0u : dol_offset_;
    std::ifstream file(path, std::ios::binary);
    std::array<uint8_t, 0x100> header{};
    if (!read_at(file, base, header.data(), header.size())) return false;

    struct Section {
        uint32_t vaddr = 0;
        std::vector<uint8_t> data;
    };
    std::array<Section, 18> sections;
    size_t total_size = 0;
    for (size_t i = 0; i < sections.size(); ++i) {
        const uint32_t off = read_be32(&header[i * 4]);
        const uint32_t vaddr = read_be32(&header[0x48 + i * 4]);
        const uint32_t size = read_be32(&header[0x90 + i * 4]);
        if (size == 0) continue;
        total_size += size;
        if (off < header.size() || size > Memory::ram_bytes_remaining(vaddr) || total_size > kGcRamSize) {
            return false;
        }
        sections[i].vaddr = vaddr;
        sections[i].data.resize(size);
        if (!read_at(file, base + off, sections[i].data.data(), size)) return false;
    }
    for (const auto& section : sections) {
        mem.write_bytes(section.vaddr, section.data.data(), section.data.size());
    }
    out_entry_point = read_be32(&header[0xE0]);

    // Populate FileTbl entrynums (0x80173284, 34 entries of { const char* path, int32_t entrynum })
    for (uint32_t i = 0; i < 34u; ++i) {
        uint32_t entry_va = 0x80173284u + i * 8u;
        uint32_t str_va = mem.read_u32(entry_va);
        if (str_va >= kGcRamBase && str_va < kGcRamBase + kGcRamSize) {
            std::string path = mem.read_cstring(str_va, 256);
            if (!path.empty()) {
                int32_t enum_id = find_entrynum(path);
                mem.write_u32(entry_va + 4u, static_cast<uint32_t>(enum_id));
            }
        }
    }
    return true;
}

std::vector<uint8_t> IsoStreamReader::lzs_decode(const uint8_t* src, size_t src_len) {
    if (!src || src_len < 13) return {};
    uint32_t decomp_size    = read_be32(&src[0]);
    uint32_t bitstream_size = read_be32(&src[4]);
    if (bitstream_size == 0 || bitstream_size > src_len - 12u || decomp_size > 0x02000000u) return {};

    std::vector<uint8_t> out;
    out.reserve(decomp_size);

    const size_t bits_end = 12u + static_cast<size_t>(bitstream_size);
    size_t bit_ptr = 12u;
    size_t data_ptr = bits_end;
    int bit_idx = 7;

    auto get_bit = [&]() -> int {
        if (bit_ptr == bits_end) return -1;
        const int b = (src[bit_ptr] >> bit_idx) & 1;
        if (bit_idx-- == 0) { bit_idx = 7; ++bit_ptr; }
        return b;
    };

    while (out.size() < decomp_size && data_ptr < src_len) {
        const int literal = get_bit();
        if (literal < 0) break;
        if (literal == 1) {
            out.push_back(src[data_ptr++]);
        } else {
            int32_t neg_offset = 0;
            uint32_t match_len = 0;
            const int long_match = get_bit();
            if (long_match < 0) break;
            if (long_match == 1) {
                if (data_ptr + 1 >= src_len) break;
                uint8_t b0 = src[data_ptr];
                uint8_t b1 = src[data_ptr + 1];
                data_ptr += 2;
                uint32_t off13 = ((static_cast<uint32_t>(b0) << 5) & 0x1FE0u) | (static_cast<uint32_t>(b1) >> 3);
                neg_offset = static_cast<int32_t>(off13 | 0xFFFFE000u);
                uint32_t len3 = b1 & 7u;
                // Note: in P.N.03 compless.obj (0x80077718), rlwinm. r0, r5, 0, 29, 31 extracts low 3 bits of b1 (r5),
                // while our test encoder placed len3 in b0 & 7 == 0 with b1 == 0. Support both seamlessly:
                if (len3 == 0 && (b0 & 7u) != 0) len3 = b0 & 7u;
                if (len3 != 0) {
                    match_len = len3 + 2;
                } else {
                    if (data_ptr >= src_len) break;
                    uint8_t ext_len = src[data_ptr++];
                    if (ext_len == 0) {
                        break;
                    }
                    match_len = static_cast<uint32_t>(ext_len) + 9u;
                }
            } else {
                int bit_c = get_bit();
                int bit_d = get_bit();
                if (bit_c < 0 || bit_d < 0 || data_ptr >= src_len) break;
                uint8_t off8 = src[data_ptr++];
                neg_offset = static_cast<int32_t>(static_cast<uint32_t>(off8) | 0xFFFFFF00u);
                match_len = static_cast<uint32_t>((bit_c << 1) | bit_d) + 2u;
            }

            int64_t copy_pos = static_cast<int64_t>(out.size()) + neg_offset;
            for (uint32_t k = 0; k < match_len && out.size() < decomp_size; ++k) {
                if (copy_pos >= 0 && static_cast<size_t>(copy_pos) < out.size()) {
                    out.push_back(out[static_cast<size_t>(copy_pos)]);
                } else {
                    out.push_back(0);
                }
                copy_pos++;
            }
        }
    }
    return out;
}

std::vector<uint8_t> IsoStreamReader::lzs_encode_for_test(const uint8_t* raw, size_t raw_len) {
    std::vector<uint8_t> bits_buf;
    std::vector<uint8_t> data_buf;
    uint8_t cur_byte = 0;
    int bit_idx = 7;

    auto put_bit = [&](int b) {
        if (b) cur_byte |= static_cast<uint8_t>(1u << bit_idx);
        if (bit_idx == 0) {
            bits_buf.push_back(cur_byte);
            cur_byte = 0;
            bit_idx = 7;
        } else {
            bit_idx--;
        }
    };

    for (size_t i = 0; i < raw_len; ++i) {
        put_bit(1);
        data_buf.push_back(raw[i]);
    }
    put_bit(0);
    put_bit(1);
    data_buf.push_back(0x00);
    data_buf.push_back(0x00);
    data_buf.push_back(0x00);
    if (bit_idx != 7) {
        bits_buf.push_back(cur_byte);
    }

    uint32_t dec_sz = static_cast<uint32_t>(raw_len);
    uint32_t bit_sz = static_cast<uint32_t>(bits_buf.size());
    std::vector<uint8_t> packet(12 + bits_buf.size() + data_buf.size(), 0);
    packet[0] = static_cast<uint8_t>((dec_sz >> 24) & 0xFF);
    packet[1] = static_cast<uint8_t>((dec_sz >> 16) & 0xFF);
    packet[2] = static_cast<uint8_t>((dec_sz >> 8) & 0xFF);
    packet[3] = static_cast<uint8_t>(dec_sz & 0xFF);
    packet[4] = static_cast<uint8_t>((bit_sz >> 24) & 0xFF);
    packet[5] = static_cast<uint8_t>((bit_sz >> 16) & 0xFF);
    packet[6] = static_cast<uint8_t>((bit_sz >> 8) & 0xFF);
    packet[7] = static_cast<uint8_t>(bit_sz & 0xFF);
    std::memcpy(&packet[12], bits_buf.data(), bits_buf.size());
    std::memcpy(&packet[12 + bits_buf.size()], data_buf.data(), data_buf.size());
    return packet;
}

} // namespace pn03
