#include "mm6r/data/lod_entry.h"

#include "mm6r/data/binary_reader.h"

#include <zlib.h>

#include <cstdint>
#include <format>
#include <limits>
#include <string>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kFileHeaderSize = 48;
constexpr std::size_t kMaxSize = std::numeric_limits<uLong>::max();

// Two maps of the Steam edition use a zlib header and a gzip trailer
// (03-data-formats.md). Find the trailer at the end of DEFLATE: the rest
// of the original entry can be padding. Verify both fields before use.
bool steamMap(std::span<const std::byte> packed, std::span<std::byte> out) {
    constexpr auto kLimit = std::numeric_limits<uInt>::max();
    if (packed.size() < 2 || packed[0] != std::byte{0x78} || packed[1] != std::byte{0x9c} ||
        packed.size() > kLimit || out.size() > kLimit) {
        return false;
    }
    const auto body = packed.subspan(2);
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return false;
    }
    // zlib's default declarations predate const input pointers.
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(body.data()));
    stream.avail_in = static_cast<uInt>(body.size());
    stream.next_out = reinterpret_cast<Bytef*>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    const int status = ::inflate(&stream, Z_FINISH);
    const auto consumed = stream.total_in;
    const auto written = stream.total_out;
    inflateEnd(&stream);
    if (status != Z_STREAM_END || written != out.size()) {
        return false;
    }
    BinaryReader trailer(body.subspan(consumed));
    const auto crc = trailer.read<std::uint32_t>();
    const auto size = trailer.read<std::uint32_t>();
    return crc && size && size.value() == written &&
           crc.value() == crc32(0, reinterpret_cast<const Bytef*>(out.data()), static_cast<uInt>(written));
}

Result<std::vector<std::byte>> decompress(std::span<const std::byte> compressed, std::size_t unpackedSize,
                                          std::string_view name, bool map) {
    if (compressed.size() > kMaxSize || unpackedSize > kMaxSize) {
        return makeError("compressed data too large", std::string(name));
    }
    std::vector<std::byte> out(unpackedSize);
    auto outSize = static_cast<uLongf>(unpackedSize);
    const int status =
        uncompress(reinterpret_cast<Bytef*>(out.data()), &outSize,
                   reinterpret_cast<const Bytef*>(compressed.data()), static_cast<uLong>(compressed.size()));
    if (map && status == Z_DATA_ERROR && steamMap(compressed, out)) {
        return out;
    }
    if (status != Z_OK) {
        return makeError(std::format("zlib error {} ({} bytes expected)", status, unpackedSize),
                         std::string(name));
    }
    if (outSize != unpackedSize) {
        return makeError(std::format("unpacked {} bytes, expected {}", outSize, unpackedSize),
                         std::string(name));
    }
    return out;
}

} // namespace

Result<std::vector<std::byte>> inflate(std::span<const std::byte> compressed, std::size_t unpackedSize,
                                       std::string_view name) {
    return decompress(compressed, unpackedSize, name, /*map=*/false);
}

Result<std::vector<std::byte>> unpackMapEntry(std::span<const std::byte> entry, std::string_view name) {
    BinaryReader reader(entry, std::string(name));
    const auto packedSize = reader.read<std::uint32_t>();
    const auto unpackedSize = reader.read<std::uint32_t>();
    if (!packedSize || !unpackedSize) {
        return makeError("truncated map entry header", std::string(name));
    }
    // A save's own maps: the size of the whole entry.
    constexpr std::uint32_t kHeader = 8;
    const std::uint32_t size = packedSize.value() == entry.size() && entry.size() >= kHeader
                                   ? packedSize.value() - kHeader
                                   : packedSize.value();
    const auto packed = reader.readBytes(size);
    if (!packed) {
        return packed.error();
    }
    return decompress(packed.value(), unpackedSize.value(), name, /*map=*/true);
}

Result<std::vector<std::byte>> unpackDataFile(std::span<const std::byte> entry, std::string_view name) {
    if (entry.size() < kFileHeaderSize) {
        return makeError("truncated file header", std::string(name));
    }
    BinaryReader reader(entry, std::string(name));
    (void)reader.seek(16);
    const std::uint32_t pixelSize = reader.read<std::uint32_t>().value();
    const std::uint32_t dataSize = reader.read<std::uint32_t>().value();
    (void)reader.seek(40);
    const std::uint32_t unpackedSize = reader.read<std::uint32_t>().value();
    (void)reader.seek(kFileHeaderSize);

    if (pixelSize != 0) {
        return makeError("entry is an image, not a file", std::string(name));
    }
    const auto data = reader.readBytes(dataSize);
    if (!data) {
        return data.error();
    }
    if (unpackedSize == 0) {
        return std::vector<std::byte>(data.value().begin(), data.value().end());
    }
    return inflate(data.value(), unpackedSize, name);
}

} // namespace mm6r::data
