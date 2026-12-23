#include "ObjectStream.h"
#include "../DSP/Resampler.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace mateo::obj
{

TrackStreamer::TrackStreamer() = default;
TrackStreamer::~TrackStreamer() { close(); }

bool TrackStreamer::open (const std::string& path, const std::vector<int>& tracks, double projectFs, std::string& error)
{
    close();
    bw64::Info info;
    if (! reader.open (path, info)) { error = info.error; return false; }
    if (tracks.empty()) { error = "Brak ścieżek do odtworzenia."; reader.close(); return false; }
    for (int t : tracks)
        if (t < 0 || t >= info.channels) { error = "Ścieżka spoza pliku."; reader.close(); return false; }
    trackList = tracks;
    fileFs = info.fs;
    fs = projectFs;
    len = static_cast<int64_t> (std::llround (static_cast<double> (info.frames) * fs / fileFs));
    rings.assign (tracks.size(), Ring {});
    for (auto& r : rings) r.d.assign (kRing, 0.0f);
    wr = 0;
    rd = 0;
    genReq = 1;
    genAck = 0;
    readerGen = 0;
    seekTo = 0;
    base = 0;
    posNow = 0;
    done = false;
    under = 0;
    myReaderGen = -1;
    primed = false;
    stop = false;
    running = true;
    worker = std::thread ([this] { run(); });
    return true;
}

void TrackStreamer::close()
{
    stop = true;
    if (worker.joinable()) worker.join();
    running = false;
    reader.close();
    rings.clear();
    trackList.clear();
    len = 0;
}

void TrackStreamer::seek (int64_t p) noexcept
{
    seekTo = std::clamp<int64_t> (p, 0, std::max<int64_t> (0, len));
    done = false;
    genReq.fetch_add (1, std::memory_order_release);
}

void TrackStreamer::setLoop (bool on, int64_t from, int64_t to) noexcept
{
    loopFrom = std::clamp<int64_t> (from, 0, len);
    loopTo = to < 0 ? len : std::clamp<int64_t> (to, loopFrom.load() + 1, len);
    loopOn = on;
    seek (posNow.load());              // the frames already in the rings follow the old loop
}

void TrackStreamer::run()
{
    const size_t slots = trackList.size();
    const bool convert = std::abs (fs / fileFs - 1.0) > 1e-9;
    std::unique_ptr<dsp::SincResampler> rs;
    if (convert) rs = std::make_unique<dsp::SincResampler> (fileFs, fs);
    const double ratio = fs / fileFs;
    const int chunk = 4096;
    std::vector<std::vector<float>> in (slots), outBuf (slots, std::vector<float> (static_cast<size_t> (chunk)));
    std::vector<float*> inPtr (slots), outPtr (slots);
    int myGen = -1;
    int64_t outPos = 0;
    const auto fileFrames = static_cast<int64_t> (reader.info().frames);
    while (! stop.load())
    {
        const int g = genReq.load (std::memory_order_acquire);
        if (g != myGen)
        {
            myGen = g;
            outPos = seekTo.load();
            wr.store (0, std::memory_order_relaxed);
            base.store (outPos);
            genAck.store (g, std::memory_order_release);
        }
        if (readerGen.load (std::memory_order_acquire) != myGen) { std::this_thread::sleep_for (std::chrono::milliseconds (1)); continue; }
        const auto used = static_cast<int64_t> (wr.load (std::memory_order_relaxed) - rd.load (std::memory_order_acquire));
        const int64_t freeFrames = kRing - std::max<int64_t> (0, used);
        const bool loop = loopOn.load();
        const int64_t end = loop ? (loopTo.load() < 0 ? len : loopTo.load()) : len;
        if (outPos >= end)
        {
            if (loop && end > loopFrom.load()) outPos = loopFrom.load();
            else { std::this_thread::sleep_for (std::chrono::milliseconds (3)); continue; }
        }
        if (freeFrames < 1024) { std::this_thread::sleep_for (std::chrono::milliseconds (2)); continue; }
        const int m = static_cast<int> (std::min<int64_t> ({ freeFrames, static_cast<int64_t> (chunk), end - outPos }));
        if (! convert)
        {
            for (size_t k = 0; k < slots; ++k) outPtr[k] = outBuf[k].data();
            reader.read (static_cast<uint64_t> (outPos), m, trackList, outPtr.data());
        }
        else
        {
            const int h = rs->halfLength();
            const auto i0 = static_cast<int64_t> (std::floor (static_cast<double> (outPos) / ratio)) - h - 1;
            const auto i1 = static_cast<int64_t> (std::ceil (static_cast<double> (outPos + m - 1) / ratio)) + h + 1;
            const int nIn = static_cast<int> (i1 - i0 + 1);
            for (size_t k = 0; k < slots; ++k)
            {
                in[k].assign (static_cast<size_t> (nIn), 0.0f);
                inPtr[k] = in[k].data();
            }
            // the part inside the file (zeros before its start and after its end)
            const int64_t a = std::max<int64_t> (0, i0), b = std::min<int64_t> (fileFrames - 1, i1);
            if (b >= a)
            {
                std::vector<float*> sub (slots);
                for (size_t k = 0; k < slots; ++k) sub[k] = in[k].data() + (a - i0);
                reader.read (static_cast<uint64_t> (a), static_cast<int> (b - a + 1), trackList, sub.data());
            }
            for (size_t k = 0; k < slots; ++k)
                for (int j = 0; j < m; ++j)
                    outBuf[k][static_cast<size_t> (j)] = static_cast<float> (rs->sampleAt (in[k].data(), nIn, i0, static_cast<double> (outPos + j) / ratio));
        }
        if (genReq.load (std::memory_order_acquire) != myGen) continue;      // a seek came meanwhile
        const uint64_t w = wr.load (std::memory_order_relaxed);
        for (size_t k = 0; k < slots; ++k)
        {
            auto& d = rings[k].d;
            for (int j = 0; j < m; ++j) d[static_cast<size_t> ((w + static_cast<uint64_t> (j)) & (kRing - 1))] = outBuf[k][static_cast<size_t> (j)];
        }
        wr.store (w + static_cast<uint64_t> (m), std::memory_order_release);
        outPos += m;
    }
}

int64_t TrackStreamer::pull (float* const* out, int numSlots, int n, int& frames) noexcept
{
    frames = 0;
    const int slots = std::min (numSlots, static_cast<int> (rings.size()));
    auto silence = [&] { for (int k = 0; k < numSlots; ++k) std::fill (out[k], out[k] + n, 0.0f); };
    if (! running.load()) { silence(); return -1; }
    const int ga = genAck.load (std::memory_order_acquire);
    if (ga != myReaderGen)
    {
        myReaderGen = ga;
        rd.store (0, std::memory_order_relaxed);
        primed = false;
        readerGen.store (ga, std::memory_order_release);
        silence();
        return -1;
    }
    const auto avail = std::max<int64_t> (0, static_cast<int64_t> (wr.load (std::memory_order_acquire) - rd.load (std::memory_order_relaxed)));
    const bool loop = loopOn.load();
    const int64_t b = base.load(), r = static_cast<int64_t> (rd.load (std::memory_order_relaxed));
    auto mapped = [&] (int64_t p)
    {
        if (! loop) return p;
        const int64_t to = loopTo.load() < 0 ? len : loopTo.load(), from = loopFrom.load(), span = std::max<int64_t> (1, to - from);
        return p >= to ? from + (p - to) % span : p;
    };
    const int64_t remaining = loop ? kRing : std::max<int64_t> (0, len - (b + r));
    if (! primed)
    {
        if (avail >= std::min<int64_t> (kRing / 2, remaining) && (avail > 0 || remaining == 0)) primed = true;
        else { silence(); return -1; }
    }
    if (! loop && remaining == 0) { done = true; silence(); posNow = len; return -1; }
    const int64_t p0 = mapped (b + r);
    int want = n;
    if (loop)
    {
        const int64_t to = loopTo.load() < 0 ? len : loopTo.load();
        if (p0 < to) want = static_cast<int> (std::min<int64_t> (n, to - p0));        // stop at the loop jump
    }
    const int take = static_cast<int> (std::min<int64_t> (want, avail));
    if (take < want && (loop || remaining > take)) under.fetch_add (1, std::memory_order_relaxed);
    frames = take;
    const uint64_t r0 = static_cast<uint64_t> (r);
    for (int k = 0; k < slots; ++k)
    {
        const auto& d = rings[static_cast<size_t> (k)].d;
        for (int j = 0; j < take; ++j) out[k][j] = d[static_cast<size_t> ((r0 + static_cast<uint64_t> (j)) & (kRing - 1))];
        std::fill (out[k] + take, out[k] + n, 0.0f);
    }
    for (int k = slots; k < numSlots; ++k) std::fill (out[k], out[k] + n, 0.0f);
    rd.store (r0 + static_cast<uint64_t> (take), std::memory_order_release);
    posNow = mapped (b + r + take);
    if (! loop && b + r + take >= len) done = true;
    return p0;
}

} // namespace mateo::obj
