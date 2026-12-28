#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace deep303 {

// Export format written by WavWriter: 44.1 kHz, 16-bit PCM, stereo.
inline constexpr std::uint32_t kWavSampleRate = 44100u;
inline constexpr std::uint16_t kWavChannels = 2u;
inline constexpr std::uint16_t kWavBitsPerSample = 16u;

// Description of a WAV stream as parsed by WavReader.
struct WavFormat {
    std::uint32_t sampleRate = kWavSampleRate;
    std::uint16_t channels = kWavChannels;
    std::uint16_t bitsPerSample = kWavBitsPerSample;
};

// Clipping-safe float-to-int16 conversion. NaN maps to 0, values outside
// [-1, 1] are clamped, negative values scale by 32768 and positive values by
// 32767 so that full scale maps exactly onto the int16 range, and the result
// is rounded to the nearest integer.
std::int16_t floatToInt16(float sample) noexcept;

// Inverse mapping used when reading (int16 -> float in [-1, 1]).
float int16ToFloat(std::int16_t sample) noexcept;

// Streaming 44.1 kHz 16-bit stereo PCM WAV writer. open() writes a provisional
// header, writeInterleaved() appends interleaved float frames, and close()
// patches the RIFF and data sizes. Errors are reported through lastError().
// Not intended for the audio thread (performs file I/O).
class WavWriter {
public:
    WavWriter() = default;
    ~WavWriter();

    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    bool open(const std::string& path);
    bool writeInterleaved(const float* samples, std::size_t frameCount);
    bool close();

    bool isOpen() const noexcept;
    std::uint64_t framesWritten() const noexcept;
    const std::string& lastError() const noexcept;

private:
    std::ofstream file_;
    std::string error_;
    std::uint64_t framesWritten_ = 0;
    bool open_ = false;
};

// Minimal RIFF/WAVE reader used for round-trip verification. Accepts PCM (or
// WAVE_FORMAT_EXTENSIBLE) 16-bit mono or stereo data. Truncated data chunks
// are clamped to the bytes actually present; no out-of-range reads occur.
class WavReader {
public:
    WavReader() = default;
    ~WavReader() = default;

    WavReader(const WavReader&) = delete;
    WavReader& operator=(const WavReader&) = delete;

    bool open(const std::string& path);
    void close();

    bool isOpen() const noexcept;
    const WavFormat& format() const noexcept;
    std::uint64_t frameCount() const noexcept;

    // Reads every complete frame of the data chunk as interleaved floats.
    bool readAllFrames(std::vector<float>& interleaved);

    const std::string& lastError() const noexcept;

private:
    bool readExact(std::uint8_t* dst, std::size_t n);
    bool seekTo(std::uint64_t pos);
    bool reject(const std::string& message);

    std::ifstream file_;
    std::string error_;
    WavFormat format_;
    std::uint64_t dataOffset_ = 0;
    std::uint64_t frames_ = 0;
    bool open_ = false;
};

// Convenience: write interleaved stereo float frames to a WAV file.
// Returns false and fills errorMessage (when non-null) on failure.
bool writeWavFile(const std::string& path, const float* interleaved, std::size_t frameCount,
                  std::string* errorMessage);

// Convenience: read a WAV file into interleaved float frames. format receives
// the parsed stream description when non-null.
bool readWavFile(const std::string& path, std::vector<float>& interleaved, WavFormat* format,
                 std::string* errorMessage);

}  // namespace deep303
