#include "shared/lib/zip/Zip.h"

#include <cstring>

#include "common/lib/util/Util.h"

namespace launcher::zip {

namespace {

uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t U32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// ---------------------------------------------------------------- inflate (canonical Huffman, as zlib's puff)
struct Huffman {
    uint16_t counts[16];
    uint16_t symbols[288];
};

struct Bits {
    const uint8_t* p;
    const uint8_t* end;
    uint32_t buf = 0;
    int count = 0;
    bool overrun = false;

    int Bit() {
        if (!count) {
            if (p >= end) {
                overrun = true;
                return 0;
            }
            buf = *p++;
            count = 8;
        }
        int b = buf & 1;
        buf >>= 1;
        --count;
        return b;
    }
    uint32_t Get(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) v |= (uint32_t)Bit() << i;
        return v;
    }
};

void Build(Huffman& h, const uint8_t* lengths, int n) {
    memset(h.counts, 0, sizeof h.counts);
    for (int i = 0; i < n; ++i) h.counts[lengths[i]]++;
    h.counts[0] = 0;
    uint16_t offs[16];
    offs[1] = 0;
    for (int len = 1; len < 15; ++len) offs[len + 1] = offs[len] + h.counts[len];
    for (int sym = 0; sym < n; ++sym)
        if (lengths[sym]) h.symbols[offs[lengths[sym]]++] = (uint16_t)sym;
}

int Decode(Bits& b, const Huffman& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
        code |= b.Bit();
        int count = h.counts[len];
        if (code - count < first) return h.symbols[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

const uint16_t kLenBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131,
                             163, 195, 227, 258};
const uint8_t kLenExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537,
                              2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool Codes(Bits& b, const Huffman& lit, const Huffman& dist, uint8_t* out, size_t outSize, size_t& pos) {
    for (;;) {
        int sym = Decode(b, lit);
        if (sym < 0 || b.overrun) return false;
        if (sym < 256) {
            if (pos >= outSize) return false;
            out[pos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) return false;
            size_t len = kLenBase[sym] + b.Get(kLenExtra[sym]);
            int ds = Decode(b, dist);
            if (ds < 0 || ds >= 30) return false;
            size_t d = kDistBase[ds] + b.Get(kDistExtra[ds]);
            if (b.overrun || d > pos || len > outSize - pos) return false;
            uint8_t* to = out + pos;
            const uint8_t* from = to - d;
            for (size_t i = 0; i < len; ++i) to[i] = from[i];  // may overlap: byte by byte
            pos += len;
        }
    }
}

}  // namespace

bool Inflate(const uint8_t* in, size_t inSize, uint8_t* out, size_t outSize) {
    Bits b{in, in + inSize};
    size_t pos = 0;
    int last;
    do {
        last = b.Bit();
        int type = (int)b.Get(2);
        if (b.overrun) return false;
        if (type == 0) {  // stored: the rest of the current byte is skipped
            b.count = 0;
            if (b.end - b.p < 4) return false;
            uint16_t len = U16(b.p), nlen = U16(b.p + 2);
            b.p += 4;
            if ((uint16_t)~nlen != len || (size_t)(b.end - b.p) < len || len > outSize - pos) return false;
            memcpy(out + pos, b.p, len);
            b.p += len;
            pos += len;
        } else if (type == 1) {
            static Huffman fixedLit, fixedDist;
            static bool built = false;
            if (!built) {
                uint8_t l[288];
                int i = 0;
                for (; i < 144; ++i) l[i] = 8;
                for (; i < 256; ++i) l[i] = 9;
                for (; i < 280; ++i) l[i] = 7;
                for (; i < 288; ++i) l[i] = 8;
                Build(fixedLit, l, 288);
                for (i = 0; i < 30; ++i) l[i] = 5;
                Build(fixedDist, l, 30);
                built = true;
            }
            if (!Codes(b, fixedLit, fixedDist, out, outSize, pos)) return false;
        } else if (type == 2) {
            int nlen = (int)b.Get(5) + 257, ndist = (int)b.Get(5) + 1, ncode = (int)b.Get(4) + 4;
            if (nlen > 286 || ndist > 30) return false;
            static const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            uint8_t lengths[320] = {};
            for (int i = 0; i < ncode; ++i) lengths[kOrder[i]] = (uint8_t)b.Get(3);
            Huffman lencode;
            Build(lencode, lengths, 19);
            int idx = 0;
            while (idx < nlen + ndist) {
                int sym = Decode(b, lencode);
                if (sym < 0 || b.overrun) return false;
                if (sym < 16) {
                    lengths[idx++] = (uint8_t)sym;
                    continue;
                }
                uint8_t value = 0;
                int repeat;
                if (sym == 16) {
                    if (!idx) return false;
                    value = lengths[idx - 1];
                    repeat = 3 + (int)b.Get(2);
                } else if (sym == 17) {
                    repeat = 3 + (int)b.Get(3);
                } else {
                    repeat = 11 + (int)b.Get(7);
                }
                if (idx + repeat > nlen + ndist) return false;
                while (repeat--) lengths[idx++] = value;
            }
            if (!lengths[256]) return false;
            Huffman lit, dist;
            Build(lit, lengths, nlen);
            Build(dist, lengths + nlen, ndist);
            if (!Codes(b, lit, dist, out, outSize, pos)) return false;
        } else {
            return false;
        }
    } while (!last);
    return pos == outSize;
}

// ---------------------------------------------------------------- reader
Reader::~Reader() { Close(); }

void Reader::Close() {
    if (m_file != INVALID_HANDLE_VALUE) CloseHandle(m_file);
    m_file = INVALID_HANDLE_VALUE;
    m_entries.clear();
}

bool Reader::ReadAt(uint64_t offset, void* buf, size_t size) {
    if (offset + size > m_size) return false;
    LARGE_INTEGER at;
    at.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(m_file, at, nullptr, FILE_BEGIN)) return false;
    auto* p = (uint8_t*)buf;
    while (size) {
        DWORD chunk = size > (1u << 24) ? (1u << 24) : (DWORD)size, got = 0;
        if (!ReadFile(m_file, p, chunk, &got, nullptr) || got != chunk) return false;
        p += got;
        size -= got;
    }
    return true;
}

bool Reader::Open(const std::wstring& path) {
    Close();
    m_file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN,
                         nullptr);
    if (m_file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(m_file, &size) || size.QuadPart < 22) return Close(), false;
    m_size = (uint64_t)size.QuadPart;
    // the end of central directory record: 22 bytes and a comment of up to 64 KB
    size_t tail = (size_t)(m_size < 22 + 65535 ? m_size : 22 + 65535);
    std::vector<uint8_t> end(tail);
    if (!ReadAt(m_size - tail, end.data(), tail)) return Close(), false;
    const uint8_t* eocd = nullptr;
    for (size_t i = tail - 22 + 1; i-- > 0;)
        if (U32(&end[i]) == 0x06054B50) {
            eocd = &end[i];
            break;
        }
    if (!eocd) return Close(), false;
    uint16_t count = U16(eocd + 10);
    uint32_t cdSize = U32(eocd + 12), cdOffset = U32(eocd + 16);
    std::vector<uint8_t> cd(cdSize);
    if (!ReadAt(cdOffset, cd.data(), cdSize)) return Close(), false;
    size_t at = 0;
    for (uint16_t i = 0; i < count; ++i) {
        if (at + 46 > cd.size() || U32(&cd[at]) != 0x02014B50) return Close(), false;
        const uint8_t* h = &cd[at];
        Entry e;
        e.method = U16(h + 10);
        e.crc = U32(h + 16);
        e.packedSize = U32(h + 20);
        e.size = U32(h + 24);
        uint16_t nameLen = U16(h + 28), extraLen = U16(h + 30), commentLen = U16(h + 32);
        e.localOffset = U32(h + 42);
        if (at + 46 + nameLen > cd.size()) return Close(), false;
        e.name.assign((const char*)h + 46, nameLen);
        for (char& c : e.name)
            if (c == '\\') c = '/';
        m_entries.push_back(std::move(e));
        at += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

bool Reader::Extract(const Entry& e, std::vector<uint8_t>& out) {
    out.clear();
    uint8_t local[30];
    if (!ReadAt(e.localOffset, local, sizeof local) || U32(local) != 0x04034B50) return false;
    uint64_t data = (uint64_t)e.localOffset + 30 + U16(local + 26) + U16(local + 28);
    out.resize(e.size);
    if (e.method == 0) {
        if (e.packedSize != e.size || !ReadAt(data, out.data(), e.size)) return false;
    } else if (e.method == 8) {
        std::vector<uint8_t> packed(e.packedSize);
        if (!ReadAt(data, packed.data(), packed.size())) return false;
        if (!Inflate(packed.data(), packed.size(), out.data(), out.size())) return false;
    } else {
        return false;
    }
    return coop::Crc32(out.data(), out.size()) == e.crc;
}

}  // namespace launcher::zip
