// Etap M8 verification of the audio source with its own clock (the sound of Windows captured with WASAPI):
// a simulated capture delivers packets in real time with a clock that runs faster or slower than the
// audio interface (ppm), with jitter, dropouts and a format change; the audio side must lock to it
// (clock estimate, buffer at the target), keep the sound clean (sine fit) and recover from every fault.
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Monitor/AsyncSource.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <random>
#include <thread>
#include <vector>

using namespace mateo;

namespace
{
    constexpr double kPi = 3.141592653589793;

    // capture and audio interface on one simulated time line
    struct Sim
    {
        monitor::AsyncSource src;
        double inRate = 48000.0, outRate = 48000.0, ppm = 0.0;
        int packet = 480, block = 256;
        double jitterSec = 0.0;
        bool timeStamps = true;
        double toneHz = 0.0, toneAmp = 0.5;
        std::mt19937 rng { 5 };

        double tIn = 0.0, tOut = 0.0, time = 0.0;
        long long inFrames = 0;
        bool producerStopped = false, consumerStopped = false;
        std::vector<float> pl, pr;
        std::vector<double> ol, orr;

        void start()
        {
            src.prepare (outRate, block);
            src.setInputRate (inRate);
            pl.resize (static_cast<size_t> (packet));
            pr.resize (static_cast<size_t> (packet));
            ol.resize (static_cast<size_t> (block));
            orr.resize (static_cast<size_t> (block));
        }
        // runs until 'until' seconds; onBlock gets every output block with its start time
        void run (double until, const std::function<void (const double*, const double*, int, double)>& onBlock = {})
        {
            pl.resize (static_cast<size_t> (packet));
            pr.resize (static_cast<size_t> (packet));
            std::uniform_real_distribution<double> jit (0.0, jitterSec);
            const double packetPeriod = packet / (inRate * (1.0 + ppm * 1e-6));
            const double blockPeriod = block / outRate;
            double deliver = tIn + (jitterSec > 0.0 ? jit (rng) : 0.0);
            while (true)
            {
                const double next = std::min (deliver, tOut);
                if (next > until) break;
                time = next;
                if (deliver <= tOut)
                {
                    if (! producerStopped)
                    {
                        for (int i = 0; i < packet; ++i)
                        {
                            const double v = toneHz > 0.0 ? toneAmp * std::sin (2.0 * kPi * toneHz * static_cast<double> (inFrames + i) / inRate) : 0.0;
                            pl[static_cast<size_t> (i)] = static_cast<float> (v);
                            pr[static_cast<size_t> (i)] = static_cast<float> (-v);
                        }
                        src.push (pl.data(), pr.data(), packet, timeStamps ? tIn : -1.0);
                    }
                    inFrames += packet;            // the capture clock runs on, delivered or not
                    tIn += packetPeriod;
                    deliver = std::max (deliver, tIn + (jitterSec > 0.0 ? jit (rng) : 0.0));
                    deliver = std::max (deliver, tIn);
                }
                else
                {
                    if (! consumerStopped)
                    {
                        src.pull (ol.data(), orr.data(), block, timeStamps ? tOut : -1.0);
                        if (onBlock) onBlock (ol.data(), orr.data(), block, tOut);
                    }
                    tOut += blockPeriod;
                }
            }
        }
    };

    // least-squares fit of a sine near f0 (frequency searched); returns residual / signal in dB
    double sineResidualDb (const std::vector<double>& y, double fs, double f0, double& fFound, double& ampFound)
    {
        auto fitAt = [&] (double f, double& amp)
        {
            double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0;
            for (size_t i = 0; i < y.size(); ++i)
            {
                const double s = std::sin (2.0 * kPi * f * i / fs), c = std::cos (2.0 * kPi * f * i / fs);
                ss += s * s; cc += c * c; sc += s * c; ys += y[i] * s; yc += y[i] * c;
            }
            const double det = ss * cc - sc * sc;
            const double a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
            amp = std::sqrt (a * a + b * b);
            double res = 0.0;
            for (size_t i = 0; i < y.size(); ++i)
            {
                const double e = y[i] - a * std::sin (2.0 * kPi * f * i / fs) - b * std::cos (2.0 * kPi * f * i / fs);
                res += e * e;
            }
            return res;
        };
        double lo = f0 - 0.05, hi = f0 + 0.05, amp = 0.0;
        for (int it = 0; it < 40; ++it)
        {
            const double m1 = lo + (hi - lo) * 0.382, m2 = lo + (hi - lo) * 0.618;
            double a1, a2;
            if (fitAt (m1, a1) < fitAt (m2, a2)) hi = m2; else lo = m1;
        }
        fFound = 0.5 * (lo + hi);
        const double res = fitAt (fFound, amp);
        ampFound = amp;
        const double sig = 0.5 * amp * amp * static_cast<double> (y.size());
        return 10.0 * std::log10 (std::max (1e-30, res / sig));
    }
}

MTEST (M8_AsyncSourceLocksToTheClock)
{
    struct Case { double in, out, ppm; int packet, block; };
    const Case cases[] = { { 48000.0, 48000.0, 100.0, 480, 256 },  { 48000.0, 48000.0, -250.0, 480, 256 }, { 44100.0, 48000.0, 50.0, 441, 128 },
                           { 96000.0, 48000.0, -30.0, 960, 512 },   { 48000.0, 96000.0, 20.0, 480, 64 },    { 44100.0, 44100.0, 0.0, 441, 1024 } };
    for (const auto& c : cases)
    {
        Sim s;
        s.inRate = c.in; s.outRate = c.out; s.ppm = c.ppm; s.packet = c.packet; s.block = c.block;
        s.start();
        // frames in (on the output time scale) minus frames out: the buffer plus the wait at the start;
        // averaged over 10 s it must not move - nothing slips, nothing repeats
        auto lag = [&] (const monitor::AsyncSource::Stats& x)
        {
            return (static_cast<double> (x.framesIn) * c.out / (c.in * (1.0 + c.ppm * 1e-6)) - static_cast<double> (x.framesOut)) / c.out * 1000.0;
        };
        double lagA = 0.0, lagB = 0.0;
        int na = 0, nb = 0;
        // locking: the source starts at the target, so the correction only has to find the clock
        double worstStart = 0.0;
        s.run (30.0, [&] (const double*, const double*, int, double) { worstStart = std::max (worstStart, std::abs (s.src.stats().ppm)); });
        mtest::report ("   largest correction while locking, first 30 s [ppm]", worstStart);
        CHECK (worstStart < 1.25 * std::abs (c.ppm) + 20.0);
        s.run (80.0);
        s.run (90.0, [&] (const double*, const double*, int, double) { lagA += lag (s.src.stats()); ++na; });
        const auto a = s.src.stats();
        double worstBuf = 0.0, worstPpm = 0.0;
        s.run (150.0, [&] (const double*, const double*, int, double t)
        {
            const auto st = s.src.stats();
            worstBuf = std::max (worstBuf, std::abs (st.bufferMs - st.targetMs));
            worstPpm = std::max (worstPpm, std::abs (st.ppm - c.ppm));
            if (t >= 140.0) { lagB += lag (st); ++nb; }
        });
        const auto b = s.src.stats();
        lagA /= std::max (1, na);
        lagB /= std::max (1, nb);
        mtest::report (std::to_string (static_cast<int> (c.in)) + " -> " + std::to_string (static_cast<int> (c.out)) + " Hz, clock "
                       + std::to_string (static_cast<int> (c.ppm)) + " ppm: estimate / worst error after 90 s [ppm]", b.ppm);
        mtest::report ("", worstPpm);
        mtest::report ("   buffer / target / worst deviation [ms]", b.bufferMs);
        mtest::report ("", b.targetMs);
        mtest::report ("", worstBuf);
        mtest::report ("   frames in - out, 80-90 s / change until 140-150 s [ms]", lagA);
        mtest::report ("", lagB - lagA);
        CHECK (b.running);
        CHECK (worstPpm < 3.0);
        CHECK (worstBuf < 0.5);
        CHECK (b.underruns == 0 && b.overruns == 0 && b.resets == 0 && b.dropped == 0);
        CHECK (a.underruns == 0);
        CHECK (std::abs (lagB - lagA) < 0.25);          // one lost or repeated packet would be 10 ms
    }
}

MTEST (M8_AsyncSourceSoundQuality)
{
    struct Case { double in, out, ppm; };
    for (const auto& c : { Case { 44100.0, 48000.0, 80.0 }, Case { 48000.0, 48000.0, -120.0 }, Case { 96000.0, 48000.0, 40.0 }, Case { 48000.0, 96000.0, 0.0 } })
    {
        Sim s;
        s.inRate = c.in; s.outRate = c.out; s.ppm = c.ppm;
        s.packet = static_cast<int> (c.in / 100.0);
        s.toneHz = 997.0;
        s.toneAmp = 0.5;
        s.start();
        s.run (60.0);
        std::vector<double> yl, yr;
        s.run (61.0, [&] (const double* l, const double* r, int n, double) { yl.insert (yl.end(), l, l + n); yr.insert (yr.end(), r, r + n); });
        double f = 0.0, amp = 0.0, fR = 0.0, ampR = 0.0;
        const double res = sineResidualDb (yl, c.out, 997.0 * (1.0 + c.ppm * 1e-6), f, amp);
        const double resR = sineResidualDb (yr, c.out, 997.0 * (1.0 + c.ppm * 1e-6), fR, ampR);
        mtest::report (std::to_string (static_cast<int> (c.in)) + " -> " + std::to_string (static_cast<int> (c.out)) + " Hz, " + std::to_string (static_cast<int> (c.ppm))
                       + " ppm, 997 Hz: residual (THD+N) [dB] / level [dB] / frequency error [ppm]", res);
        mtest::report ("", 20.0 * std::log10 (amp / 0.5));
        mtest::report ("", (f / (997.0 * (1.0 + c.ppm * 1e-6)) - 1.0) * 1e6);
        CHECK (res < -90.0 && resR < -90.0);
        CHECK (std::abs (20.0 * std::log10 (amp / 0.5)) < 0.01);
        CHECK (std::abs (f / (997.0 * (1.0 + c.ppm * 1e-6)) - 1.0) < 1e-6);
    }
    // above the new Nyquist frequency nothing passes: 30 kHz at 96 kHz in, 48 kHz out
    {
        Sim s;
        s.inRate = 96000.0; s.outRate = 48000.0; s.packet = 960;
        s.toneHz = 30000.0;
        s.start();
        s.run (20.0);
        double peak = 0.0;
        s.run (21.0, [&] (const double* l, const double*, int n, double) { for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (l[i])); });
        mtest::report ("96 -> 48 kHz: 30 kHz tone at -6 dBFS after the filter [dBFS]", 20.0 * std::log10 (std::max (1e-12, peak)));
        CHECK (20.0 * std::log10 (std::max (1e-12, peak)) < -80.0);
    }
}

MTEST (M8_AsyncSourceRecovers)
{
    // a dropout of the capture (200 ms): one fade out, the target grows, the sound comes back faded in
    {
        Sim s;
        s.ppm = 60.0;
        s.toneHz = 100.0;
        s.start();
        s.run (30.0);
        const double target0 = s.src.stats().targetMs;
        s.producerStopped = true;
        double worstJump = 0.0, last = 0.0;
        bool silentSeen = false, first = true;
        auto watch = [&] (const double* l, const double*, int n, double)
        {
            for (int i = 0; i < n; ++i)
            {
                if (! first) worstJump = std::max (worstJump, std::abs (l[i] - last));
                first = false;
                last = l[i];
                if (l[i] == 0.0) silentSeen = true;
            }
        };
        s.run (30.2, watch);
        s.producerStopped = false;
        s.run (31.0, watch);
        const auto a = s.src.stats();
        s.run (90.0);
        const auto b = s.src.stats();
        mtest::report ("dropout 200 ms: dropouts / target before -> after [ms]", a.underruns);
        mtest::report ("", target0);
        mtest::report ("", b.targetMs);
        // 100 Hz at 0,5: the largest step of the sine itself is 0,0065 per sample
        mtest::report ("   largest sample step through the dropout (sine alone: 0,0065)", worstJump);
        CHECK (a.underruns == 1 && silentSeen);
        CHECK (worstJump < 0.01);
        CHECK (std::abs (b.targetMs - target0 - 10.0) < 0.01);
        CHECK (b.running && b.underruns == 1 && std::abs (b.bufferMs - b.targetMs) < 0.5 && std::abs (b.ppm - 60.0) < 3.0);
    }
    // the audio interface stalls for 300 ms: too much is waiting, the source jumps back to the target
    {
        Sim s;
        s.ppm = -40.0;
        s.start();
        s.run (20.0);
        s.consumerStopped = true;
        s.run (20.3);
        s.consumerStopped = false;
        s.run (60.0);
        const auto b = s.src.stats();
        mtest::report ("audio interface stalled 300 ms: overflows / buffer - target [ms]", b.overruns);
        mtest::report ("", b.bufferMs - b.targetMs);
        CHECK (b.overruns == 1 && b.underruns == 0 && b.running && std::abs (b.bufferMs - b.targetMs) < 0.5);
    }
    // jitter: packets late by up to 8 ms - the target adapts and then no more dropouts
    {
        Sim s;
        s.ppm = 30.0;
        s.jitterSec = 0.008;
        s.start();
        s.run (30.0);
        const int early = s.src.stats().underruns;
        s.run (120.0);
        const auto b = s.src.stats();
        mtest::report ("packets late 0..8 ms: dropouts while adapting / later, target [ms]", early);
        mtest::report ("", b.underruns - early);
        mtest::report ("", b.targetMs);
        CHECK (early <= 3 && b.underruns == early && b.running);
    }
    // a new format of the Windows output (44,1 -> 48 kHz): the stream starts again and locks
    {
        Sim s;
        s.inRate = 44100.0; s.packet = 441; s.ppm = 25.0;
        s.start();
        s.run (20.0);
        s.inRate = 48000.0; s.packet = 480;
        s.src.setInputRate (48000.0);
        s.run (21.0);
        const auto a = s.src.stats();
        s.run (100.0);
        const auto b = s.src.stats();
        mtest::report ("format 44,1 -> 48 kHz: resets / running after 1 s / clock estimate [ppm]", b.resets);
        mtest::report ("", a.running ? 1.0 : 0.0);
        mtest::report ("", b.ppm);
        CHECK (b.resets == 1 && a.running && b.inputRate == 48000.0 && std::abs (b.ppm - 25.0) < 3.0 && b.underruns == 0);
    }
    // a full ring (nobody reads): the producer drops and counts, never blocks
    {
        monitor::AsyncSource s;
        s.setInputRate (48000.0);
        std::vector<float> z (1000, 0.25f);
        for (int i = 0; i < 300; ++i) s.push (z.data(), z.data(), 1000);
        const auto st = s.stats();
        CHECK (st.dropped == 300 * 1000 - monitor::AsyncSource::kRingFrames);
    }
}

MTEST (M8_AsyncSourceRealTime)
{
    // no allocation on the audio side
    {
        Sim s;
        s.ppm = 15.0;
        s.toneHz = 440.0;
        s.start();
        s.run (5.0);
        gAllocs = 0;
        gCountAllocs = true;
        s.run (15.0);
        gCountAllocs = false;
        mtest::report ("allocations in 10 s of capture and playback", static_cast<double> (gAllocs.load()));
        CHECK (gAllocs.load() == 0);
    }
    // cost: one second of 44,1 -> 48 kHz stereo
    {
        monitor::AsyncSource s;
        s.prepare (48000.0, 256);
        s.setInputRate (44100.0);
        std::vector<double> l (256), r (256);
        s.pull (l.data(), r.data(), 256);             // the stream starts
        std::vector<float> in (236);
        for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float> (0.3 * std::sin (0.07 * static_cast<double> (i)));
        double sec = 0.0;
        int blocks = 0;
        for (int i = 0; i < 4000; ++i)
        {
            s.push (in.data(), in.data(), 236);       // a little more than 256 * 44100 / 48000
            const auto t0 = std::chrono::steady_clock::now();
            s.pull (l.data(), r.data(), 256);
            sec += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            ++blocks;
        }
        const auto st = s.stats();
        const double load = 100.0 * sec / (blocks * 256 / 48000.0);
        mtest::report ("44,1 -> 48 kHz stereo: share of one core [%] (playing: running, output frames)", load);
        mtest::report ("", st.running ? 1.0 : 0.0);
        mtest::report ("", static_cast<double> (st.framesOut));
        CHECK (st.running && st.framesOut > 3000 * 256);
        CHECK (load < 3.0);
    }
    // two real threads: the capture every 10 ms, the audio every 5,3 ms
    {
        monitor::AsyncSource s;
        s.prepare (48000.0, 256);
        s.setInputRate (48000.0);
        std::atomic<bool> stop { false };
        std::thread producer ([&]
        {
            std::vector<float> l (480), r (480);
            long long k = 0;
            auto next = std::chrono::steady_clock::now();
            while (! stop.load())
            {
                for (int i = 0; i < 480; ++i) { l[static_cast<size_t> (i)] = static_cast<float> (0.3 * std::sin (2.0 * kPi * 440.0 * (k + i) / 48000.0)); r[static_cast<size_t> (i)] = l[static_cast<size_t> (i)]; }
                k += 480;
                s.push (l.data(), r.data(), 480);
                next += std::chrono::microseconds (10000);
                std::this_thread::sleep_until (next);
            }
        });
        std::vector<double> l (256), r (256);
        bool finite = true;
        double peak = 0.0;
        auto next = std::chrono::steady_clock::now();
        for (int b = 0; b < 375; ++b)       // 2 s
        {
            s.pull (l.data(), r.data(), 256);
            for (int i = 0; i < 256; ++i) { finite = finite && std::isfinite (l[static_cast<size_t> (i)]); peak = std::max (peak, std::abs (l[static_cast<size_t> (i)])); }
            next += std::chrono::microseconds (5333);
            std::this_thread::sleep_until (next);
        }
        stop = true;
        producer.join();
        const auto st = s.stats();
        mtest::report ("two threads, 2 s: running / peak / dropouts (timing of this machine)", st.running ? 1.0 : 0.0);
        mtest::report ("", peak);
        mtest::report ("", st.underruns);
        CHECK (finite && peak <= 0.3001);
        CHECK (st.framesOut > 48000);
    }
}
