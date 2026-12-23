// Mateo Engineering Studio Pro - Measurement Lab implementation
#include <cstdint>   // GCC 15: no longer included indirectly
#include "Measurement.h"
#include "../DSP/FFT.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <memory>
#include <sstream>
#include <iomanip>
#include <mutex>

namespace mateo::engine::lab
{

//==============================================================================
// netlist used by the offline lab engines when the Analog Matrix holds a "custom netlist" slot
namespace
{
    std::mutex& netlistMutex() { static std::mutex m; return m; }
    std::string& netlistText() { static std::string t; return t; }

    void attachNetlist (AnalogEngine& e, const EngineParams& p)
    {
        if (p.mode != EngineMode::Matrix) return;
        unsigned mask = 0;
        for (int k = 0; k < kMatrixSlots; ++k)
            if (p.matrix[static_cast<size_t> (k)].on && p.matrix[static_cast<size_t> (k)].type == StageType::CustomNetlist) mask |= 1u << k;
        if (mask == 0) return;
        std::string text;
        {
            std::lock_guard<std::mutex> l (netlistMutex());
            text = netlistText();
        }
        if (text.empty()) return;
        NetlistInfo info;
        if (auto bank = NetlistBank::build (text, info, mask))
            e.installNetlistBankNow (std::move (bank));
    }
}

void setLabNetlist (const std::string& text)
{
    std::lock_guard<std::mutex> l (netlistMutex());
    netlistText() = text;
}

namespace
{
    int analysisLength (double fs) { return fs > 100000.0 ? 65536 : 32768; }

    std::vector<double> magnitudeSpectrum (const std::vector<double>& x, size_t start, int n)
    {
        std::vector<std::complex<double>> buf (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i) buf[static_cast<size_t> (i)] = x[start + static_cast<size_t> (i)];
        dsp::fft (buf);
        std::vector<double> mag (static_cast<size_t> (n / 2));
        for (int k = 0; k < n / 2; ++k)
            mag[static_cast<size_t> (k)] = std::abs (buf[static_cast<size_t> (k)]) * 2.0 / n;
        return mag;
    }

    std::complex<double> dftBin (const std::vector<double>& x, size_t start, int n, int bin)
    {
        std::complex<double> acc;
        const double w = -constants::twoPi * bin / n;
        for (int i = 0; i < n; ++i)
            acc += x[start + static_cast<size_t> (i)] * std::polar (1.0, w * i);
        return acc * (2.0 / n);
    }

    EngineParams labDefaults (EngineParams p)
    {
        p.mix = 1.0;
        p.bypass = false;
        p.inputTrimDb = 0.0;
        p.outputTrimDb = 0.0;
        if (p.autoGain == 2) p.autoGain = 1; // dynamic loudness matching would hide level-dependent behaviour
        p.powerGroup = 0;
        return p;
    }
}

void render (const EngineParams& p, double fs, const std::vector<double>& inL, const std::vector<double>& inR,
             std::vector<double>& outL, std::vector<double>& outR, int blockSize, std::uint64_t recallHash)
{
    auto e = std::make_unique<AnalogEngine>();
    e->setParams (p);
    e->prepare (fs, blockSize);
    attachNetlist (*e, p);
    e->recall (recallHash == 0 ? 0x5EEDull : recallHash);
    const size_t n = inL.size();
    outL = inL;
    outR = inR;
    for (size_t off = 0; off < n; off += static_cast<size_t> (blockSize))
    {
        const int len = static_cast<int> (std::min (static_cast<size_t> (blockSize), n - off));
        double* ch[2] = { outL.data() + off, outR.data() + off };
        e->process (ch, 2, len);
    }
}

ThdResult measureThd (EngineParams p, double fs, double freq, double levelDbfs)
{
    p = labDefaults (p);
    p.drift = 0.0;
    const int N = analysisLength (fs);
    const int settle = static_cast<int> (0.4 * fs);
    const int cycles = std::max (1, static_cast<int> (std::lround (freq * N / fs)));
    const double f = cycles * fs / N;
    const double a = dbToGain (levelDbfs);
    std::vector<double> in (static_cast<size_t> (settle + N));
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = a * std::sin (constants::twoPi * f * static_cast<double> (i) / fs);
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);

    const auto mag = magnitudeSpectrum (oL, static_cast<size_t> (settle), N);
    ThdResult r;
    r.frequency = f;
    r.levelDbfs = levelDbfs;
    const double fund = std::max (mag[static_cast<size_t> (cycles)], 1e-30);
    r.fundamentalDbfs = gainToDb (fund);
    double hsum = 0.0;
    for (int h = 2; h <= 10; ++h)
    {
        const int bin = h * cycles;
        if (bin >= N / 2 || h * f > std::min (20000.0, 0.5 * fs)) { r.harmonicsDb[h] = -200.0; continue; }
        const double m = mag[static_cast<size_t> (bin)];
        r.harmonicsDb[h] = gainToDb (m / fund);
        hsum += m * m;
    }
    r.thdPercent = 100.0 * std::sqrt (hsum) / fund;

    const int b0 = std::max (1, static_cast<int> (20.0 * N / fs));
    const int b1 = std::min (N / 2 - 1, static_cast<int> (20000.0 * N / fs));
    double npow = 0.0;
    for (int k = b0; k <= b1; ++k)
        if (k != cycles) npow += mag[static_cast<size_t> (k)] * mag[static_cast<size_t> (k)];
    r.thdnPercent = 100.0 * std::sqrt (npow) / fund;
    return r;
}

ImdResult measureImdSmpte (EngineParams p, double fs, double levelDbfs)
{
    p = labDefaults (p);
    p.drift = 0.0;
    p.noise = 0.0;
    const int N = analysisLength (fs);
    const int settle = static_cast<int> (0.4 * fs);
    const int c1 = std::max (1, static_cast<int> (std::lround (60.0 * N / fs)));
    const int c2 = static_cast<int> (std::lround (7000.0 * N / fs));
    const double f1 = c1 * fs / N, f2 = c2 * fs / N;
    const double peak = dbToGain (levelDbfs);
    const double a1 = peak * 0.8, a2 = peak * 0.2;
    std::vector<double> in (static_cast<size_t> (settle + N));
    for (size_t i = 0; i < in.size(); ++i)
    {
        const double t = static_cast<double> (i) / fs;
        in[i] = a1 * std::sin (constants::twoPi * f1 * t) + a2 * std::sin (constants::twoPi * f2 * t);
    }
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    const auto mag = magnitudeSpectrum (oL, static_cast<size_t> (settle), N);
    const double ref = std::max (mag[static_cast<size_t> (c2)], 1e-30);
    double s = 0.0;
    for (int k = 1; k <= 4; ++k)
    {
        const double lo = mag[static_cast<size_t> (c2 - k * c1)], hi = mag[static_cast<size_t> (c2 + k * c1)];
        s += lo * lo + hi * hi;
    }
    ImdResult r;
    r.imdPercent = 100.0 * std::sqrt (s) / ref;
    return r;
}

std::vector<FreqPoint> measureResponse (EngineParams p, double fs, const std::vector<double>& freqs, double levelDbfs)
{
    p = labDefaults (p);
    p.drift = 0.0;
    p.noise = 0.0;
    std::vector<FreqPoint> out;
    const int N = 16384;
    const int settle = static_cast<int> (0.3 * fs);
    auto probe = std::make_unique<AnalogEngine>();
    probe->setParams (p);
    probe->prepare (fs, 512);
    attachNetlist (*probe, p);
    const int lat = probe->latencySamples();
    const double a = dbToGain (levelDbfs);
    for (double fr : freqs)
    {
        if (fr >= 0.45 * fs) continue;
        const int c = std::max (1, static_cast<int> (std::lround (fr * N / fs)));
        const double f = c * fs / N;
        std::vector<double> in (static_cast<size_t> (settle + N)), ref (static_cast<size_t> (settle + N));
        for (size_t i = 0; i < in.size(); ++i)
        {
            in[i] = a * std::sin (constants::twoPi * f * static_cast<double> (i) / fs);
            ref[i] = a * std::sin (constants::twoPi * f * (static_cast<double> (i) - lat) / fs);
        }
        std::vector<double> oL, oR;
        render (p, fs, in, in, oL, oR);
        const auto yo = dftBin (oL, static_cast<size_t> (settle), N, c);
        const auto yi = dftBin (ref, static_cast<size_t> (settle), N, c);
        const auto h = yo / yi;
        FreqPoint fp;
        fp.hz = f;
        fp.magDb = gainToDb (std::abs (h));
        fp.phaseDeg = std::arg (h) * 180.0 / constants::pi;
        out.push_back (fp);
    }
    return out;
}

double measureNoiseFloor (EngineParams p, double fs)
{
    p = labDefaults (p);
    const int N = analysisLength (fs);
    const int settle = static_cast<int> (0.5 * fs);
    std::vector<double> in (static_cast<size_t> (settle + N), 0.0);
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    std::vector<std::complex<double>> buf (static_cast<size_t> (N));
    const auto w = dsp::blackmanHarris (static_cast<size_t> (N));
    double wpow = 0.0;
    for (int i = 0; i < N; ++i)
    {
        buf[static_cast<size_t> (i)] = oL[static_cast<size_t> (settle + i)] * w[static_cast<size_t> (i)];
        wpow += w[static_cast<size_t> (i)] * w[static_cast<size_t> (i)];
    }
    dsp::fft (buf);
    const int b0 = std::max (1, static_cast<int> (20.0 * N / fs));
    const int b1 = std::min (N / 2 - 1, static_cast<int> (20000.0 * N / fs));
    double pw = 0.0;
    for (int k = b0; k <= b1; ++k) pw += std::norm (buf[static_cast<size_t> (k)]);
    const double rms = std::sqrt (2.0 * pw / (wpow * N));
    return gainToDb (rms * std::sqrt (2.0)); // dBFS (sine-referenced: full-scale sine = 0 dBFS)
}

double measureAliasing (EngineParams p, double fs, double freq, double levelDbfs)
{
    p = labDefaults (p);
    p.drift = 0.0;
    p.noise = 0.0;
    p.depth = 0.0;
    p.crosstalk = 0.0;
    const int N = analysisLength (fs);
    const int settle = static_cast<int> (0.3 * fs);
    const int cycles = static_cast<int> (std::lround (freq * N / fs));
    const double f = cycles * fs / N;
    const double a = dbToGain (levelDbfs);
    std::vector<double> in (static_cast<size_t> (settle + N));
    for (size_t i = 0; i < in.size(); ++i) in[i] = a * std::sin (constants::twoPi * f * static_cast<double> (i) / fs);
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    const auto mag = magnitudeSpectrum (oL, static_cast<size_t> (settle), N);
    const double fund = std::max (mag[static_cast<size_t> (cycles)], 1e-30);
    double alias = 0.0;
    for (int h = 2; h <= 60; ++h)
    {
        const long long hb = static_cast<long long> (h) * cycles;
        if (hb < N / 2) continue; // legitimate harmonic
        long long fb = hb % N;
        if (fb > N / 2) fb = N - fb;
        if (fb <= 2 || fb >= N / 2) continue;
        if (fb % cycles == 0) continue; // coincides with a legitimate harmonic
        const double m = mag[static_cast<size_t> (fb)];
        alias += m * m;
    }
    return gainToDb (std::sqrt (alias) / fund);
}

StabilityResult measureStability (EngineParams p, double fs)
{
    p = labDefaults (p);
    p.noise = 0.0;
    p.drift = 0.0;
    StabilityResult r;
    Rng rng (99);
    const size_t seg = static_cast<size_t> (0.4 * fs);
    std::vector<double> in;
    // 1. +24 dBFS 100 Hz
    for (size_t i = 0; i < seg; ++i) in.push_back (dbToGain (24.0) * std::sin (constants::twoPi * 100.0 * static_cast<double> (i) / fs));
    // 2. full scale white noise
    for (size_t i = 0; i < seg; ++i) in.push_back (rng.bipolar());
    // 3. DC step
    for (size_t i = 0; i < seg; ++i) in.push_back (1.0);
    // 4. +24 dBFS 10 kHz square
    for (size_t i = 0; i < seg; ++i) in.push_back (dbToGain (24.0) * (std::sin (constants::twoPi * 10000.0 * static_cast<double> (i) / fs) >= 0.0 ? 1.0 : -1.0));
    const size_t recoverStart = in.size();
    // 5. normal programme: -20 dBFS 1 kHz for 1.2 s
    const size_t tail = static_cast<size_t> (1.2 * fs);
    for (size_t i = 0; i < tail; ++i) in.push_back (0.1 * std::sin (constants::twoPi * 1000.0 * static_cast<double> (i) / fs));

    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    for (double v : oL)
    {
        if (! std::isfinite (v)) { r.finite = false; break; }
        r.maxOutput = std::max (r.maxOutput, std::abs (v));
    }
    if (! r.finite) return r;

    // recovery: 10 ms RMS windows until within 1 dB of the settled level
    const size_t win = static_cast<size_t> (0.01 * fs);
    double settled = 0.0;
    for (size_t i = in.size() - static_cast<size_t> (0.2 * fs); i < in.size(); ++i) settled += oL[i] * oL[i];
    settled = std::sqrt (settled / (0.2 * fs));
    r.recoveryMs = 1200.0;
    for (size_t s = recoverStart; s + win < in.size(); s += win)
    {
        double e = 0.0;
        for (size_t i = s; i < s + win; ++i) e += oL[i] * oL[i];
        e = std::sqrt (e / win);
        if (std::abs (gainToDb (e / std::max (settled, 1e-12))) < 1.0)
        {
            r.recoveryMs = 1000.0 * static_cast<double> (s - recoverStart) / fs;
            break;
        }
    }

    // impulse response must decay (no limit cycles, no instability)
    std::vector<double> imp (static_cast<size_t> (3.0 * fs), 0.0);
    imp[100] = 0.5;
    render (p, fs, imp, imp, oL, oR);
    // the tail may be long (coupling capacitors), but it must keep decaying: no limit cycles
    double peak = 0.0, mid = 0.0, late = 0.0;
    const size_t w = static_cast<size_t> (0.1 * fs);
    for (size_t i = 0; i < imp.size(); ++i)
    {
        if (! std::isfinite (oL[i])) { r.finite = false; return r; }
        peak = std::max (peak, std::abs (oL[i]));
        if (i >= imp.size() / 2 && i < imp.size() / 2 + w) mid += oL[i] * oL[i];
        if (i >= imp.size() - w) late += oL[i] * oL[i];
    }
    mid = std::sqrt (mid / w); late = std::sqrt (late / w);
    // after 3 s every coupling / bias / supply time constant has settled to < -40 dB; what is left is
    // the chain's own noise / hum floor, which fluctuates by some 20 % between windows - a limit cycle
    // or a slow instability would keep the late window well above the middle one
    r.impulseDecays = late < 1e-2 * peak && (late < 1e-5 * peak || late < 1.5 * mid);
    return r;
}

bool checkBypassExact (EngineParams p, double fs)
{
    p.bypass = true;
    Rng rng (7);
    std::vector<double> in (static_cast<size_t> (fs * 0.5));
    for (auto& v : in) v = 0.5 * rng.bipolar();
    std::vector<double> oL, oR;
    auto probe = std::make_unique<AnalogEngine>();
    probe->setParams (p);
    probe->prepare (fs, 512);
    attachNetlist (*probe, p);
    const size_t lat = static_cast<size_t> (probe->latencySamples());
    render (p, fs, in, in, oL, oR);
    for (size_t i = lat; i < in.size(); ++i)
        if (oL[i] != in[i - lat] || oR[i] != in[i - lat]) return false;
    return true;
}

bool checkMixZeroExact (EngineParams p, double fs)
{
    p.bypass = false;
    p.mix = 0.0;
    p.outputTrimDb = 0.0;
    Rng rng (8);
    std::vector<double> in (static_cast<size_t> (fs * 0.5));
    for (auto& v : in) v = 0.5 * rng.bipolar();
    auto probe = std::make_unique<AnalogEngine>();
    probe->setParams (p);
    probe->prepare (fs, 512);
    attachNetlist (*probe, p);
    const size_t lat = static_cast<size_t> (probe->latencySamples());
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    for (size_t i = lat; i < in.size(); ++i)
        if (oL[i] != in[i - lat]) return false;
    return true;
}

bool checkDeterministic (EngineParams p, double fs)
{
    Rng rng (11);
    std::vector<double> in (static_cast<size_t> (fs * 0.5));
    for (auto& v : in) v = 0.3 * rng.bipolar();
    std::vector<double> aL, aR, bL, bR;
    render (p, fs, in, in, aL, aR, 512, 1234);
    render (p, fs, in, in, bL, bR, 256, 1234); // different block size: must not matter
    for (size_t i = 0; i < in.size(); ++i)
        if (aL[i] != bL[i] || aR[i] != bR[i]) return false;
    return true;
}

double measureMonoLoss (EngineParams p, double fs)
{
    p = labDefaults (p);
    Rng rng (5);
    std::vector<double> in (static_cast<size_t> (fs * 1.0));
    dsp::OnePole lp;
    lp.setCutoff (3000.0, fs);
    for (auto& v : in) v = 0.4 * lp.lowpass (rng.bipolar()) + 0.05 * rng.bipolar();
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    double sum = 0.0, ind = 0.0;
    for (size_t i = static_cast<size_t> (0.2 * fs); i < in.size(); ++i)
    {
        sum += (oL[i] + oR[i]) * (oL[i] + oR[i]);
        ind += 2.0 * (oL[i] * oL[i] + oR[i] * oR[i]);
    }
    return 10.0 * std::log10 (sum / std::max (ind, 1e-30));
}

double measureCpu (EngineParams p, double fs, double seconds)
{
    p = labDefaults (p);
    auto e = std::make_unique<AnalogEngine>();
    e->setParams (p);
    e->prepare (fs, 512);
    attachNetlist (*e, p);
    std::vector<double> l (512), r (512);
    double ph = 0.0;
    const int blocks = static_cast<int> (seconds * fs / 512);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < 512; ++i)
        {
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.25 * std::sin (ph);
            ph += constants::twoPi * 440.0 / fs;
        }
        double* ch[2] = { l.data(), r.data() };
        e->process (ch, 2, 512);
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return 100.0 * secs / (blocks * 512.0 / fs);
}

std::vector<CurvePoint> measureCompressionCurve (EngineParams p, double fs, double fromDb, double toDb, double stepDb)
{
    p = labDefaults (p);
    p.noise = 0.0; p.drift = 0.0; p.depth = 0.0; p.crosstalk = 0.0;
    p.comp.mix = 1.0;
    std::vector<CurvePoint> out;
    const int settle = static_cast<int> (0.8 * fs), meas = static_cast<int> (0.2 * fs);
    for (double lv = fromDb; lv <= toDb + 1e-9; lv += stepDb)
    {
        std::vector<double> in (static_cast<size_t> (settle + meas));
        const double a = dbToGain (lv);
        for (size_t i = 0; i < in.size(); ++i) in[i] = a * std::sin (constants::twoPi * 1000.0 * static_cast<double> (i) / fs);
        std::vector<double> oL, oR;
        render (p, fs, in, in, oL, oR);
        double e = 0.0;
        for (size_t i = static_cast<size_t> (settle); i < in.size(); ++i) e += oL[i] * oL[i];
        CurvePoint c;
        c.inDb = lv;
        c.outDb = gainToDb (std::sqrt (2.0 * e / meas));
        out.push_back (c);
    }
    // gain reduction relative to the chain gain at the lowest level (makeup and stage gains cancel out)
    if (! out.empty())
    {
        const double ref = out.front().outDb - out.front().inDb;
        for (auto& c : out) c.grDb = ref - (c.outDb - c.inDb);
    }
    return out;
}

double measureReleaseTime (EngineParams p, double fs, double burstDbfs, double burstSeconds)
{
    p = labDefaults (p);
    p.noise = 0.0; p.drift = 0.0; p.depth = 0.0; p.crosstalk = 0.0;
    const size_t pre = static_cast<size_t> (0.3 * fs), burst = static_cast<size_t> (burstSeconds * fs), post = static_cast<size_t> (6.0 * fs);
    std::vector<double> in (pre + burst + post);
    const double quiet = dbToGain (-40.0), loud = dbToGain (burstDbfs);
    for (size_t i = 0; i < in.size(); ++i)
    {
        const double a = (i >= pre && i < pre + burst) ? loud : quiet;
        in[i] = a * std::sin (constants::twoPi * 1000.0 * static_cast<double> (i) / fs);
    }
    std::vector<double> oL, oR;
    render (p, fs, in, in, oL, oR);
    // reference: the quiet level before the burst (10 ms RMS windows)
    const size_t w = static_cast<size_t> (0.01 * fs);
    auto rmsAt = [&] (size_t s) { double e = 0.0; for (size_t i = s; i < s + w; ++i) e += oL[i] * oL[i]; return std::sqrt (e / w); };
    const double ref = rmsAt (pre - 2 * w);
    for (size_t s = pre + burst; s + w < in.size(); s += w)
        if (std::abs (gainToDb (rmsAt (s) / ref)) < 1.0)
            return static_cast<double> (s - pre - burst) / fs;
    return 6.0;
}

LabReport runFullSuite (const EngineParams& p, double fs, const Progress& progress, bool quick)
{
    LabReport r;
    r.model = p.mode == EngineMode::SingleAnalog ? modelNamePl (p.model) : "PEŁNY TOR ANALOGOWY";
    auto step = [&] (float f, const char* what) { if (progress) progress (f, what); };

    {
        auto probe = std::make_unique<AnalogEngine>();
        probe->setParams (p);
        probe->prepare (fs, 512);
        attachNetlist (*probe, p);
        r.latency = probe->latencySamples();
        r.operatingPoints = probe->operatingPointReport();
    }
    step (0.05f, "THD 1 kHz");
    r.thd = measureThd (p, fs, 1000.0, -18.0);
    step (0.15f, "THD - wyzszy poziom");
    r.thdHot = measureThd (p, fs, 1000.0, -6.0);
    step (0.25f, "IMD SMPTE");
    r.imd = measureImdSmpte (p, fs, -12.0);
    step (0.35f, "Charakterystyka amplitudowa i fazowa");
    const std::vector<double> fq = quick ? std::vector<double> { 20, 40, 80, 160, 320, 640, 1000, 2000, 4000, 8000, 12000, 20000 }
                                         : std::vector<double> { 10, 20, 31.5, 50, 80, 125, 200, 315, 500, 800, 1250, 2000, 3150, 5000, 8000, 12500, 16000, 20000 };
    r.response = measureResponse (p, fs, fq, -30.0);
    step (0.65f, "Szum wlasny");
    r.noiseFloorDbfs = measureNoiseFloor (p, fs);
    step (0.72f, "Aliasing");
    r.aliasingDb = measureAliasing (p, fs, 15000.0, -6.0);
    step (0.80f, "Stabilnosc / ekstremalne poziomy");
    r.stability = measureStability (p, fs);
    step (0.88f, "Null / bypass / determinizm");
    r.bypassExact = checkBypassExact (p, fs);
    r.mixZeroExact = checkMixZeroExact (p, fs);
    r.deterministic = checkDeterministic (p, fs);
    step (0.93f, "Kompatybilnosc mono");
    r.monoLossDb = measureMonoLoss (p, fs);
    if (isCompressorType (p.compType))
    {
        step (0.94f, "Krzywa kompresji");
        r.compressionCurve = measureCompressionCurve (p, fs, -42.0, 0.0, quick ? 6.0 : 3.0);
    }
    step (0.97f, "CPU");
    r.cpuPercent = measureCpu (p, fs, quick ? 0.5 : 1.5);
    step (1.0f, "gotowe");
    return r;
}

//==============================================================================
DnaFingerprint measureDna (EngineParams p, double fs, const Progress& progress)
{
    p = labDefaults (p);
    DnaFingerprint f;
    auto step = [&] (float v, const char* what) { if (progress) progress (v, what); };
    auto map = [] (double x, double lo, double hi) { return std::clamp (100.0 * (x - lo) / (hi - lo), 0.0, 100.0); };

    step (0.05f, "DNA: harmoniczne");
    {
        const auto t = measureThd (p, fs, 1000.0, -12.0);
        double ee = 1e-30, eo = 1e-30;
        for (int h : { 2, 4, 6 }) ee += std::pow (10.0, t.harmonicsDb[h] / 10.0);
        for (int h : { 3, 5, 7 }) eo += std::pow (10.0, t.harmonicsDb[h] / 10.0);
        f.evenOddDb = 10.0 * std::log10 (ee / eo);
        f.thdHotPercent = measureThd (p, fs, 1000.0, -6.0).thdPercent;
    }
    step (0.25f, "DNA: charakterystyka");
    {
        const auto r = measureResponse (p, fs, { 60.0, 1000.0, 8000.0 }, -24.0);
        if (r.size() == 3) f.tiltDb = (r[0].magDb - r[1].magDb) - (r[2].magDb - r[1].magDb);
    }
    step (0.4f, "DNA: obraz stereo");
    const int n = static_cast<int> (1.0 * fs);
    {
        // band-limited noise, identical in both channels: everything in the side signal comes from the unit
        auto q = p; q.noise = 0.0;
        std::vector<double> in (static_cast<size_t> (n)), oL, oR;
        Rng rng (0xD4A5ull);
        double lp = 0.0, hp = 0.0, prev = 0.0;
        for (auto& v : in)
        {
            const double w = static_cast<double> (rng.next() >> 11) * (1.0 / 9007199254740992.0) - 0.5;
            lp += 0.25 * (w - lp);
            hp = 0.995 * (hp + lp - prev); prev = lp;
            v = 0.35 * hp;
        }
        render (q, fs, in, in, oL, oR);
        double m = 0.0, sd = 0.0;
        for (int i = n / 4; i < n; ++i)
        {
            const double a = 0.5 * (oL[static_cast<size_t> (i)] + oR[static_cast<size_t> (i)]);
            const double b = 0.5 * (oL[static_cast<size_t> (i)] - oR[static_cast<size_t> (i)]);
            m += a * a; sd += b * b;
        }
        f.sideDb = 10.0 * std::log10 ((sd + 1e-30) / (m + 1e-30));
    }
    step (0.55f, "DNA: szum");
    f.noiseDbfs = measureNoiseFloor (p, fs);
    step (0.7f, "DNA: powtarzalność i transjenty");
    {
        // drum-like hits: decaying 110 Hz body and a short click, peak about -8 dBFS
        std::vector<double> in (static_cast<size_t> (n), 0.0);
        const int hit = n / 4;
        for (int h = 0; h < 4; ++h)
            for (int i = 0; i < hit; ++i)
            {
                const double t = i / fs;
                in[static_cast<size_t> (h * hit + i)] = 0.4 * std::exp (-t / 0.06) * std::sin (6.283185307179586 * 110.0 * t)
                                                       + 0.25 * std::exp (-t / 0.002) * std::sin (6.283185307179586 * 2500.0 * t);
            }
        std::vector<double> aL, aR, bL, bR;
        render (p, fs, in, in, aL, aR, 512, 0x1111ull);
        render (p, fs, in, in, bL, bR, 512, 0x2222ull);
        double e = 0.0, eRef = 1e-30, pkI = 0.0, pkO = 0.0, eI = 0.0, eO = 0.0;
        const int lat = 0;
        (void) lat;
        for (int i = hit / 2; i < n; ++i)
        {
            const auto k = static_cast<size_t> (i);
            const double d = aL[k] - bL[k];
            e += d * d; eRef += aL[k] * aL[k];
            pkO = std::max (pkO, std::abs (aL[k])); eO += aL[k] * aL[k];
        }
        for (int i = 0; i < n; ++i) { pkI = std::max (pkI, std::abs (in[static_cast<size_t> (i)])); eI += in[static_cast<size_t> (i)] * in[static_cast<size_t> (i)]; }
        f.residualDb = 10.0 * std::log10 (e / eRef + 1e-30);
        const double crestI = 20.0 * std::log10 (pkI / std::sqrt (eI / n));
        const double crestO = 20.0 * std::log10 (pkO / std::sqrt (eO / (n - hit / 2) + 1e-30) + 1e-30);
        f.crestChangeDb = crestO - crestI;
    }
    f.genes[0] = 0.5 * map (f.evenOddDb, -25.0, 25.0) + 0.5 * map (f.tiltDb, -2.0, 2.0);
    f.genes[1] = map (std::log10 (std::max (f.thdHotPercent, 1e-4)), -2.5, 1.0);
    f.genes[2] = map (f.sideDb, -90.0, -25.0);
    f.genes[3] = map (f.noiseDbfs, -135.0, -75.0);
    f.genes[4] = 100.0 - map (f.residualDb, -120.0, -40.0);
    f.genes[5] = map (f.crestChangeDb, -6.0, 0.5);
    step (1.0f, "DNA: gotowe");
    return f;
}

std::string formatReport (const LabReport& r)
{
    std::ostringstream o;
    o << std::fixed;
    o << "MATEO ENGINEERING STUDIO PRO - RAPORT LABORATORYJNY\nModel / tor: " << r.model << "\n\n";
    o << "Punkty pracy:\n";
    for (const auto& s : r.operatingPoints) o << "  " << s << "\n";
    o << std::setprecision (4);
    o << "\nTHD @1 kHz -18 dBFS : " << r.thd.thdPercent << " %   THD+N " << r.thd.thdnPercent << " %\n";
    o << "  harmoniczne (dBc) :";
    o << std::setprecision (1);
    for (int h = 2; h <= 7; ++h) o << " H" << h << " " << r.thd.harmonicsDb[h];
    o << std::setprecision (4);
    o << "\nTHD @1 kHz  -6 dBFS : " << r.thdHot.thdPercent << " %   THD+N " << r.thdHot.thdnPercent << " %\n";
    o << "IMD SMPTE 60/7k 4:1 : " << r.imd.imdPercent << " %\n";
    o << std::setprecision (1);
    o << "Szum w\xc5\x82" "asny         : " << r.noiseFloorDbfs << " dBFS (20 Hz - 20 kHz)\n";
    o << "Aliasing @15 kHz    : " << r.aliasingDb << " dBc\n";
    o << "Zmiana sumy mono    : " << std::setprecision (3) << r.monoLossDb << " dB\n" << std::setprecision (1);
    o << "\nCharakterystyka amplitudowa i fazowa (-30 dBFS):\n";
    for (const auto& f : r.response)
        o << "  " << std::setw (8) << f.hz << " Hz  " << std::setw (7) << std::setprecision (2) << f.magDb << " dB  " << std::setw (7) << std::setprecision (1) << f.phaseDeg << " st.\n";
    if (! r.compressionCurve.empty())
    {
        o << "\nKrzywa kompresji (1 kHz):\n   wej\xc5\x9b" "cie   wyj\xc5\x9b" "cie   redukcja\n";
        for (const auto& c : r.compressionCurve)
            o << "  " << std::setw (6) << std::setprecision (1) << c.inDb << "  " << std::setw (7) << c.outDb << "  " << std::setw (7) << c.grDb << " dB\n";
    }
    o << "\nStabilno\xc5\x9b\xc4\x87: " << (r.stability.finite ? "sko\xc5\x84" "czona" : "NIESKO\xc5\x83" "CZONA") << ", maks. wyj\xc5\x9b" "cie " << std::setprecision (2) << r.stability.maxOutput
      << ", powr\xc3\xb3t " << std::setprecision (0) << r.stability.recoveryMs << " ms, odpowied\xc5\xba impulsowa " << (r.stability.impulseDecays ? "zanika" : "NIE ZANIKA") << "\n";
    o << "Bypass bit w bit       : " << (r.bypassExact ? "tak" : "NIE") << "\n";
    o << "MIX 0% bit w bit       : " << (r.mixZeroExact ? "tak" : "NIE") << "\n";
    o << "Determinizm (Recall)   : " << (r.deterministic ? "tak" : "NIE") << "\n";
    o << "Latencja               : " << r.latency << " pr\xc3\xb3" "bek\n";
    o << "CPU (ten komputer)     : " << std::setprecision (1) << r.cpuPercent << " % jednego rdzenia\n";
    return o.str();
}

} // namespace mateo::engine::lab
