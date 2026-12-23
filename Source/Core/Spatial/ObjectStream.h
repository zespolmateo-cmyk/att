// Mateo Infinity Pro - streaming the tracks of an ADM BWF file (etap M11)
// A Dolby Atmos master has up to 128 tracks and many minutes: it is never loaded whole. A reader thread
// reads the tracks that play straight from the file, converts the sample rate when the project runs at
// another one (windowed sinc, Kaiser, 24 zero crossings, as the reference tracks of M2) and fills one
// lock-free ring per track (about 1.4 s). The audio thread only copies from the rings: no file access,
// no allocation, no lock. Seeking and looping are requests; until the rings are filled again the
// output is silent (never stale audio).
#pragma once

#include "Bw64.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace mateo::obj
{

class TrackStreamer
{
public:
    TrackStreamer();
    ~TrackStreamer();

    // tracks: 0-based file tracks, in slot order; projectFs: the rate the audio thread runs at
    bool open (const std::string& path, const std::vector<int>& tracks, double projectFs, std::string& error);
    void close();
    bool isOpen() const noexcept { return running.load(); }

    int64_t length() const noexcept { return len; }               // project samples
    double fileRate() const noexcept { return fileFs; }

    // any thread
    void seek (int64_t projectSample) noexcept;
    void setLoop (bool on, int64_t from = 0, int64_t to = -1) noexcept;   // to = -1: the end

    // audio thread: up to n frames into out[slot][0..n); returns the programme position of the first frame,
    // or -1 while the rings fill (out silent, the position does not move). 'frames' tells how many came:
    // fewer than n at a loop jump (call again for the rest, from the loop start) or an underrun.
    int64_t pull (float* const* out, int numSlots, int n, int& frames) noexcept;
    bool finished() const noexcept { return done.load(); }
    int64_t position() const noexcept { return posNow.load(); }
    int underruns() const noexcept { return under.load(); }

    static constexpr int kRing = 1 << 16;

private:
    void run();
    struct Ring { std::vector<float> d; };
    std::vector<Ring> rings;
    std::vector<int> trackList;
    bw64::Reader reader;
    double fileFs = 0.0, fs = 0.0;
    int64_t len = 0;
    std::thread worker;
    std::atomic<bool> running { false }, stop { false }, done { false };
    std::atomic<uint64_t> wr { 0 }, rd { 0 };
    std::atomic<int> genReq { 0 }, genAck { 0 }, readerGen { 0 };
    std::atomic<int64_t> seekTo { 0 }, base { 0 }, posNow { 0 }, loopFrom { 0 }, loopTo { -1 };
    std::atomic<bool> loopOn { false };
    std::atomic<int> under { 0 };
    int myReaderGen = -1;
    bool primed = false;
};

} // namespace mateo::obj
