// T5d9a: set the stack reserve/commit of a PE32+ executable.
//
// Why this exists
// ---------------
// The guest's static initialisers reserve one very large stack frame (a
// single "sub rsp, 0x40018" -- 256 KiB -- for libminecraftpe.so's
// sine-table builder). Windows grows a thread stack one guard page at a
// time, and only while the faulting address stays close to the stack
// pointer, so such a frame faults instead of extending the stack. Linux
// grows the stack mapping across a 1 MiB guard gap, which is why the same
// guest code runs on Android.
//
// Both linkers that are used here (lld and bfd) write only the stack
// *reserve* into the PE header and leave SizeOfStackCommit at 4 KiB, so
// the main thread's stack stays commit-on-demand and a large frame still
// faults. This tool writes both fields after the link, which makes the
// main thread's stack fully committed and therefore tolerant of a frame
// that jumps past the guard page.
//
// Usage: pe_stack_patch <exe> <reserve-hex> <commit-hex>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

// Offsets inside the PE32+ optional header. The optional header starts
// right after the COFF header.
constexpr size_t kOptionalHeaderStackReserve = 0x48;
constexpr size_t kOptionalHeaderStackCommit = 0x50;

uint16_t read_u16(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

uint32_t read_u32(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint32_t>(data[offset]) |
           (static_cast<uint32_t>(data[offset + 1]) << 8) |
           (static_cast<uint32_t>(data[offset + 2]) << 16) |
           (static_cast<uint32_t>(data[offset + 3]) << 24);
}

uint64_t read_u64(const std::vector<uint8_t>& data, size_t offset) {
    uint64_t value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | data[offset + static_cast<size_t>(i)];
    }
    return value;
}

void write_u64(std::vector<uint8_t>& data, size_t offset, uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        data[offset + static_cast<size_t>(i)] =
            static_cast<uint8_t>((value >> (8 * i)) & 0xff);
    }
}

bool parse_size(const char* text, uint64_t* out) {
    char* end = nullptr;
    unsigned long long value = std::strtoull(text, &end, 0);
    if (!end || *end != '\0') return false;
    *out = value;
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: pe_stack_patch <exe> <reserve> <commit>\n");
        return 2;
    }
    uint64_t reserve = 0;
    uint64_t commit = 0;
    if (!parse_size(argv[2], &reserve) || !parse_size(argv[3], &commit)) {
        std::fprintf(stderr, "pe_stack_patch: bad size argument\n");
        return 2;
    }

    std::vector<uint8_t> data;
    {
        FILE* file = std::fopen(argv[1], "rb");
        if (!file) {
            std::fprintf(stderr, "pe_stack_patch: cannot open %s\n", argv[1]);
            return 3;
        }
        std::fseek(file, 0, SEEK_END);
        long size = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        if (size <= 0) {
            std::fclose(file);
            std::fprintf(stderr, "pe_stack_patch: %s is empty\n", argv[1]);
            return 3;
        }
        data.resize(static_cast<size_t>(size));
        size_t got = std::fread(data.data(), 1, data.size(), file);
        std::fclose(file);
        if (got != data.size()) {
            std::fprintf(stderr, "pe_stack_patch: short read on %s\n", argv[1]);
            return 3;
        }
    }

    if (data.size() < 0x40 || data[0] != 'M' || data[1] != 'Z') {
        std::fprintf(stderr, "pe_stack_patch: %s is not a PE file\n", argv[1]);
        return 4;
    }
    const size_t pe = read_u32(data, 0x3c);
    if (pe + 24 >= data.size() || std::memcmp(&data[pe], "PE\0\0", 4) != 0) {
        std::fprintf(stderr, "pe_stack_patch: %s has no PE signature\n", argv[1]);
        return 4;
    }
    const size_t coff = pe + 4;
    const size_t optional = coff + 20;
    const size_t optional_size = read_u16(data, coff + 16);
    if (optional + optional_size > data.size()) {
        std::fprintf(stderr, "pe_stack_patch: %s has a truncated optional header\n",
                     argv[1]);
        return 4;
    }
    if (read_u16(data, optional) != 0x20b) {
        // PE32 (32 bit) has the same field layout at a different offset, but
        // this port is 64 bit only. Nothing to do.
        std::fprintf(stderr, "pe_stack_patch: %s is not PE32+\n", argv[1]);
        return 0;
    }
    if (optional_size < kOptionalHeaderStackCommit + 8) {
        std::fprintf(stderr, "pe_stack_patch: %s has a short optional header\n",
                     argv[1]);
        return 4;
    }

    const uint64_t old_reserve = read_u64(data, optional + kOptionalHeaderStackReserve);
    const uint64_t old_commit = read_u64(data, optional + kOptionalHeaderStackCommit);
    write_u64(data, optional + kOptionalHeaderStackReserve, reserve);
    write_u64(data, optional + kOptionalHeaderStackCommit, commit);

    FILE* file = std::fopen(argv[1], "r+b");
    if (!file) {
        std::fprintf(stderr, "pe_stack_patch: cannot write %s\n", argv[1]);
        return 5;
    }
    size_t written = std::fwrite(data.data(), 1, data.size(), file);
    std::fclose(file);
    if (written != data.size()) {
        std::fprintf(stderr, "pe_stack_patch: short write on %s\n", argv[1]);
        return 5;
    }
    std::printf("pe_stack_patch: %s stack reserve 0x%llx -> 0x%llx, commit 0x%llx -> 0x%llx\n",
                argv[1], static_cast<unsigned long long>(old_reserve),
                static_cast<unsigned long long>(reserve),
                static_cast<unsigned long long>(old_commit),
                static_cast<unsigned long long>(commit));
    return 0;
}
