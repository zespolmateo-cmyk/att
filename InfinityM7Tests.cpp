// Etap M7 verification: headphone profiles (Equalizer APO / AutoEQ files, fitting to the target of
// the file), the spherical head model against Woodworth and the rigid-sphere shadow, a measured SOFA
// set read with libmysofa (MIT KEMAR from the libmysofa sources, used by the tests only), the virtual
// control room (image-source geometry, decay of the tail measured with the ISO 3382 code of M5,
// interaural coherence, direct to reverberant ratio, loudness), the headphone stage (downmix, exact
// convolution, latency, EQ, MIX untouched, no allocation, cost) and the ANALYZER LAB meters.
#include "TestFramework.h"
#include "AllocCounter.h"
#include "../Source/Core/Acoustic/AcousticMeasurement.h"
#include "../Source/Core/Acoustic/RoomAnalysis.h"
#include "../Source/Core/Analysis/Analyzers.h"
#include "../Source/Core/Engine/AnalogEngine.h"
#include "../Source/Core/Headphone/HeadphoneProfile.h"
#include "../Source/Core/Monitor/InfinityChain.h"
#include "../Source/Core/Spatial/VirtualRoom.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <random>
#include <sstream>

using namespace mateo;

namespace
{
    constexpr double kPi = 3.141592653589793;
    using cd = std::complex<double>;
    using monitor::ChannelRole;

    double magDb (const std::vector<double>& h, double f, double fs) { return 20.0 * std::log10 (std::max (1e-15, std::abs (dsp::firResponse (h, f, fs)))); }
    double groupDelay (const std::vector<double>& h, double f, double fs)
    {
        const double d = 1.0;
        const cd a = dsp::firResponse (h, f - d, fs), b = dsp::firResponse (h, f + d, fs);
        return -std::arg (b * std::conj (a)) / (2.0 * kPi * 2.0 * d);
    }
    // lag (samples) of the cross-correlation maximum of b against a (positive: b later)
    int xcorrLag (const std::vector<double>& a, const std::vector<double>& b, int maxLag)
    {
        double best = -1e300;
        int lag = 0;
        for (int l = -maxLag; l <= maxLag; ++l)
        {
            double s = 0.0;
            for (int i = 0; i < static_cast<int> (a.size()); ++i)
            {
                const int j = i + l;
                if (j >= 0 && j < static_cast<int> (b.size())) s += a[static_cast<size_t> (i)] * b[static_cast<size_t> (j)];
            }
            if (s > best) { best = s; lag = l; }
        }
        return lag;
    }
    std::array<ChannelRole, 16> rolesOf (std::initializer_list<ChannelRole> r)
    {
        std::array<ChannelRole, 16> a {};
        a.fill (ChannelRole::Other);
        size_t i = 0;
        for (auto x : r) a[i++] = x;
        return a;
    }
    void runStage (monitor::HeadphoneStage& hs, std::vector<std::vector<double>>& x, const monitor::HeadphoneSettings& st, int block = 256)
    {
        std::vector<double*> p (x.size());
        for (size_t s = 0; s < x[0].size(); s += static_cast<size_t> (block))
        {
            for (size_t c = 0; c < x.size(); ++c) p[c] = x[c].data() + s;
            hs.process (p.data(), static_cast<int> (x.size()), static_cast<int> (std::min<size_t> (static_cast<size_t> (block), x[0].size() - s)), st);
        }
    }
    // direct convolution of x with h, output length = x length
    std::vector<double> convolve (const std::vector<double>& x, const std::vector<double>& h)
    {
        std::vector<double> y (x.size(), 0.0);
        for (size_t i = 0; i < x.size(); ++i)
        {
            if (x[i] == 0.0) continue;
            for (size_t k = 0; k < h.size() && i + k < y.size(); ++k) y[i + k] += x[i] * h[k];
        }
        return y;
    }
    std::vector<float> toFloat (const std::vector<double>& v) { return std::vector<float> (v.begin(), v.end()); }
}

MTEST (M7_HeadphoneProfileFiles)
{
    const std::string apo =
        "# AutoEQ / Equalizer APO\r\n"
        "Preamp: -6.4 dB\r\n"
        "Filter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.70\r\n"
        "Filter 2: ON PK Fc 2500 Hz Gain -3,2 dB Q 2.10\r\n"
        "Filter 3: OFF PK Fc 4000 Hz Gain 9.0 dB Q 1.00\r\n"
        "Filter 4: ON HSC Fc 10000 Hz Gain -2.0 dB Q 0.70\r\n"
        "Filter: ON LS Fc 30 Hz Gain 1.0 dB\r\n";
    headphone::HeadphoneProfile p;
    std::string err;
    CHECK (headphone::parseEqualizerApo (apo, p, err));
    CHECK (p.bands.size() == 4);
    CHECK_NEAR (p.preampDb, -6.4, 1e-12);
    CHECK (p.bands[0].type == 1 && p.bands[0].hz == 105.0 && p.bands[0].gainDb == 5.5 && p.bands[0].q == 0.70);
    CHECK_NEAR (p.bands[1].gainDb, -3.2, 1e-12);                     // decimal comma read too
    CHECK (p.bands[2].type == 2);
    CHECK (p.bands[3].type == 1 && std::abs (p.bands[3].q - 0.7071) < 1e-3);   // LS without Q
    CHECK_NEAR (p.eqDb (1000.0), dsp::eqDb (p.bands, 1000.0, 48000.0) - 6.4, 1e-12);
    mtest::report ("APO profile: highest gain with preamp [dB]", p.maxGainDb());
    CHECK (p.maxGainDb() <= 0.5);
    // refused: a filter type the stage does not have, a peak without Q, too little preamp, no filters
    CHECK (! headphone::parseEqualizerApo ("Preamp: -3 dB\nFilter 1: ON LP Fc 18000 Hz\n", p, err));
    mtest::report ("refused: " + err, 0.0);
    CHECK (! headphone::parseEqualizerApo ("Filter 1: ON PK Fc 100 Hz Gain 3 dB\n", p, err));
    CHECK (! headphone::parseEqualizerApo ("Preamp: 0 dB\nFilter 1: ON PK Fc 1000 Hz Gain 6 dB Q 1\n", p, err));
    CHECK (! headphone::parseEqualizerApo ("hello\n", p, err));
    // without a Preamp line the headroom is computed
    CHECK (headphone::parseEqualizerApo ("Filter 1: ON PK Fc 1000 Hz Gain 6 dB Q 1\n", p, err));
    CHECK_NEAR (p.maxGainDb(), 0.0, 0.01);

    // AutoEQ results: raw = target + a known error; the fitted EQ must take the error away
    const auto grid = acoustic::logGrid (20.0, 20000.0, 24);
    const std::vector<dsp::EqBand> dev { { 0, 3000.0, 2.0, 6.0 }, { 1, 100.0, 0.7, -4.0 }, { 0, 600.0, 1.5, 2.0 } };
    std::ostringstream csv;
    csv << "frequency,raw,error,target\n";
    for (double f : grid)
    {
        const double target = 4.0 * std::exp (-std::pow (std::log2 (f / 3000.0), 2.0)) - 0.8 * std::log2 (f / 1000.0);
        const double raw = target + dsp::eqDb (dev, f, 48000.0) + 75.0;
        csv << f << "," << raw << "," << (raw - target) << "," << target << "\n";
    }
    std::vector<double> hz, raw, target;
    CHECK (headphone::parseAutoEqCsv (csv.str(), hz, raw, target, err));
    CHECK (hz.size() == grid.size());
    const auto fit = headphone::designFromResponse ("Test", hz, raw, target);
    std::string verr;
    CHECK (fit.validate (verr));
    mtest::report ("AutoEQ CSV: deviation from the target before / after, 20 Hz - 10 kHz [dB RMS]", fit.rmsBeforeDb);
    mtest::report ("", fit.rmsAfterDb);
    mtest::report ("  filters", static_cast<double> (fit.bands.size()));
    CHECK (fit.rmsBeforeDb > 2.0);
    CHECK (fit.rmsAfterDb < 0.5);
    CHECK (fit.maxGainDb() <= 0.01);
    // a file without the target column is refused (no target - no correction)
    CHECK (! headphone::parseAutoEqCsv ("frequency,raw\n20,1\n", hz, raw, target, err));
    mtest::report ("refused: " + err, 0.0);
}

MTEST (M7_SphericalHeadModel)
{
    const double fs = 48000.0, a = 0.0875, c = 343.0;
    spatial::SphericalHeadModel m (fs, a);
    // Woodworth: ITD = a/c (phi + sin phi) for a source in the horizontal plane
    double worst = 0.0;
    for (double az : { 0.0, 15.0, 30.0, 60.0, 90.0 })
    {
        const double phi = az * kPi / 180.0;
        const double itd = spatial::SphericalHeadModel::earDelay (kPi / 2.0 + phi, a, c) - spatial::SphericalHeadModel::earDelay (kPi / 2.0 - phi, a, c);
        worst = std::max (worst, std::abs (itd - a / c * (phi + std::sin (phi))));
    }
    CHECK (worst < 1e-12);
    // in the impulse responses: high-frequency group delay difference = Woodworth (the shadow filter
    // has almost no delay there); at low frequency the sphere gives more (Kuhn)
    worst = 0.0;
    for (double az : { 30.0, 60.0, 90.0 })
    {
        const auto h = m.get (az, 0.0);
        const double hf = groupDelay (h.right, 6000.0, fs) - groupDelay (h.left, 6000.0, fs);
        const double lf = groupDelay (h.right, 150.0, fs) - groupDelay (h.left, 150.0, fs);
        const double phi = az * kPi / 180.0, wood = a / c * (phi + std::sin (phi));
        mtest::report ("ITD at " + std::to_string (static_cast<int> (az)) + " deg: 6 kHz / 150 Hz / Woodworth [ms]", 1000.0 * hf);
        mtest::report ("", 1000.0 * lf);
        mtest::report ("", 1000.0 * wood);
        worst = std::max (worst, std::abs (hf - wood));
        CHECK (lf > hf);
    }
    CHECK (worst < 2.0e-5);
    // ILD: the rigid-sphere shadow, small at low frequency, large at the far ear at high frequency
    const auto h90 = m.get (90.0, 0.0);
    const double ild6k = magDb (h90.left, 6000.0, fs) - magDb (h90.right, 6000.0, fs);
    const double expect = spatial::SphericalHeadModel::shadowDb (0.0, 6000.0, a) - spatial::SphericalHeadModel::shadowDb (kPi, 6000.0, a);
    mtest::report ("ILD at 90 deg, 6 kHz: impulse response / analytic shadow [dB]", ild6k);
    mtest::report ("", expect);
    CHECK_NEAR (ild6k, expect, 0.5);
    CHECK (std::abs (magDb (h90.left, 100.0, fs) - magDb (h90.right, 100.0, fs)) < 0.5);
    // left / right mirror
    const auto p30 = m.get (30.0, 0.0), n30 = m.get (-30.0, 0.0);
    CHECK (p30.left == n30.right && p30.right == n30.left);
    const auto front = m.get (0.0, 0.0);
    CHECK (front.left == front.right);
}

#if MATEO_WITH_SOFA
MTEST (M7_SofaFileKemar)
{
    std::string err;
    auto s = spatial::SofaHrir::open (MATEO_TEST_SOFA, 48000.0, err);
    CHECK (s != nullptr);
    if (s == nullptr) { mtest::report ("SOFA: " + err, 0.0); return; }
    mtest::report ("MIT KEMAR: measured directions", s->measuredDirections());
    mtest::report ("MIT KEMAR: filter length at 48 kHz [samples]", s->filterLength());
    CHECK (s->measuredDirections() > 700);
    // a source on the left: the left ear first and louder
    const auto h = s->get (90.0, 0.0);
    const int lag = xcorrLag (h.left, h.right, 60);
    mtest::report ("KEMAR at 90 deg: ITD from cross-correlation [ms]", 1000.0 * lag / 48000.0);
    CHECK (lag > 0.5e-3 * 48000.0 && lag < 0.85e-3 * 48000.0);
    double ild = 0.0;
    int n = 0;
    for (double f = 2000.0; f <= 8000.0; f *= std::pow (2.0, 1.0 / 6.0)) { ild += magDb (h.left, f, 48000.0) - magDb (h.right, f, 48000.0); ++n; }
    mtest::report ("KEMAR at 90 deg: mean ILD 2 - 8 kHz [dB]", ild / n);
    CHECK (ild / n > 10.0);
    // straight ahead the two ears are nearly alike (KEMAR is close to symmetric)
    const auto f0 = s->get (0.0, 0.0);
    double diff = 0.0;
    n = 0;
    for (double f = 200.0; f <= 8000.0; f *= std::pow (2.0, 1.0 / 6.0)) { diff += std::abs (magDb (f0.left, f, 48000.0) - magDb (f0.right, f, 48000.0)); ++n; }
    mtest::report ("KEMAR at 0 deg: mean left / right difference 200 Hz - 8 kHz [dB]", diff / n);
    CHECK (diff / n < 2.0);
    // another rate: resampled by libmysofa
    auto s44 = spatial::SofaHrir::open (MATEO_TEST_SOFA, 44100.0, err);
    CHECK (s44 != nullptr && s44->sampleRate() == 44100.0);
    // not a SOFA file
    CHECK (spatial::SofaHrir::open (__FILE__, 48000.0, err) == nullptr);
    mtest::report ("refused: " + err, 0.0);
    CHECK (spatial::SofaHrir::open ("/nie/ma/takiego.sofa", 48000.0, err) == nullptr);
}
#endif

MTEST (M7_VirtualControlRoom)
{
    const double fs = 48000.0;
    const auto room = spatial::ebuRoom();
    spatial::SphericalHeadModel head (fs);
    const std::vector<spatial::VirtualSpeaker> spk { spatial::standardSpeaker ("L", 2.0), spatial::standardSpeaker ("P", 2.0) };
    const auto set = spatial::buildBrirs (room, spk, head, fs);
    CHECK (set.ok() && set.early.size() == 2);
    mtest::report ("EBU room: Tm [s]", room.rtS[4]);
    mtest::report ("  mean absorption (Eyring)", set.meanAbsorption);
    mtest::report ("  modelled reflections of L", set.reflections);
    mtest::report ("  tail from [ms]", set.tailStartMs);
    mtest::report ("  critical distance [m]", set.criticalDistanceM);
    mtest::report ("  direct to reverberant, 500 Hz - 2 kHz [dB]", set.directToReverbDb);
    CHECK (set.reflections >= 6);
    // geometry: the six first reflections of L arrive where the image sources are
    {
        const double L = room.lengthM, W = room.widthM, H = room.heightM;
        const double lx = L - room.listenerFromFrontM, ly = W * 0.5, lz = room.listenerHeightM;
        const double sx = lx + 2.0 * std::cos (kPi / 6.0), sy = ly + 2.0 * std::sin (kPi / 6.0), sz = lz;
        const double im[6][3] = { { -sx, sy, sz }, { 2 * L - sx, sy, sz }, { sx, -sy, sz }, { sx, 2 * W - sy, sz }, { sx, sy, -sz }, { sx, sy, 2 * H - sz } };
        int found = 0;
        for (const auto& p : im)
        {
            const double ms = 1000.0 * std::sqrt ((p[0] - lx) * (p[0] - lx) + (p[1] - ly) * (p[1] - ly) + (p[2] - lz) * (p[2] - lz)) / 343.0;
            for (double d : set.firstSpeakerDelaysMs) if (std::abs (d - ms) < 1e-9) { ++found; break; }
        }
        CHECK (found == 6);
        CHECK_NEAR (set.firstSpeakerDelaysMs.front(), 1000.0 * 2.0 / 343.0, 1e-9);
    }
    // the tail decays with the room's reverberation time (ISO 3382 analysis of M5)
    {
        auto ir = set.early[0][0];
        ir.resize (std::max (ir.size(), set.late[0].size()), 0.0);
        for (size_t i = 0; i < set.late[0].size(); ++i) ir[i] += set.late[0][i];
        double worst = 0.0;
        for (int b = 2; b <= 6; ++b)
        {
            const auto d = acoustic::decayOfBand (toFloat (ir), fs, spatial::rtBandHz (b));
            const double got = d.t30 > 0.0 ? d.t30 : d.t20;
            const double rel = got / room.rtS[static_cast<size_t> (b)] - 1.0;
            mtest::report ("tail at " + std::to_string (static_cast<int> (spatial::rtBandHz (b))) + " Hz: T30 measured / room [s]", got);
            mtest::report ("", room.rtS[static_cast<size_t> (b)]);
            worst = std::max (worst, std::abs (rel));
        }
        CHECK (worst < 0.12);
    }
    // the ears hear a diffuse tail: coherent at low frequency, independent above about 1 kHz
    {
        auto coherence = [&] (double fLo, double fHi)
        {
            const auto lp = dsp::rbj::design (dsp::rbj::Type::LowPass, fHi, 0.7071, 0.0, fs), hp = dsp::rbj::design (dsp::rbj::Type::HighPass, fLo, 0.7071, 0.0, fs);
            double sl = 0.0, sr = 0.0, slr = 0.0;
            dsp::Biquad a1, a2, b1, b2;
            a1.set (lp); a2.set (hp); b1.set (lp); b2.set (hp);
            for (size_t i = static_cast<size_t> (set.lateStart); i < set.late[0].size(); ++i)
            {
                const double l = a2.process (a1.process (set.late[0][i])), r = b2.process (b1.process (set.late[1][i]));
                sl += l * l; sr += r * r; slr += l * r;
            }
            return slr / std::sqrt (sl * sr);
        };
        const double low = coherence (40.0, 120.0), high = coherence (2000.0, 8000.0);
        mtest::report ("tail coherence of the ears: 40 - 120 Hz / 2 - 8 kHz", low);
        mtest::report ("", high);
        CHECK (low > 0.6);
        CHECK (std::abs (high) < 0.15);
    }
    // direct to reverberant ratio follows the critical distance (within the HRTF colouring)
    const double drTheory = -20.0 * std::log10 (2.0 / set.criticalDistanceM);
    mtest::report ("direct to reverberant: diffuse-field theory [dB]", drTheory);
    CHECK (std::abs (set.directToReverbDb - drTheory) < 3.0);
    // no room: the direct sound only
    const auto dry = spatial::buildBrirs (spatial::anechoicRoom(), spk, head, fs);
    CHECK (dry.reflections == 0 && dry.late[0].empty());
}

MTEST (M7_HeadphoneStage)
{
    const double fs = 48000.0;
    // stereo bus, no room and no EQ: the signal passes bit for bit
    {
        monitor::HeadphoneStage hs;
        hs.prepare (fs, 256, 2, rolesOf ({ ChannelRole::Left, ChannelRole::Right }));
        std::vector<std::vector<double>> x (2, std::vector<double> (4800));
        std::mt19937 rng (1);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        for (auto& c : x) for (auto& v : c) v = u (rng);
        const auto y0 = x;
        monitor::HeadphoneSettings st;
        st.active = true;
        runStage (hs, x, st);
        CHECK (x == y0);
        CHECK (hs.running() && ! hs.roomRunning());
    }
    // 5.1 bus: ITU-R BS.775 downmix into L / P, every other channel silent
    {
        monitor::HeadphoneStage hs;
        hs.prepare (fs, 256, 6, rolesOf ({ ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe, ChannelRole::SurroundLeft, ChannelRole::SurroundRight }));
        monitor::HeadphoneSettings st;
        st.active = true;
        std::vector<std::vector<double>> w (6, std::vector<double> (4800, 0.0));
        runStage (hs, w, st);
        std::vector<std::vector<double>> x (6, std::vector<double> (512, 0.0));
        x[2][10] = 0.5;    // C
        x[4][20] = 0.5;    // Ls
        x[3][30] = 0.5;    // LFE
        runStage (hs, x, st);
        CHECK_NEAR (x[0][10], 0.5 * 0.70710678118654752, 1e-15);
        CHECK_NEAR (x[1][10], 0.5 * 0.70710678118654752, 1e-15);
        CHECK_NEAR (x[0][20], 0.5 * 0.70710678118654752, 1e-15);
        CHECK (x[1][20] == 0.0 && x[0][30] == 0.0 && x[1][30] == 0.0);
        bool silent = true;
        for (int c = 2; c < 6; ++c) for (double v : x[static_cast<size_t> (c)]) silent = silent && v == 0.0;
        CHECK (silent);
    }
    // the virtual room: exactly the convolution with the room responses, one short partition later
    spatial::SphericalHeadModel head (fs);
    const auto set = spatial::buildBrirs (spatial::ebuRoom(), { spatial::standardSpeaker ("L", 2.0), spatial::standardSpeaker ("P", 2.0) }, head, fs);
    monitor::HeadphoneStage hs;
    hs.prepare (fs, 256, 2, rolesOf ({ ChannelRole::Left, ChannelRole::Right }));
    hs.setBrirs (&set);
    CHECK (hs.hasRoom());
    const int p1 = monitor::HeadphoneStage::latencyFor (fs);
    CHECK (p1 == 128);
    CHECK (hs.roomLatency() == 128);
    monitor::HeadphoneSettings st;
    st.active = true;
    st.virtualRoom = true;
    {
        std::vector<std::vector<double>> w (2, std::vector<double> (9600, 0.0));
        runStage (hs, w, st);
        CHECK (hs.roomRunning() && hs.appliedLatency() == 128);
        const int len = static_cast<int> (1.2 * fs);
        std::vector<std::vector<double>> x (2, std::vector<double> (static_cast<size_t> (len), 0.0));
        std::mt19937 rng (5);
        std::uniform_real_distribution<double> u (-0.2, 0.2);
        for (int i = 0; i < 4800; ++i) { x[0][static_cast<size_t> (i)] = u (rng); x[1][static_cast<size_t> (i)] = u (rng); }
        const auto in = x;
        std::vector<double> sum (in[0].size());
        for (size_t i = 0; i < sum.size(); ++i) sum[i] = in[0][i] + in[1][i];
        runStage (hs, x, st, 300);
        double worst = 0.0, peak = 0.0;
        for (int e = 0; e < 2; ++e)
        {
            const auto a = convolve (in[0], set.early[0][static_cast<size_t> (e)]), b = convolve (in[1], set.early[1][static_cast<size_t> (e)]), c = convolve (sum, set.late[static_cast<size_t> (e)]);
            for (int i = 0; i + p1 < len; ++i)
            {
                const double want = a[static_cast<size_t> (i)] + b[static_cast<size_t> (i)] + c[static_cast<size_t> (i)];
                worst = std::max (worst, std::abs (x[static_cast<size_t> (e)][static_cast<size_t> (i + p1)] - want));
                peak = std::max (peak, std::abs (want));
            }
            for (int i = 0; i < p1; ++i) worst = std::max (worst, std::abs (x[static_cast<size_t> (e)][static_cast<size_t> (i)]));
        }
        mtest::report ("virtual room against direct convolution: worst error / peak", worst);
        mtest::report ("", peak);
        CHECK (worst < 1e-9 * std::max (1.0, peak));
    }
    // loudness: a centred sound (pink-ish noise in L and P) as loud as on plain headphones
    {
        const int len = static_cast<int> (8.0 * fs);
        std::vector<std::vector<double>> x (2, std::vector<double> (static_cast<size_t> (len)));
        std::mt19937 rng (9);
        std::normal_distribution<double> g;
        double b0 = 0, b1 = 0, b2 = 0;
        for (int i = 0; i < len; ++i)
        {
            const double w = g (rng);
            b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
            x[0][static_cast<size_t> (i)] = x[1][static_cast<size_t> (i)] = 0.05 * (b0 + b1 + b2 + w * 0.1848);
        }
        std::vector<float> fl (x[0].begin(), x[0].end());
        const double plain = analysis::LoudnessMeter::integratedOf (fl.data(), fl.data(), len, fs);
        runStage (hs, x, st);
        std::vector<float> ol (x[0].begin(), x[0].end()), orr (x[1].begin(), x[1].end());
        const double room = analysis::LoudnessMeter::integratedOf (ol.data(), orr.data(), len, fs);
        mtest::report ("centred pink noise: plain headphones / virtual room [LUFS]", plain);
        mtest::report ("", room);
        CHECK (std::abs (room - plain) < 1.0);
    }
    // headphone correction: preamp + filters, exactly
    {
        headphone::HeadphoneProfile p;
        std::string err;
        CHECK (headphone::parseEqualizerApo ("Preamp: -5 dB\nFilter 1: ON PK Fc 3000 Hz Gain -4 dB Q 2\nFilter 2: ON LSC Fc 100 Hz Gain 4 dB Q 0.7\n", p, err));
        monitor::HeadphoneStage e;
        e.prepare (fs, 256, 2, rolesOf ({ ChannelRole::Left, ChannelRole::Right }));
        e.setProfile (&p);
        monitor::HeadphoneSettings s2;
        s2.active = true;
        s2.eq = true;
        std::vector<std::vector<double>> w (2, std::vector<double> (4800, 0.0));
        runStage (e, w, s2);
        std::vector<std::vector<double>> x (2, std::vector<double> (48000, 0.0));
        x[0][0] = 0.5;
        runStage (e, x, s2);
        CHECK (e.eqRunning());
        double worst = 0.0;
        for (double f : { 50.0, 100.0, 1000.0, 3000.0, 10000.0 }) worst = std::max (worst, std::abs (magDb (x[0], f, fs) - 20.0 * std::log10 (0.5) - p.eqDb (f, fs)));
        mtest::report ("headphone EQ against the profile [dB]", worst);
        CHECK (worst < 1e-6);
    }
    // switching room / EQ / off never allocates
    {
        std::vector<std::vector<double>> x (2, std::vector<double> (256, 0.0));
        std::mt19937 rng (4);
        std::uniform_real_distribution<double> u (-0.3, 0.3);
        bool finite = true;
        gAllocs = 0;
        gCountAllocs = true;
        for (int blk = 0; blk < 400; ++blk)
        {
            for (auto& c : x) for (auto& v : c) v = u (rng);
            monitor::HeadphoneSettings s3;
            s3.active = (blk / 60) % 3 != 2;
            s3.virtualRoom = (blk / 40) % 2 == 0;
            s3.latency = s3.virtualRoom ? 128 : 0;
            double* ptr[2] = { x[0].data(), x[1].data() };
            hs.process (ptr, 2, 256, s3);
            for (auto& c : x) for (double v : c) finite = finite && std::isfinite (v) && std::abs (v) < 1.0;
        }
        gCountAllocs = false;
        CHECK (gAllocs.load() == 0);
        CHECK (finite);
    }
    // cost: 5.1 through the virtual room, 10 s at 48 kHz in 256-sample blocks
    {
        const auto r51 = rolesOf ({ ChannelRole::Left, ChannelRole::Right, ChannelRole::Centre, ChannelRole::Lfe, ChannelRole::SurroundLeft, ChannelRole::SurroundRight });
        monitor::HeadphoneStage h6;
        h6.prepare (fs, 256, 6, r51);
        std::vector<spatial::VirtualSpeaker> s5;
        for (const auto& n : h6.busSpeakers()) s5.push_back (spatial::standardSpeaker (n, 2.0));
        CHECK (s5.size() == 5);
        const auto set5 = spatial::buildBrirs (spatial::ebuRoom(), s5, head, fs);
        h6.setBrirs (&set5);
        std::vector<std::vector<double>> x (6, std::vector<double> (256, 0.0));
        std::mt19937 rng (6);
        std::uniform_real_distribution<double> u (-0.1, 0.1);
        double busy = 0.0;
        for (int blk = 0; blk < static_cast<int> (10.0 * fs / 256); ++blk)
        {
            double* ptr[6];
            for (size_t c = 0; c < 6; ++c) { for (auto& v : x[c]) v = u (rng); ptr[c] = x[c].data(); }
            const auto t0 = std::chrono::steady_clock::now();
            h6.process (ptr, 6, 256, st);
            busy += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        }
        CHECK (h6.roomRunning());
        mtest::report ("5.1 virtual room: share of one core", busy / 10.0);
        CHECK (busy / 10.0 < 0.3);
    }
}

MTEST (M7_HeadphonesInTheChain)
{
    const double fs = 48000.0;
    auto e = std::make_unique<engine::AnalogEngine>();
    engine::EngineParams ep;
    ep.seed = 3;
    e->setParams (ep);
    e->prepare (fs, 512);
    auto chain = std::make_unique<monitor::InfinityChain>();
    chain->prepare (fs, 512, 2, { ChannelRole::Left, ChannelRole::Right });
    spatial::SphericalHeadModel head (fs);
    const auto set = spatial::buildBrirs (spatial::ebuRoom(), { spatial::standardSpeaker ("L", 2.0), spatial::standardSpeaker ("P", 2.0) }, head, fs);
    chain->headphoneStage().setBrirs (&set);
    monitor::ChainSettings s;
    s.mode = monitor::ListenMode::Monitor;
    s.headphones = true;
    s.virtualRoom = true;
    CHECK (chain->totalLatency (*e, s) == 128);
    s.virtualRoom = false;
    CHECK (chain->totalLatency (*e, s) == 0);
    s.virtualRoom = true;
    monitor::ChainSettings mixS = s;
    mixS.mode = monitor::ListenMode::Mix;
    CHECK (chain->totalLatency (*e, mixS) == e->latencySamples());
    // MIX: bit for bit the chain without headphone settings
    {
        auto e2 = std::make_unique<engine::AnalogEngine>();
        e2->setParams (ep);
        e2->prepare (fs, 512);
        auto ref = std::make_unique<monitor::InfinityChain>();
        ref->prepare (fs, 512, 2, { ChannelRole::Left, ChannelRole::Right });
        std::vector<double> a0 (512), a1 (512), b0 (512), b1 (512);
        std::mt19937 rng (2);
        std::uniform_real_distribution<double> u (-0.5, 0.5);
        bool same = true;
        for (int blk = 0; blk < 30; ++blk)
        {
            for (int i = 0; i < 512; ++i) { a0[static_cast<size_t> (i)] = b0[static_cast<size_t> (i)] = u (rng); a1[static_cast<size_t> (i)] = b1[static_cast<size_t> (i)] = u (rng); }
            double* pa[2] = { a0.data(), a1.data() };
            double* pb[2] = { b0.data(), b1.data() };
            chain->process (*e, mixS, pa, 2, 512, {});
            ref->process (*e2, monitor::ChainSettings {}, pb, 2, 512, {});
            same = same && a0 == b0 && a1 == b1;
        }
        CHECK (same);
        CHECK (! chain->headphoneStage().running());
    }
    // offline export with the room announced: the same latency as a plain delay
    s.nonRealtime = true;
    std::vector<double> L (512, 0.0), R (512, 0.0), outL;
    for (int blk = 0; blk < 12; ++blk)
    {
        std::fill (L.begin(), L.end(), 0.0);
        std::fill (R.begin(), R.end(), 0.0);
        if (blk == 6) L[0] = 0.5;
        double* pp[2] = { L.data(), R.data() };
        chain->process (*e, s, pp, 2, 512, {});
        if (blk >= 6) outL.insert (outL.end(), L.begin(), L.end());
    }
    CHECK (outL[128] == 0.5);
    double other = 0.0;
    for (size_t i = 0; i < outL.size(); ++i) if (i != 128) other = std::max (other, std::abs (outL[i]));
    CHECK (other == 0.0);
}

MTEST (M7_AnalyzerLab)
{
    const double fs = 48000.0;
    // the ring between the audio thread and the GUI keeps order across the wrap and counts losses
    {
        analysis::StereoRing ring;
        ring.prepare (1024);
        std::vector<double> l (700), r (700);
        std::vector<float> ol (2000), orr (2000);
        int next = 0, got = 0;
        bool ordered = true;
        for (int round = 0; round < 20; ++round)
        {
            for (int i = 0; i < 700; ++i) { l[static_cast<size_t> (i)] = next + i; r[static_cast<size_t> (i)] = -(next + i); }
            ring.push (l.data(), r.data(), 700);
            next += 700;
            const int m = ring.pop (ol.data(), orr.data(), 2000);
            for (int i = 0; i < m; ++i) ordered = ordered && ol[static_cast<size_t> (i)] == static_cast<float> (got + i) && orr[static_cast<size_t> (i)] == -ol[static_cast<size_t> (i)];
            got += m;
        }
        CHECK (ordered && got == 14000 && ring.dropped() == 0);
        ring.push (l.data(), r.data(), 700);
        ring.push (l.data(), r.data(), 700);
        CHECK (ring.dropped() == 376);
    }
    // spectrum: a sine reads its peak level; flat-top exact, Hann and Blackman-Harris within their scalloping
    for (auto w : { analysis::Window::FlatTop, analysis::Window::BlackmanHarris, analysis::Window::Hann })
    {
        analysis::SpectrumAnalyzer sa;
        sa.prepare (fs, 16384, w);
        double worst = 0.0;
        for (double f : { 1000.0, 1001.47, 997.3 })
        {
            sa.reset();
            std::vector<double> x (static_cast<size_t> (fs));
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5 * std::sin (2.0 * kPi * f * i / fs);
            sa.push (x.data(), static_cast<int> (x.size()));
            const auto db = sa.sineDb();
            worst = std::max (worst, std::abs (*std::max_element (db.begin(), db.end()) - 20.0 * std::log10 (0.5)));
        }
        const char* name = w == analysis::Window::FlatTop ? "flat-top" : (w == analysis::Window::Hann ? "Hann" : "Blackman-Harris");
        mtest::report (std::string ("sine -6.02 dBFS, ") + name + ": largest error of the peak [dB]", worst);
        CHECK (worst < (w == analysis::Window::FlatTop ? 0.02 : (w == analysis::Window::Hann ? 1.45 : 0.85)));
    }
    // RTA: band levels are true levels for a sine and for noise (AES17 dBFS)
    {
        analysis::SpectrumAnalyzer sa;
        sa.prepare (fs, 16384, analysis::Window::BlackmanHarris);
        sa.setAveraging (0.0);
        std::vector<double> x (static_cast<size_t> (fs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = std::pow (10.0, -10.0 / 20.0) * std::sin (2.0 * kPi * 1000.0 * i / fs);
        sa.push (x.data(), static_cast<int> (x.size()));
        const auto b = sa.bandDb ({ 1000.0 }, 3.0);
        mtest::report ("sine -10 dBFS: its 1/3 octave band [dBFS]", b[0]);
        CHECK_NEAR (b[0], -10.0, 0.05);
        // white noise: the bands add up to the RMS, and rise 3 dB per octave
        std::mt19937 rng (7);
        std::normal_distribution<double> g (0.0, 0.1);
        sa.reset();
        sa.setAveraging (100.0);
        std::vector<double> nz (static_cast<size_t> (20.0 * fs));
        for (auto& v : nz) v = g (rng);
        sa.push (nz.data(), static_cast<int> (nz.size()));
        const auto centres = analysis::octaveCentres (25.0, 20000.0, 3.0);
        const auto bands = sa.bandDb (centres, 3.0);
        double total = 0.0;
        for (double d : bands) total += std::pow (10.0, d / 10.0);
        const double edgeLo = centres.front() / std::pow (2.0, 1.0 / 6.0), edgeHi = centres.back() * std::pow (2.0, 1.0 / 6.0);
        const double expectTotal = 10.0 * std::log10 (2.0 * 0.01 * (edgeHi - edgeLo) / (fs / 2.0));
        mtest::report ("white noise: sum of the 1/3 octave bands / expected [dBFS]", 10.0 * std::log10 (total));
        mtest::report ("", expectTotal);
        CHECK_NEAR (10.0 * std::log10 (total), expectTotal, 0.2);
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        int n = 0;
        for (size_t k = 0; k < centres.size(); ++k)
            if (centres[k] >= 100.0 && centres[k] <= 10000.0)
            {
                const double xo = std::log2 (centres[k] / 1000.0);
                sx += xo; sy += bands[k]; sxx += xo * xo; sxy += xo * bands[k]; ++n;
            }
        const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
        mtest::report ("white noise in 1/3 octave bands: slope [dB/oct]", slope);
        CHECK_NEAR (slope, 3.01, 0.15);
    }
    // stereo meters
    {
        analysis::StereoAnalyzer st;
        st.prepare (fs);
        std::mt19937 rng (3);
        std::normal_distribution<double> g (0.0, 0.1);
        const int n = static_cast<int> (2.0 * fs);
        std::vector<double> l (static_cast<size_t> (n)), r (static_cast<size_t> (n)), m (static_cast<size_t> (n));
        for (auto& v : m) v = g (rng);
        auto run = [&] { st.reset(); st.push (l.data(), r.data(), n); };
        l = m; r = m;
        run();
        CHECK_NEAR (st.correlation(), 1.0, 1e-9);
        CHECK_NEAR (st.monoDb(), 0.0, 1e-6);
        CHECK (st.widthDb() < -100.0);
        for (size_t i = 0; i < r.size(); ++i) r[i] = -m[i];
        run();
        CHECK_NEAR (st.correlation(), -1.0, 1e-9);
        CHECK (st.monoDb() < -100.0);
        for (auto& v : r) v = g (rng);
        run();
        mtest::report ("independent noise: correlation / mono sum [dB] / width [dB]", st.correlation());
        mtest::report ("", st.monoDb());
        mtest::report ("", st.widthDb());
        CHECK (std::abs (st.correlation()) < 0.08);
        CHECK_NEAR (st.monoDb(), -3.01, 0.3);
        CHECK_NEAR (st.widthDb(), 0.0, 0.3);
        for (size_t i = 0; i < l.size(); ++i) { l[i] = 2.0 * m[i]; r[i] = m[i]; }
        run();
        CHECK_NEAR (st.balanceDb(), 6.02, 0.01);
        // the same bass, independent treble: correlation per band
        dsp::Biquad lp1, lp2;
        lp1.set (dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 0.7071, 0.0, fs));
        lp2.set (dsp::rbj::design (dsp::rbj::Type::LowPass, 120.0, 0.7071, 0.0, fs));
        dsp::Biquad h1, h2;
        h1.set (dsp::rbj::design (dsp::rbj::Type::HighPass, 6000.0, 0.7071, 0.0, fs));
        h2.set (dsp::rbj::design (dsp::rbj::Type::HighPass, 6000.0, 0.7071, 0.0, fs));
        for (size_t i = 0; i < l.size(); ++i)
        {
            const double bass = 10.0 * lp2.process (lp1.process (m[i]));
            l[i] = bass + h1.process (g (rng));
            r[i] = bass + h2.process (g (rng));
        }
        run();
        mtest::report ("same bass, independent treble: correlation below 250 Hz / above 4 kHz", st.bandCorrelation (0));
        mtest::report ("", st.bandCorrelation (2));
        CHECK (st.bandCorrelation (0) > 0.95);
        CHECK (std::abs (st.bandCorrelation (2)) < 0.1);
        CHECK (! st.scope().empty());
    }
    // dynamics: a sine -6 dBFS has crest 0 dB (AES17), a stereo 1 kHz sine at -20 dBFS is -20 LUFS: PLR 0
    {
        analysis::DynamicsAnalyzer d;
        d.prepare (fs);
        const int n = static_cast<int> (5.0 * fs);
        std::vector<float> l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i) l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = static_cast<float> (0.1 * std::sin (2.0 * kPi * 1000.0 * i / fs));
        d.push (l.data(), r.data(), n);
        mtest::report ("sine -20 dBFS: peak / RMS / crest / integrated / PLR", d.samplePeakDb());
        mtest::report ("", d.rmsDb());
        mtest::report ("", d.crestDb());
        mtest::report ("", d.integratedLufs());
        mtest::report ("", d.plrDb());
        CHECK_NEAR (d.samplePeakDb(), -20.0, 0.01);
        CHECK_NEAR (d.rmsDb(), -20.0, 0.01);
        CHECK_NEAR (d.crestDb(), 0.0, 0.02);
        CHECK_NEAR (d.integratedLufs(), -20.0, 0.1);
        CHECK_NEAR (d.plrDb(), 0.0, 0.15);
        CHECK (d.history().size() == 50);
        // PSR: the peak of the same 3 s as the short-term loudness. The last 0,3 s 10 dB quieter:
        // the short-term loudness hardly moves, the peak of the 3 s is still the -20 dBFS sine
        const int q = static_cast<int> (0.3 * fs);
        for (int i = 0; i < q; ++i) l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = static_cast<float> (0.0316228 * std::sin (2.0 * kPi * 1000.0 * (n + i) / fs));
        d.push (l.data(), r.data(), q);
        const double expectSt = 10.0 * std::log10 ((2.7 * 1.0 + 0.3 * 0.1) / 3.0) - 20.0;
        mtest::report ("PSR after a quieter 0,3 s: short-term / PSR [dB] (expected", expectSt);
        mtest::report ("", d.shortTermLufs());
        mtest::report ("", d.psrDb());
        CHECK_NEAR (d.shortTermLufs(), expectSt, 0.1);
        CHECK_NEAR (d.psrDb(), -20.0 - expectSt, 0.15);
    }
    // spectrogram: a 1 kHz sine is brightest on the 1 kHz row
    {
        analysis::SpectrumAnalyzer sa;
        sa.prepare (fs, 4096, analysis::Window::Hann);
        analysis::Spectrogram sg;
        sg.prepare (120, 64);
        std::vector<double> x (static_cast<size_t> (0.5 * fs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3 * std::sin (2.0 * kPi * 1000.0 * i / fs);
        for (size_t off = 0; off < x.size(); off += 1024)
        {
            const int before = sa.frames();
            sa.push (x.data() + off, static_cast<int> (std::min<size_t> (1024, x.size() - off)));
            if (sa.frames() != before) sg.add (sa);              // a column for each new frame, as in ANALYZER LAB
        }
        int best = 0;
        for (int row = 0; row < sg.rows(); ++row) if (sg.at (sg.columns() - 1, row) > sg.at (sg.columns() - 1, best)) best = row;
        mtest::report ("spectrogram: brightest row [Hz]", sg.rowHz()[static_cast<size_t> (best)]);
        CHECK (std::abs (std::log2 (sg.rowHz()[static_cast<size_t> (best)] / 1000.0)) < 0.1);
    }
}
