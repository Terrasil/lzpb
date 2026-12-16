#pragma once
#include <lzpb/archive.hpp>
#include <concepts>
#include <functional>

namespace lzpb {
// Transfer exactly the supplied span, or return false. A failed transfer is terminal.
template <class R>
concept read_exact = requires(R &r, output dst) {
    { std::invoke(r, dst) } -> std::same_as<bool>;
};
template <class W>
concept write_exact = requires(W &w, view src) {
    { std::invoke(w, src) } -> std::same_as<bool>;
};
enum class stream_status {
    ok,
    end,
    need_input_buffer,
    need_output_buffer,
    io_error,
    invalid_data,
    invalid_state
};
struct stream_result {
    stream_status status;
    std::size_t size = 0;
    [[nodiscard]] explicit operator bool() const noexcept { return status == stream_status::ok; }
};
namespace detail {
inline constexpr std::array<byte, 8> stream_magic{'L', 'Z', 'P', 'S', 2, 0, 0, 0};
inline void store32(byte *dst, std::uint32_t x) noexcept {
    if constexpr (std::endian::native == std::endian::big) x = std::byteswap(x);
    std::memcpy(dst, &x, 4);
}
} // namespace detail
// Linear frame: 8-byte magic, repeated {compressed_size:u32, raw_size:u32, payload},
// terminated by {0,0}. Little endian. No seek, index, or total size required.
// Compression may allocate. No retained payload or history between pushes.
template <level Level = level::balanced, std::size_t ChunkSize = default_chunk_size,
          decode_goal Goal = decode_goal::balanced, unsigned MaxGrowthPct = default_growth_pct<Goal>>
class stream_writer {
    static_assert(ChunkSize > 0 && ChunkSize <= max_chunk_size);
    enum class state { fresh, active, terminal } state_ = state::fresh;

  public:
    static constexpr std::size_t chunk_size = ChunkSize;
    template <write_exact W> [[nodiscard]] bool begin(W &&write) {
        if (state_ != state::fresh) return false;
        state_ = state::terminal;
        if (!std::invoke(write, view(detail::stream_magic))) return false;
        state_ = state::active;
        return true;
    }
    template <write_exact W> [[nodiscard]] bool push(view src, W &&write) {
        if (state_ != state::active || src.empty() || src.size() > ChunkSize) return false;
        auto b = compress<Level, Goal, MaxGrowthPct>(src);
        if (b.empty()) return false;
        // Normalize equal-size encodings to RAW for the direct-read path.
        if (b.size() == src.size() + 1 && b.front() != byte(mode::raw)) {
            b.front() = byte(mode::raw);
            std::memcpy(b.data() + 1, src.data(), src.size());
        }
        std::array<byte, 8> h{};
        detail::store32(h.data(), static_cast<std::uint32_t>(b.size()));
        detail::store32(h.data() + 4, static_cast<std::uint32_t>(src.size()));
        state_ = state::terminal;
        if (!std::invoke(write, view(h)) || !std::invoke(write, view(b))) return false;
        state_ = state::active;
        return true;
    }
    template <write_exact W> [[nodiscard]] bool finish(W &&write) {
        if (state_ != state::active) return false;
        state_ = state::terminal;
        const std::array<byte, 8> end{};
        return std::invoke(write, view(end));
    }
};
// Allocation-free streaming decoder. Caller owns the compressed input and output buffers.
// On need_*_buffer, retry next() with more space; the header is retained.
// Buffers must not overlap. On errors, discard the output of the current chunk.
template <unsigned BatchSize = default_batch_size> class stream_reader {
    static_assert(BatchSize <= max_batch_size);
    enum class state { fresh, active, pending, ended, failed } state_ = state::fresh;
    std::uint32_t compressed_ = 0, raw_ = 0;

  public:
    template <read_exact R> [[nodiscard]] stream_status begin(R &&read) {
        if (state_ != state::fresh) return stream_status::invalid_state;
        state_ = state::failed;
        std::array<byte, 8> h{};
        if (!std::invoke(read, output(h))) return stream_status::io_error;
        if (h[4] == 1) h[4] = 2;
        if (h != detail::stream_magic) return stream_status::invalid_data;
        state_ = state::active;
        return stream_status::ok;
    }
    template <read_exact R> [[nodiscard]] stream_result next(R &&read, output scratch, output dst) {
        if (state_ == state::ended) return {stream_status::end};
        if (state_ != state::active && state_ != state::pending) return {stream_status::invalid_state};
        if (state_ == state::active) {
            std::array<byte, 8> h{};
            state_ = state::failed;
            if (!std::invoke(read, output(h))) return {stream_status::io_error};
            compressed_ = detail::get32(h.data());
            raw_ = detail::get32(h.data() + 4);
            if (!compressed_ && !raw_) {
                state_ = state::ended;
                return {stream_status::end};
            }
            if (!raw_ || raw_ > max_chunk_size || !compressed_ || compressed_ > raw_ + 1)
                return {stream_status::invalid_data};
            state_ = state::pending;
        }
        if (dst.size() < raw_) return {stream_status::need_output_buffer, raw_};
        // Canonical linear RAW blocks can bypass the compressed buffer.
        if (compressed_ == raw_ + 1) {
            state_ = state::failed;
            byte tag{};
            if (!std::invoke(read, output(&tag, 1))) return {stream_status::io_error};
            if (tag != byte(mode::raw)) return {stream_status::invalid_data};
            if (!std::invoke(read, dst.first(raw_))) return {stream_status::io_error};
        } else {
            if (scratch.size() < compressed_) return {stream_status::need_input_buffer, compressed_};
            state_ = state::failed;
            if (!std::invoke(read, scratch.first(compressed_))) return {stream_status::io_error};
            if (!decompress<BatchSize>(scratch.first(compressed_), dst.first(raw_)))
                return {stream_status::invalid_data};
        }
        state_ = state::active;
        return {stream_status::ok, raw_};
    }
};
// Existing seekable TEC archive, with only the header/table resident in memory.
// No full-file allocation. Retain the immutable table for the lifetime of this view.
class archive_index {
    view table_{};
    std::uint32_t count_ = 0;
    std::uint64_t raw_size_ = 0;
    archive_index(view t, std::uint32_t n, std::uint64_t r) : table_(t), count_(n), raw_size_(r) {}

  public:
    [[nodiscard]] static std::optional<archive_index> open(view header_table,
                                                           std::uint64_t file_size) noexcept {
        if (header_table.size() < 16 || header_table[0] != 'T' || header_table[1] != 'E' ||
            header_table[2] != 'C' || (header_table[3] != 1 && header_table[3] != 2 && header_table[3] != 3))
            return {};
        auto n = detail::get32(header_table.data() + 4);
        const std::uint64_t table_bytes = 16 + std::uint64_t(n) * 16;
        if (table_bytes > header_table.size() || table_bytes > file_size) return {};
        std::uint64_t cursor = table_bytes, total = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            auto p = header_table.data() + 16 + std::size_t(i) * 16;
            auto off = detail::get64(p);
            auto c = detail::get32(p + 8), r = detail::get32(p + 12);
            if (off != cursor || !c || !r || r > max_chunk_size || c > r + 1 || c > file_size - cursor)
                return {};
            cursor += c;
            total += r;
        }
        if (cursor != file_size || total != detail::get64(header_table.data() + 8)) return {};
        return archive_index(header_table.first(static_cast<std::size_t>(table_bytes)), n, total);
    }
    [[nodiscard]] std::size_t count() const noexcept { return count_; }
    [[nodiscard]] std::uint64_t raw_size() const noexcept { return raw_size_; }
    [[nodiscard]] std::optional<chunk_info> info(std::size_t i) const noexcept {
        if (i >= count_) return {};
        auto p = table_.data() + 16 + i * 16;
        return chunk_info{detail::get64(p), detail::get32(p + 8), detail::get32(p + 12)};
    }
    template <unsigned BatchSize = default_batch_size, class R>
    [[nodiscard]] stream_result decode(std::size_t i, R &&read_at, output scratch, output dst) const {
        auto e = info(i);
        if (!e) return {stream_status::invalid_data};
        if (dst.size() < e->raw_size) return {stream_status::need_output_buffer, e->raw_size};
        if (scratch.size() < e->compressed_size)
            return {stream_status::need_input_buffer, e->compressed_size};
        auto c = scratch.first(e->compressed_size);
        if (!std::invoke(read_at, e->offset, c)) return {stream_status::io_error};
        if (!decompress<BatchSize>(c, dst.first(e->raw_size))) return {stream_status::invalid_data};
        return {stream_status::ok, e->raw_size};
    }
};
// Sequential iteration over an already mapped archive. No payload copies or scratch buffers.
template <unsigned BatchSize = default_batch_size> class archive_cursor {
    archive_view archive_;
    std::size_t next_ = 0;

  public:
    explicit archive_cursor(archive_view a) noexcept : archive_(a) {}
    [[nodiscard]] std::size_t position() const noexcept { return next_; }
    [[nodiscard]] stream_result next(output dst) noexcept {
        auto info = archive_.info(next_);
        if (!info) return {stream_status::end};
        if (dst.size() < info->raw_size) return {stream_status::need_output_buffer, info->raw_size};
        if (!archive_.decode<BatchSize>(next_, dst.first(info->raw_size)))
            return {stream_status::invalid_data};
        ++next_;
        return {stream_status::ok, info->raw_size};
    }
};
} // namespace lzpb
