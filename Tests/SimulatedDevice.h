// Test audio interface for the plugin tests and the GUI snapshot tool: 16 inputs / 16 outputs,
// output 15 wired back to input 15 through a "cable" (fixed delay, -0.3 dB, a little noise), a test
// tone on inputs 1-2. It runs its own thread like a real driver: in real time for screenshots,
// as fast as possible for tests. It is never part of the plugin itself.
#pragma once

#include "../Source/Core/DSP/Biquad.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace mateo::testing
{

// A small listening room for ACOUSTIC LAB: outputs 1-3 are speakers L, P and SUB, input 3 is the
// measurement microphone at the listening position. Every speaker has its own response, distance and
// one reflection; the room adds a 50 Hz mode. The microphone has a +2 dB shelf at 10 kHz (what its
// calibration file corrects). Known truth for the tests:
//   speaker SPL at the microphone = 20 log10 (RMS of the output) + 108 dB (+ extraGainDb)
//   microphone input RMS          = SPL - 124 dB  (K = 124)
struct Room
{
    static constexpr int kMicInput = 2, kSpeakers = 3;
    static constexpr double kSensitivity = 108.0, kMicK = 124.0, kSpeedOfSound = 343.0;

    std::atomic<bool> calibrator { false };      // acoustic calibrator on the microphone: 1 kHz, 94 dB SPL
    std::atomic<float> extraGainDb { 0.0f };     // turn the speakers up (safety tests)
    std::atomic<int> micPosition { 0 };          // another microphone position: other distances and reflections
    std::atomic<bool> reverb { false };          // diffuse reverberation (feedback delay network), etap M5
    static constexpr double kReverbT60 = 0.30, kReverbT60Bass = 0.50, kReverbLevel = 0.10;

    static Room& get() { static Room r; return r; }

    static double distanceM (int spk, int pos = 0) { return (spk == 0 ? 2.401 : (spk == 1 ? 2.430 : 2.572)) + 0.12 * pos * (spk == 1 ? -1.0 : 1.0); }
    static int flightSamples (int spk, double fs, int pos = 0) { return static_cast<int> (std::lround (distanceM (spk, pos) / kSpeedOfSound * fs)); }
    static double reflectionMs (int spk, int pos = 0) { return spk == 0 ? 3.0 + 0.6 * pos : (spk == 1 ? 3.5 + 0.9 * pos : 0.0); }
    static double reflectionGain (int spk, int pos = 0) { return spk == 0 ? 0.3 - 0.06 * pos : (spk == 1 ? 0.25 + 0.05 * pos : 0.0); }
    static std::vector<dsp::BiquadCoeffs> speakerFilters (int spk, double fs)
    {
        using dsp::rbj::Type;
        std::vector<dsp::BiquadCoeffs> f;
        if (spk == 2)
        {
            f.push_back (dsp::rbj::design (Type::HighPass, 25.0, 0.7071, 0.0, fs));
            f.push_back (dsp::rbj::design (Type::LowPass, 120.0, 0.5412, 0.0, fs));
            f.push_back (dsp::rbj::design (Type::LowPass, 120.0, 1.3066, 0.0, fs));
        }
        else
        {
            f.push_back (dsp::rbj::design (Type::HighPass, 45.0, 0.7071, 0.0, fs));
            f.push_back (spk == 0 ? dsp::rbj::design (Type::Peak, 3000.0, 2.0, -3.0, fs)
                                  : dsp::rbj::design (Type::Peak, 2000.0, 1.5, 2.0, fs));
        }
        f.push_back (dsp::rbj::design (Type::Peak, 50.0, 5.0, 6.0, fs));      // room mode
        return f;
    }
    static dsp::BiquadCoeffs micShelf (double fs) { return dsp::rbj::design (dsp::rbj::Type::HighShelf, 10000.0, 0.7071, 2.0, fs); }

    // etap M10: an immersive room - outputs 1-12 are the speakers of a 7.1.4 system (L P C LFE Lss Pss
    // Lrs Prs Ltf Ptf Ltr Ptr) set up a little off the recommendation, each with its own sensitivity;
    // sound falls with distance (1 / r from 2 m) and arrives after its exact (fractional) time of flight;
    // one reflection 4 ms later. The microphone stands at one of the four points of IMMERSIVE LAB.
    std::atomic<bool> immersive { false };
    std::atomic<int> micSlot { 0 };
    static constexpr int kImmersiveSpeakers = 12;
    static constexpr double kSpacing = 0.25, kImmReflMs = 4.0, kImmReflGain = 0.2;
    struct Spk3 { const char* name; double az, el, dist, sensDb; };
    static const Spk3& immersiveSpeaker (int k)
    {
        static const Spk3 s[kImmersiveSpeakers] = {
            { "L", 28.0, 2.0, 2.45, 0.0 }, { "P", -31.0, -1.0, 2.50, 1.0 }, { "C", 0.0, 1.0, 2.40, -0.5 }, { "LFE", 20.0, -15.0, 2.80, 2.0 },
            { "Lss", 95.0, 0.0, 2.10, -1.5 }, { "Pss", -88.0, 3.0, 2.20, 0.5 }, { "Lrs", 140.0, 2.0, 2.60, -2.0 }, { "Prs", -137.0, 0.0, 2.55, 1.5 },
            { "Ltf", 43.0, 40.0, 2.30, -3.0 }, { "Ptf", -47.0, 43.0, 2.25, -2.0 }, { "Ltr", 128.0, 46.0, 2.35, -2.5 }, { "Ptr", -133.0, 38.0, 2.40, -1.0 } };
        return s[std::clamp (k, 0, kImmersiveSpeakers - 1)];
    }
    static std::array<double, 3> immersivePosition (int k)
    {
        const auto& s = immersiveSpeaker (k);
        const double a = s.az * 3.141592653589793 / 180.0, e = s.el * 3.141592653589793 / 180.0;
        return { s.dist * std::cos (e) * std::cos (a), s.dist * std::cos (e) * std::sin (a), s.dist * std::sin (e) };
    }
    static std::array<double, 3> micPointOf (int slot)
    {
        switch (slot) { case 1: return { 0.0, kSpacing, 0.0 }; case 2: return { kSpacing, 0.0, 0.0 }; case 3: return { 0.0, 0.0, kSpacing }; default: return { 0.0, 0.0, 0.0 }; }
    }
    static double immersiveDistance (int k, int slot)
    {
        const auto p = immersivePosition (k), m = micPointOf (slot);
        return std::sqrt ((p[0] - m[0]) * (p[0] - m[0]) + (p[1] - m[1]) * (p[1] - m[1]) + (p[2] - m[2]) * (p[2] - m[2]));
    }
    static std::vector<dsp::BiquadCoeffs> immersiveFilters (int k, double fs)
    {
        using dsp::rbj::Type;
        std::vector<dsp::BiquadCoeffs> f;
        if (k == 3)
        {
            f.push_back (dsp::rbj::design (Type::HighPass, 25.0, 0.7071, 0.0, fs));
            f.push_back (dsp::rbj::design (Type::LowPass, 120.0, 0.5412, 0.0, fs));
            f.push_back (dsp::rbj::design (Type::LowPass, 120.0, 1.3066, 0.0, fs));
        }
        else
        {
            f.push_back (dsp::rbj::design (Type::HighPass, 55.0 + 3.0 * k, 0.7071, 0.0, fs));
            f.push_back (dsp::rbj::design (Type::Peak, 900.0 + 350.0 * k, 1.5, (k % 2 == 0 ? -2.5 : 2.0), fs));
        }
        return f;
    }

    // the true response of a speaker at the microphone in dB SPL for a sine of the given peak level
    // (what a perfect measurement with the microphone file shows), including the reflection
    static double trueLevelDb (int spk, double hz, double fs, double sinePeakDbfs, double extraDb = 0.0)
    {
        double m2 = 1.0;
        for (const auto& c : speakerFilters (spk, fs)) m2 *= c.magnitudeSquared (hz, fs);
        const double w = 2.0 * 3.141592653589793 * hz;
        const double tau = std::lround (reflectionMs (spk) * 1e-3 * fs) / fs;
        const std::complex<double> comb = 1.0 + reflectionGain (spk) * std::polar (1.0, -w * tau);
        return 10.0 * std::log10 (m2 * std::norm (comb)) + kSensitivity + extraDb + sinePeakDbfs - 3.0103;
    }
};

class SimulatedDevice : public juce::AudioIODevice, private juce::Thread
{
public:
    static constexpr int kChannels = 16, kLoopChannel = 14;

    SimulatedDevice (int loopDelaySamples, bool realTime)
        : juce::AudioIODevice (juce::String::fromUTF8 ("Pętla testowa (16 we / 16 wy)"), juce::String::fromUTF8 ("SYMULATOR TESTOWY")),
          juce::Thread ("simulated audio device"), delay (loopDelaySamples), rt (realTime) {}
    ~SimulatedDevice() override { close(); }

    juce::StringArray getOutputChannelNames() override { return names (juce::String::fromUTF8 ("Wyjście")); }
    juce::StringArray getInputChannelNames() override { return names (juce::String::fromUTF8 ("Wejście")); }
    juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0, 96000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 64, 128, 256, 512 }; }
    int getDefaultBufferSize() override { return 256; }

    juce::String open (const juce::BigInteger& ins, const juce::BigInteger& outs, double sr, int bs) override
    {
        activeIn = ins;
        activeOut = outs;
        rate = sr > 0.0 ? sr : 48000.0;
        block = bs > 0 ? bs : 256;
        opened = true;
        return {};
    }
    void close() override { stop(); opened = false; }
    bool isOpen() override { return opened; }
    void start (juce::AudioIODeviceCallback* cb) override
    {
        if (cb == nullptr || playing) return;
        callback = cb;
        cb->audioDeviceAboutToStart (this);
        playing = true;
        startThread (juce::Thread::Priority::high);
    }
    void stop() override
    {
        if (! playing) return;
        signalThreadShouldExit();
        stopThread (4000);
        playing = false;
        if (auto* cb = callback) { callback = nullptr; cb->audioDeviceStopped(); }
    }
    bool isPlaying() override { return playing; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return activeOut; }
    juce::BigInteger getActiveInputChannels() const override { return activeIn; }
    int getOutputLatencyInSamples() override { return 32; }
    int getInputLatencyInSamples() override { return 32; }

private:
    juce::StringArray names (const juce::String& base) const
    {
        juce::StringArray s;
        for (int i = 0; i < kChannels; ++i)
        {
            juce::String extra;
            if (i == kLoopChannel) extra = juce::String::fromUTF8 (" (kabel pętli)");
            else if (base.startsWith (juce::String::fromUTF8 ("Wej")) && i == Room::kMicInput) extra = juce::String::fromUTF8 (" (mikrofon pomiarowy)");
            else if (base.startsWith (juce::String::fromUTF8 ("Wyj")) && i < Room::kSpeakers) extra = i == 0 ? " (L)" : (i == 1 ? " (P)" : " (SUB)");
            s.add (base + " " + juce::String (i + 1) + extra);
        }
        return s;
    }

    void run() override
    {
        std::vector<int> ins, outs;
        for (int c = 0; c < kChannels; ++c) { if (activeIn[c]) ins.push_back (c); if (activeOut[c]) outs.push_back (c); }
        std::vector<std::vector<float>> inBuf (ins.size(), std::vector<float> (static_cast<size_t> (block))), outBuf (outs.size(), std::vector<float> (static_cast<size_t> (block)));
        std::vector<const float*> inPtr;
        std::vector<float*> outPtr;
        for (auto& b : inBuf) inPtr.push_back (b.data());
        for (auto& b : outBuf) outPtr.push_back (b.data());
        size_t ringSize = 1;
        while (ringSize < static_cast<size_t> (delay + 4 * block)) ringSize <<= 1;
        std::vector<float> ring (ringSize, 0.0f);
        std::mt19937 rng (5);
        std::normal_distribution<float> noise (0.0f, 1.6e-5f);   // about -96 dBFS
        const float cableGain = std::pow (10.0f, -0.3f / 20.0f);
        // the room: filtered speaker signals in their own rings, read after the cable delay plus the flight
        auto& room = Room::get();
        std::vector<std::vector<dsp::Biquad>> spkF (Room::kSpeakers);
        std::vector<int> spkDelay (Room::kSpeakers), spkRefl (Room::kSpeakers);
        for (int k = 0; k < Room::kSpeakers; ++k)
        {
            for (const auto& c : Room::speakerFilters (k, rate)) { dsp::Biquad b; b.set (c); spkF[static_cast<size_t> (k)].push_back (b); }
            spkDelay[static_cast<size_t> (k)] = delay + Room::flightSamples (k, rate);
            spkRefl[static_cast<size_t> (k)] = static_cast<int> (std::lround (Room::reflectionMs (k) * 1e-3 * rate));
        }
        size_t roomRing = 1;
        while (roomRing < static_cast<size_t> (delay + 2000 + 4 * block)) roomRing <<= 1;
        std::vector<std::vector<float>> spkRing (Room::kSpeakers, std::vector<float> (roomRing, 0.0f));
        dsp::Biquad shelf;
        shelf.set (Room::micShelf (rate));
        const double toMic = std::pow (10.0, (Room::kSensitivity - Room::kMicK) / 20.0);
        const double calAmp = std::sqrt (2.0) * std::pow (10.0, (94.0 - Room::kMicK) / 20.0);
        // reverberation: 4 delay lines, Hadamard feedback, longer decay below about 150 Hz
        std::array<std::vector<double>, 4> fdn;
        std::array<int, 4> fdnPos {};
        std::array<double, 4> gHi {}, gLo {};
        std::array<dsp::Biquad, 4> lp;
        const int baseLen[4] = { 1069, 1319, 1567, 1823 };
        for (int k = 0; k < 4; ++k)
        {
            const int len = std::max (8, static_cast<int> (baseLen[k] * rate / 48000.0));
            fdn[static_cast<size_t> (k)].assign (static_cast<size_t> (len), 0.0);
            gHi[static_cast<size_t> (k)] = std::pow (10.0, -3.0 * len / (rate * Room::kReverbT60));
            gLo[static_cast<size_t> (k)] = std::pow (10.0, -3.0 * len / (rate * Room::kReverbT60Bass));
        }
        for (auto& b : lp) b.set (dsp::rbj::design (dsp::rbj::Type::LowPass, 150.0, 0.7071, 0.0, rate));
        // etap M10: the immersive room (fractional delays: Hann-windowed sinc, 16 taps each side)
        constexpr int kTaps = 16;
        std::vector<std::vector<dsp::Biquad>> immF (Room::kImmersiveSpeakers);
        for (int k = 0; k < Room::kImmersiveSpeakers; ++k)
            for (const auto& c : Room::immersiveFilters (k, rate)) { dsp::Biquad b; b.set (c); immF[static_cast<size_t> (k)].push_back (b); }
        std::vector<std::vector<float>> immRing (Room::kImmersiveSpeakers, std::vector<float> (roomRing, 0.0f));
        std::vector<long long> immInt (Room::kImmersiveSpeakers, 0);
        std::vector<std::array<double, 2 * kTaps>> immW (Room::kImmersiveSpeakers);
        std::vector<double> immGain (Room::kImmersiveSpeakers, 0.0);
        int shownSlot = -1;
        auto placeMic = [&] (int slot)
        {
            for (int k = 0; k < Room::kImmersiveSpeakers; ++k)
            {
                const double dist = Room::immersiveDistance (k, slot);
                const double d = delay + dist / Room::kSpeedOfSound * rate;
                const long long di = static_cast<long long> (std::floor (d));
                const double f = d - static_cast<double> (di);
                immInt[static_cast<size_t> (k)] = di;
                for (int j = -kTaps + 1; j <= kTaps; ++j)
                {
                    const double x = j - f;        // the value at t - d is sum_j ring[t - di - j] * w(j - f)... see below
                    const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (3.141592653589793 * x) / (3.141592653589793 * x);
                    immW[static_cast<size_t> (k)][static_cast<size_t> (j + kTaps - 1)] = sinc * (0.5 + 0.5 * std::cos (3.141592653589793 * x / kTaps));
                }
                immGain[static_cast<size_t> (k)] = std::pow (10.0, Room::immersiveSpeaker (k).sensDb / 20.0) * 2.0 / dist;
            }
        };
        const int immRefl = static_cast<int> (std::lround (Room::kImmReflMs * 1e-3 * rate));
        long long t = 0;
        int shownPos = 0;
        auto next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            if (room.micPosition.load() != shownPos)
            {
                shownPos = room.micPosition.load();
                for (int k = 0; k < Room::kSpeakers; ++k)
                {
                    spkDelay[static_cast<size_t> (k)] = delay + Room::flightSamples (k, rate, shownPos);
                    spkRefl[static_cast<size_t> (k)] = static_cast<int> (std::lround (Room::reflectionMs (k, shownPos) * 1e-3 * rate));
                }
            }
            for (size_t k = 0; k < ins.size(); ++k)
                for (int i = 0; i < block; ++i)
                {
                    const long long ti = t + i;
                    float v = noise (rng);
                    if (ins[k] == kLoopChannel && ti >= delay) v += cableGain * ring[static_cast<size_t> (ti - delay) & (ringSize - 1)];
                    else if (ins[k] < 2) v += 0.2f * static_cast<float> (std::sin (6.283185307179586 * (220.0 + 110.0 * ins[k]) * static_cast<double> (ti) / rate));
                    else if (ins[k] == Room::kMicInput && room.immersive.load())
                    {
                        if (room.micSlot.load() != shownSlot) { shownSlot = room.micSlot.load(); placeMic (shownSlot); }
                        const double g = toMic * std::pow (10.0, room.extraGainDb.load() / 20.0);
                        double p = 0.0;
                        for (int sp = 0; sp < Room::kImmersiveSpeakers; ++sp)
                        {
                            const auto& rg = immRing[static_cast<size_t> (sp)];
                            const auto& w = immW[static_cast<size_t> (sp)];
                            // x(t - di - f) = sum_j x(t - di - j) * h(j - f)
                            for (int pass = 0; pass < 2; ++pass)
                            {
                                const long long base = ti - immInt[static_cast<size_t> (sp)] - (pass == 1 ? immRefl : 0);
                                double v2 = 0.0;
                                for (int j = -kTaps + 1; j <= kTaps; ++j)
                                {
                                    const long long idx = base - j;
                                    if (idx >= 0) v2 += rg[static_cast<size_t> (idx) & (roomRing - 1)] * w[static_cast<size_t> (j + kTaps - 1)];
                                }
                                p += (pass == 0 ? 1.0 : Room::kImmReflGain) * immGain[static_cast<size_t> (sp)] * v2;
                            }
                        }
                        double m = shelf.process (g * p);
                        if (room.calibrator.load()) m += calAmp * std::sin (6.283185307179586 * 1000.0 * static_cast<double> (ti) / rate);
                        v = static_cast<float> (juce::jlimit (-1.0, 1.0, m + v));
                    }
                    else if (ins[k] == Room::kMicInput)
                    {
                        const double g = toMic * std::pow (10.0, room.extraGainDb.load() / 20.0);
                        double p = 0.0, direct = 0.0;
                        for (int sp = 0; sp < Room::kSpeakers; ++sp)
                        {
                            const auto& rg = spkRing[static_cast<size_t> (sp)];
                            const long long d = ti - spkDelay[static_cast<size_t> (sp)];
                            if (d >= 0) { p += rg[static_cast<size_t> (d) & (roomRing - 1)]; direct += rg[static_cast<size_t> (d) & (roomRing - 1)]; }
                            const long long dr = d - spkRefl[static_cast<size_t> (sp)];
                            if (Room::reflectionGain (sp, shownPos) > 0.0 && dr >= 0) p += Room::reflectionGain (sp, shownPos) * rg[static_cast<size_t> (dr) & (roomRing - 1)];
                        }
                        if (room.reverb.load())
                        {
                            double v[4];
                            for (int k = 0; k < 4; ++k) v[k] = fdn[static_cast<size_t> (k)][static_cast<size_t> (fdnPos[static_cast<size_t> (k)])];
                            const double u[4] = { 0.5 * (v[0] + v[1] + v[2] + v[3]), 0.5 * (v[0] - v[1] + v[2] - v[3]),
                                                  0.5 * (v[0] + v[1] - v[2] - v[3]), 0.5 * (v[0] - v[1] - v[2] + v[3]) };
                            for (int k = 0; k < 4; ++k)
                            {
                                const auto kk = static_cast<size_t> (k);
                                const double y = gHi[kk] * u[k] + (gLo[kk] - gHi[kk]) * lp[kk].process (u[k]);
                                fdn[kk][static_cast<size_t> (fdnPos[kk])] = direct + y;
                                fdnPos[kk] = (fdnPos[kk] + 1) % static_cast<int> (fdn[kk].size());
                            }
                            p += Room::kReverbLevel * (v[0] + v[1] + v[2] + v[3]);
                        }
                        double m = shelf.process (g * p);
                        if (room.calibrator.load()) m += calAmp * std::sin (6.283185307179586 * 1000.0 * static_cast<double> (ti) / rate);
                        v = static_cast<float> (juce::jlimit (-1.0, 1.0, m + v));     // the converter clips at full scale
                    }
                    inBuf[k][static_cast<size_t> (i)] = v;
                }
            if (auto* cb = callback)
                cb->audioDeviceIOCallbackWithContext (inPtr.data(), static_cast<int> (inPtr.size()), outPtr.data(), static_cast<int> (outPtr.size()), block, {});
            for (size_t k = 0; k < outs.size(); ++k)
            {
                if (outs[k] == kLoopChannel)
                    for (int i = 0; i < block; ++i) ring[static_cast<size_t> (t + i) & (ringSize - 1)] = outBuf[k][static_cast<size_t> (i)];
                if (outs[k] < Room::kImmersiveSpeakers && room.immersive.load())
                {
                    auto& fl = immF[static_cast<size_t> (outs[k])];
                    auto& rg = immRing[static_cast<size_t> (outs[k])];
                    for (int i = 0; i < block; ++i)
                    {
                        double x = outBuf[k][static_cast<size_t> (i)];
                        for (auto& b : fl) x = b.process (x);
                        rg[static_cast<size_t> (t + i) & (roomRing - 1)] = static_cast<float> (x);
                    }
                }
                else if (outs[k] < Room::kSpeakers)
                {
                    auto& fl = spkF[static_cast<size_t> (outs[k])];
                    auto& rg = spkRing[static_cast<size_t> (outs[k])];
                    for (int i = 0; i < block; ++i)
                    {
                        double x = outBuf[k][static_cast<size_t> (i)];
                        for (auto& b : fl) x = b.process (x);
                        rg[static_cast<size_t> (t + i) & (roomRing - 1)] = static_cast<float> (x);
                    }
                }
            }
            t += block;
            if (rt)
            {
                next += 1000.0 * block / rate;
                const double wait = next - juce::Time::getMillisecondCounterHiRes();
                if (wait > 0.0) juce::Thread::sleep (static_cast<int> (wait));
            }
            else if ((t / block) % 64 == 0)
                juce::Thread::yield();
        }
    }

    int delay = 1000;
    bool rt = false, opened = false;
    std::atomic<bool> playing { false };
    juce::AudioIODeviceCallback* callback = nullptr;
    juce::BigInteger activeIn, activeOut;
    double rate = 48000.0;
    int block = 256;
};

class SimulatedDeviceType : public juce::AudioIODeviceType
{
public:
    SimulatedDeviceType (int d, bool r) : juce::AudioIODeviceType (juce::String::fromUTF8 ("SYMULATOR TESTOWY")), delay (d), rt (r) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool) const override { return { juce::String::fromUTF8 ("Pętla testowa (16 we / 16 wy)") }; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new SimulatedDevice (delay, rt); }

private:
    int delay;
    bool rt;
};

class SimulatedDeviceManager : public juce::AudioDeviceManager
{
public:
    SimulatedDeviceManager (int loopDelaySamples, bool realTime) : delay (loopDelaySamples), rt (realTime) {}
    void createAudioDeviceTypes (juce::OwnedArray<juce::AudioIODeviceType>& types) override { types.add (new SimulatedDeviceType (delay, rt)); }

    // opens the device with every channel active (48 kHz, 256 samples)
    juce::String openAll (double rate = 48000.0)
    {
        auto err = initialise (SimulatedDevice::kChannels, SimulatedDevice::kChannels, nullptr, false);
        if (err.isNotEmpty()) return err;
        auto s = getAudioDeviceSetup();
        s.useDefaultInputChannels = s.useDefaultOutputChannels = false;
        s.inputChannels.clear();
        s.outputChannels.clear();
        s.inputChannels.setRange (0, SimulatedDevice::kChannels, true);
        s.outputChannels.setRange (0, SimulatedDevice::kChannels, true);
        s.sampleRate = rate;
        s.bufferSize = 256;
        return setAudioDeviceSetup (s, true);
    }

private:
    int delay;
    bool rt;
};

} // namespace mateo::testing
