#include "wav_export.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <string>
#include <vector>

namespace deep303 {

namespace {

constexpr std::size_t kHeaderBytes = 44;
constexpr std::size_t kFmtBodyBytes = 16;
constexpr std::size_t kBytesPerSample = kWavBitsPerSample / 8u;
constexpr std::size_t kBytesPerFrame = kWavChannels * kBytesPerSample;
constexpr std::size_t kIoChunkBytes = 16384;
constexpr std::size_t kChunkFrames = kIoChunkBytes / kBytesPerFrame;
constexpr std::uint32_t kRiffOverhead = 36u;
constexpr std::uint64_t kMaxDataBytes = 0xFFFFFFFFull - kRiffOverhead;
constexpr std::size_t kRiffSizeOffset = 4;
constexpr std::size_t kDataSizeOffset = 40;
constexpr std::uint16_t kFormatPcm = 1u;
constexpr std::uint16_t kFormatExtensible = 0xFFFEu;

void putU16(std::uint8_t* dst, std::uint16_t v) noexcept {
    dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
}

void putU32(std::uint8_t* dst, std::uint32_t v) noexcept {
    for (std::size_t i = 0; i < 4; ++i) {
        dst[i] = static_cast<std::uint8_t>((v >> (8u * i)) & 0xFFu);
    }
}

std::uint16_t getU16(const std::uint8_t* src) noexcept {
    const std::uint32_t lo = src[0];
    const std::uint32_t hi = src[1];
    return static_cast<std::uint16_t>(lo | (hi << 8u));
}

std::uint32_t getU32(const std::uint8_t* src) noexcept {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(src[i]) << (8u * i);
    }
    return v;
}

void putTag(std::uint8_t* dst, const char* tag) noexcept {
    for (std::size_t i = 0; i < 4; ++i) {
        dst[i] = static_cast<std::uint8_t>(tag[i]);
    }
}

bool tagIs(const std::uint8_t* p, const char* tag) noexcept {
    for (std::size_t i = 0; i < 4; ++i) {
        if (p[i] != static_cast<std::uint8_t>(tag[i])) {
            return false;
        }
    }
    return true;
}

void buildHeader(std::array<std::uint8_t, kHeaderBytes>& h, std::uint32_t dataBytes) noexcept {
    const auto blockAlign = static_cast<std::uint16_t>(kBytesPerFrame);
    const std::uint32_t byteRate = kWavSampleRate * static_cast<std::uint32_t>(blockAlign);
    const std::uint32_t riffSize = dataBytes + kRiffOverhead;
    putTag(h.data() + 0, "RIFF");
    putU32(h.data() + 4, riffSize);
    putTag(h.data() + 8, "WAVE");
    putTag(h.data() + 12, "fmt ");
    putU32(h.data() + 16, static_cast<std::uint32_t>(kFmtBodyBytes));
    putU16(h.data() + 20, kFormatPcm);
    putU16(h.data() + 22, kWavChannels);
    putU32(h.data() + 24, kWavSampleRate);
    putU32(h.data() + 28, byteRate);
    putU16(h.data() + 32, blockAlign);
    putU16(h.data() + 34, kWavBitsPerSample);
    putTag(h.data() + 36, "data");
    putU32(h.data() + 40, dataBytes);
}

}  // namespace

std::int16_t floatToInt16(float sample) noexcept {
    if (std::isnan(sample)) {
        return 0;
    }
    const float clamped = std::clamp(sample, -1.0f, 1.0f);
    const float scale = (clamped < 0.0f) ? 32768.0f : 32767.0f;
    const float scaled = clamped * scale;
    const float rounded = (scaled < 0.0f) ? (scaled - 0.5f) : (scaled + 0.5f);
    const float limited = std::clamp(rounded, -32768.0f, 32767.0f);
    return static_cast<std::int16_t>(limited);
}

float int16ToFloat(std::int16_t sample) noexcept {
    const float v = static_cast<float>(sample);
    return (sample < 0) ? (v / 32768.0f) : (v / 32767.0f);
}

// ---------------------------------------------------------------------------
// WavWriter
// ---------------------------------------------------------------------------

WavWriter::~WavWriter() {
    (void)close();
}

bool WavWriter::open(const std::string& path) {
    (void)close();
    error_.clear();
    framesWritten_ = 0;
    file_.clear();
    file_.open(path, std::ios::binary | std::ios::out | std::ios::trunc);
    if (!file_.is_open()) {
        error_ = "cannot create WAV file: " + path;
        return false;
    }
    std::array<std::uint8_t, kHeaderBytes> header{};
    buildHeader(header, 0u);
    file_.write(reinterpret_cast<const char*>(header.data()),
                static_cast<std::streamsize>(header.size()));
    if (!file_) {
        error_ = "failed to write WAV header";
        file_.close();
        return false;
    }
    open_ = true;
    return true;
}

bool WavWriter::writeInterleaved(const float* samples, std::size_t frameCount) {
    if (!open_) {
        error_ = "WAV writer is not open";
        return false;
    }
    if (frameCount == 0) {
        return true;
    }
    if (samples == nullptr) {
        error_ = "null sample buffer";
        return false;
    }
    const std::uint64_t totalBytes =
        (framesWritten_ + static_cast<std::uint64_t>(frameCount)) * kBytesPerFrame;
    if (totalBytes > kMaxDataBytes) {
        error_ = "WAV data size limit exceeded";
        return false;
    }

    std::array<std::uint8_t, kIoChunkBytes> buf{};
    std::size_t done = 0;
    while (done < frameCount) {
        const std::size_t n = std::min(kChunkFrames, frameCount - done);
        const std::size_t sampleCount = n * kWavChannels;
        for (std::size_t i = 0; i < sampleCount; ++i) {
            const auto v = static_cast<std::uint16_t>(
                floatToInt16(samples[done * kWavChannels + i]));
            putU16(buf.data() + 2 * i, v);
        }
        file_.write(reinterpret_cast<const char*>(buf.data()),
                    static_cast<std::streamsize>(n * kBytesPerFrame));
        if (!file_) {
            error_ = "failed to write WAV sample data";
            return false;
        }
        done += n;
    }
    framesWritten_ += static_cast<std::uint64_t>(frameCount);
    return true;
}

bool WavWriter::close() {
    if (!open_) {
        return true;
    }
    open_ = false;

    const auto dataBytes = static_cast<std::uint32_t>(framesWritten_ * kBytesPerFrame);
    const std::uint32_t riffSize = dataBytes + kRiffOverhead;
    std::array<std::uint8_t, 4> riffField{};
    std::array<std::uint8_t, 4> dataField{};
    putU32(riffField.data(), riffSize);
    putU32(dataField.data(), dataBytes);

    file_.clear();
    file_.seekp(static_cast<std::streamoff>(kRiffSizeOffset), std::ios::beg);
    file_.write(reinterpret_cast<const char*>(riffField.data()), 4);
    file_.seekp(static_cast<std::streamoff>(kDataSizeOffset), std::ios::beg);
    file_.write(reinterpret_cast<const char*>(dataField.data()), 4);
    file_.flush();
    const bool patched = static_cast<bool>(file_);
    file_.close();
    if (!patched || file_.fail()) {
        error_ = "failed to finalize WAV header";
        return false;
    }
    return true;
}

bool WavWriter::isOpen() const noexcept {
    return open_;
}

std::uint64_t WavWriter::framesWritten() const noexcept {
    return framesWritten_;
}

const std::string& WavWriter::lastError() const noexcept {
    return error_;
}

// ---------------------------------------------------------------------------
// WavReader
// ---------------------------------------------------------------------------

bool WavReader::open(const std::string& path) {
    close();
    error_.clear();
    file_.clear();
    file_.open(path, std::ios::binary | std::ios::in);
    if (!file_.is_open()) {
        error_ = "cannot open WAV file for reading: " + path;
        return false;
    }

    file_.seekg(0, std::ios::end);
    const auto endPos = static_cast<std::streamoff>(file_.tellg());
    if (!file_ || endPos < 0) {
        return reject("cannot determine WAV file size");
    }
    const auto fileSize = static_cast<std::uint64_t>(endPos);

    if (!seekTo(0)) {
        return reject("cannot seek in WAV file");
    }
    std::array<std::uint8_t, 12> riff{};
    if (!readExact(riff.data(), riff.size())) {
        return reject("file too short for RIFF header");
    }
    if (!tagIs(riff.data(), "RIFF") || !tagIs(riff.data() + 8, "WAVE")) {
        return reject("not a RIFF/WAVE file");
    }

    WavFormat parsed;
    std::uint64_t dataOffset = 0;
    std::uint64_t dataBytes = 0;
    bool haveFmt = false;
    bool haveData = false;
    std::uint64_t pos = 12;
    std::array<std::uint8_t, 8> chunk{};
    std::array<std::uint8_t, kFmtBodyBytes> fmt{};

    while (!haveData && pos + 8 <= fileSize) {
        if (!seekTo(pos) || !readExact(chunk.data(), chunk.size())) {
            return reject("truncated chunk header");
        }
        const std::uint32_t size = getU32(chunk.data() + 4);
        const std::uint64_t bodyStart = pos + 8;
        const std::uint64_t paddedSize =
            static_cast<std::uint64_t>(size) + static_cast<std::uint64_t>(size & 1u);

        if (tagIs(chunk.data(), "fmt ")) {
            if (size < kFmtBodyBytes) {
                return reject("malformed fmt chunk");
            }
            if (bodyStart + static_cast<std::uint64_t>(size) > fileSize) {
                return reject("truncated fmt chunk");
            }
            if (!seekTo(bodyStart) || !readExact(fmt.data(), fmt.size())) {
                return reject("truncated fmt chunk");
            }
            const std::uint16_t audioFormat = getU16(fmt.data());
            parsed.channels = getU16(fmt.data() + 2);
            parsed.sampleRate = getU32(fmt.data() + 4);
            const std::uint16_t blockAlign = getU16(fmt.data() + 12);
            parsed.bitsPerSample = getU16(fmt.data() + 14);

            if (audioFormat != kFormatPcm && audioFormat != kFormatExtensible) {
                return reject("unsupported WAV encoding (only PCM is supported)");
            }
            if (parsed.bitsPerSample != 16u) {
                return reject("unsupported bit depth (only 16-bit is supported)");
            }
            if (parsed.channels < 1u || parsed.channels > 2u) {
                return reject("unsupported channel count (mono or stereo only)");
            }
            if (parsed.sampleRate == 0u) {
                return reject("invalid sample rate");
            }
            if (static_cast<std::size_t>(blockAlign) !=
                static_cast<std::size_t>(parsed.channels) * kBytesPerSample) {
                return reject("inconsistent block alignment");
            }
            haveFmt = true;
        } else if (tagIs(chunk.data(), "data")) {
            if (!haveFmt) {
                return reject("data chunk precedes fmt chunk");
            }
            dataOffset = bodyStart;
            const std::uint64_t available = fileSize - bodyStart;
            dataBytes = std::min<std::uint64_t>(static_cast<std::uint64_t>(size), available);
            haveData = true;
            break;
        }

        pos = bodyStart + paddedSize;
    }

    if (!haveFmt) {
        return reject("missing fmt chunk");
    }
    if (!haveData) {
        return reject("missing data chunk");
    }

    const auto blockBytes = static_cast<std::uint64_t>(parsed.channels) * kBytesPerSample;
    format_ = parsed;
    dataOffset_ = dataOffset;
    frames_ = dataBytes / blockBytes;
    open_ = true;
    return true;
}

void WavReader::close() {
    if (file_.is_open()) {
        file_.close();
    }
    open_ = false;
    frames_ = 0;
    dataOffset_ = 0;
    format_ = WavFormat{};
}

bool WavReader::isOpen() const noexcept {
    return open_;
}

const WavFormat& WavReader::format() const noexcept {
    return format_;
}

std::uint64_t WavReader::frameCount() const noexcept {
    return frames_;
}

bool WavReader::readAllFrames(std::vector<float>& interleaved) {
    interleaved.clear();
    if (!open_) {
        error_ = "WAV reader is not open";
        return false;
    }

    const auto channels = static_cast<std::size_t>(format_.channels);
    const std::size_t frameBytes = channels * kBytesPerSample;
    const auto frames = static_cast<std::size_t>(frames_);
    interleaved.resize(frames * channels);

    if (!seekTo(dataOffset_)) {
        interleaved.clear();
        error_ = "cannot seek to WAV data";
        return false;
    }

    std::array<std::uint8_t, kIoChunkBytes> buf{};
    std::size_t remaining = frames * frameBytes;
    std::size_t idx = 0;
    while (remaining > 0) {
        const std::size_t n = std::min(remaining, kIoChunkBytes);
        if (!readExact(buf.data(), n)) {
            interleaved.clear();
            error_ = "unexpected end of WAV data";
            return false;
        }
        for (std::size_t i = 0; i + 1 < n; i += 2) {
            if (idx >= interleaved.size()) {
                break;
            }
            const auto s = static_cast<std::int16_t>(getU16(buf.data() + i));
            interleaved[idx] = int16ToFloat(s);
            ++idx;
        }
        remaining -= n;
    }
    return true;
}

const std::string& WavReader::lastError() const noexcept {
    return error_;
}

bool WavReader::readExact(std::uint8_t* dst, std::size_t n) {
    file_.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(n));
    return static_cast<std::size_t>(file_.gcount()) == n;
}

bool WavReader::seekTo(std::uint64_t pos) {
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(pos), std::ios::beg);
    return static_cast<bool>(file_);
}

bool WavReader::reject(const std::string& message) {
    error_ = message;
    close();
    return false;
}

// ---------------------------------------------------------------------------
// Convenience functions
// ---------------------------------------------------------------------------

bool writeWavFile(const std::string& path, const float* interleaved, std::size_t frameCount,
                  std::string* errorMessage) {
    WavWriter writer;
    bool ok = writer.open(path);
    if (ok) {
        ok = writer.writeInterleaved(interleaved, frameCount);
    }
    const bool closed = writer.close();
    if (!ok || !closed) {
        if (errorMessage != nullptr) {
            *errorMessage = writer.lastError();
        }
        return false;
    }
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }
    return true;
}

bool readWavFile(const std::string& path, std::vector<float>& interleaved, WavFormat* format,
                 std::string* errorMessage) {
    WavReader reader;
    if (!reader.open(path) || !reader.readAllFrames(interleaved)) {
        if (errorMessage != nullptr) {
            *errorMessage = reader.lastError();
        }
        interleaved.clear();
        return false;
    }
    if (format != nullptr) {
        *format = reader.format();
    }
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }
    return true;
}

}  // namespace deep303
