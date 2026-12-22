// Mateo Infinity Pro - Broadcast Wave 64 (ITU-R BS.2088) reader and writer (etap M11)
// Reads RIFF/WAVE, RF64 and BW64 (ds64 for files over 4 GB), the 'fmt ' chunk (PCM 16/24/32 bit, float
// 32/64 bit, WAVE_FORMAT_EXTENSIBLE), 'chna' (the track -> audioTrackUID table of ADM) and 'axml' (the ADM
// XML). Samples are read on demand (a file of 128 tracks is not held in memory): any range of frames, only
// the tracks asked for, converted to float.
// Writes RIFF with a 'JUNK' chunk reserved for 'ds64' (EBU Tech 3306), or BW64 with 'ds64'; PCM 24 bit.
#pragma once

#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace mateo::bw64
{

struct ChnaEntry
{
    int track = 0;                    // 1-based index of the track in the file
    std::string trackUid;             // ATU_xxxxxxxx
    std::string trackFormat;          // AT_xxxxxxxx_xx (or AC_xxxxxxxx in BS.2076-2 files)
    std::string packFormat;           // AP_xxxxxxxx
};

struct Info
{
    bool ok = false;
    std::string error;
    std::string container;            // "RIFF", "RF64" or "BW64"
    int channels = 0, bits = 0, blockAlign = 0;
    bool isFloat = false;
    double fs = 0.0;
    uint64_t frames = 0, dataOffset = 0, dataBytes = 0;
    std::string axml;
    std::vector<ChnaEntry> chna;
    std::vector<std::string> chunks;  // ids in file order (for the report)
    double seconds() const noexcept { return fs > 0.0 ? static_cast<double> (frames) / fs : 0.0; }
};

class Reader
{
public:
    // path in UTF-8
    bool open (const std::string& path, Info& info);
    bool isOpen() const noexcept { return in != nullptr; }
    const Info& info() const noexcept { return inf; }
    // frames [start, start + n) of the given tracks (0-based) into out[k][0..n); past the end: zeros
    bool read (uint64_t start, int n, const std::vector<int>& tracks, float* const* out);
    void close();

private:
    std::unique_ptr<std::ifstream> in;
    Info inf;
    std::vector<unsigned char> raw;
};

inline Info readInfo (const std::string& path) { Reader r; Info i; r.open (path, i); return i; }

struct WriteOptions
{
    bool bw64 = false;                // false: RIFF + JUNK (becomes BW64/ds64 by itself past 4 GB)
    int bits = 24;                    // 16 or 24 bit PCM, or 32 (float)
};

// ch: every track (equal lengths); the axml text and chna entries go in as given
bool write (const std::string& path, double fs, const std::vector<std::vector<float>>& ch, const std::string& axml,
            const std::vector<ChnaEntry>& chna, const WriteOptions& o, std::string& error);

} // namespace mateo::bw64
