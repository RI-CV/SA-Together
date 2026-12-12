#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace launcher::zip {

// One file or folder of an archive, as its central directory lists it.
struct Entry {
    std::string name;  // UTF-8, '/' between folders, as stored
    uint16_t method = 0;  // 0 stored, 8 deflated
    uint32_t crc = 0, packedSize = 0, size = 0, localOffset = 0;
    bool IsDir() const { return !name.empty() && name.back() == '/'; }
};

// Reads a .zip from the disk one entry at a time: the release package is over 500 MB, too much for one buffer of a
// 32-bit process.
class Reader {
public:
    Reader() = default;
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    ~Reader();

    bool Open(const std::wstring& path);
    void Close();
    const std::vector<Entry>& Entries() const { return m_entries; }
    // the entry's bytes, checked against its CRC
    bool Extract(const Entry& e, std::vector<uint8_t>& out);

private:
    bool ReadAt(uint64_t offset, void* buf, size_t size);
    HANDLE m_file = INVALID_HANDLE_VALUE;
    uint64_t m_size = 0;
    std::vector<Entry> m_entries;
};

// Raw deflate (RFC 1951) into a buffer of the known unpacked size.
bool Inflate(const uint8_t* in, size_t inSize, uint8_t* out, size_t outSize);

}  // namespace launcher::zip
