// Mateo Infinity Pro - dB SPL calibration of the measurement input.
// One number K turns the RMS level of the microphone input into sound pressure level:
//     SPL = 20 log10 (RMS) + K
// It comes from one of three methods; each reading carries the method and its accuracy:
//   * acoustic calibrator (94 / 114 dB SPL at 1 kHz on the microphone)    about +-0.3 dB
//   * sound level meter next to the microphone, pink noise from a speaker  about +-1..2 dB
//   * computed from the chain: mic sensitivity, preamp gain, interface level  about +-1..3 dB
// The preamp gain must not change after calibrating.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace mateo::acoustic
{

struct SplCalibration
{
    enum class Method { None = 0, Calibrator = 1, SplMeter = 2, Chain = 3 };

    Method method = Method::None;
    double offsetDb = 0.0;          // K
    double uncertaintyDb = 0.0;
    std::string when, note;

    bool valid() const noexcept { return method != Method::None; }
    double spl (double rms) const noexcept { return 20.0 * std::log10 (std::max (rms, 1e-12)) + offsetDb; }

    // tone of the calibrator measured in a narrow band around 1 kHz (RMS of the input)
    static SplCalibration fromCalibrator (double toneRms, double calibratorDbSpl)
    {
        return make (Method::Calibrator, calibratorDbSpl - 20.0 * std::log10 (std::max (toneRms, 1e-12)), 0.3);
    }
    // pink noise: RMS of the input with the same weighting (A or C, slow) as the meter, and its reading
    static SplCalibration fromSplMeter (double weightedRms, double meterReadingDb)
    {
        return make (Method::SplMeter, meterReadingDb - 20.0 * std::log10 (std::max (weightedRms, 1e-12)), 1.5);
    }
    // sensitivity in mV/Pa, preamp gain in dB, interface level of a full-scale sine in dBu
    static SplCalibration fromChain (double sensitivityMvPerPa, double preampGainDb, double dBuAtFullScale)
    {
        const double fullScaleSineVolts = 0.7745966692 * std::pow (10.0, dBuAtFullScale / 20.0);
        const double voltsPerDigitalRms = fullScaleSineVolts / 0.7071067812;          // digital RMS 1.0
        const double pascalPerDigitalRms = voltsPerDigitalRms / (std::max (sensitivityMvPerPa, 1e-3) * 1e-3 * std::pow (10.0, preampGainDb / 20.0));
        return make (Method::Chain, 20.0 * std::log10 (pascalPerDigitalRms / 2e-5), 2.0);
    }

    static const char* methodName (Method m)
    {
        switch (m)
        {
            case Method::Calibrator: return "kalibrator akustyczny";
            case Method::SplMeter: return "miernik SPL + szum różowy";
            case Method::Chain: return "obliczona z toru sygnałowego";
            default: return "brak kalibracji";
        }
    }

private:
    static SplCalibration make (Method m, double k, double u)
    {
        SplCalibration c;
        c.method = m;
        c.offsetDb = k;
        c.uncertaintyDb = u;
        return c;
    }
};

} // namespace mateo::acoustic
