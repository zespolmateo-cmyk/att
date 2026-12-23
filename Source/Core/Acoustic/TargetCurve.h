// Mateo Infinity Pro - target curves for the room correction (etap M5). A target is the shape the
// corrected response at the listening position should follow, 0 dB at 1 kHz; the correction aligns
// it with the level of the speaker. The presets are typical published shapes and typical studio
// practice; none of them is a measurement of a particular studio.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace mateo::acoustic
{

struct TargetCurve
{
    std::string id, name, description;          // name / description in Polish (UTF-8)
    double tiltDbPerOct = 0.0;                   // over the whole range, around 1 kHz
    double hfSlopeDbPerOct = 0.0, hfFromHz = 2000.0;   // extra slope above hfFromHz
    double bassDb = 0.0, bassHz = 100.0;         // smooth bass shelf, half of it at bassHz

    double rawDb (double hz) const noexcept
    {
        hz = std::max (hz, 1.0);
        double v = tiltDbPerOct * std::log2 (hz / 1000.0);
        if (hz > hfFromHz) v += hfSlopeDbPerOct * std::log2 (hz / hfFromHz);
        v += bassDb / (1.0 + std::pow (hz / std::max (bassHz, 1.0), 4.0));
        return v;
    }
    double valueDb (double hz) const noexcept { return rawDb (hz) - rawDb (1000.0); }
};

inline const std::vector<TargetCurve>& targetPresets()
{
    static const std::vector<TargetCurve> t {
        { "flat", "PŁASKA (neutralna)", "Ta sama głośność w całym paśmie. Punkt wyjścia do pracy na bliskich monitorach.", 0.0, 0.0, 2000.0, 0.0, 100.0 },
        { "ebu", "EBU TECH 3276: -1 dB/okt. od 2 kHz", "Środek tolerancji EBU dla odsłuchu w pomieszczeniu: płasko do 2 kHz, potem łagodny spadek.", 0.0, -1.0, 2000.0, 0.0, 100.0 },
        { "itu", "ITU-R BS.1116: -1,5 dB/okt. od 2 kHz", "Jak EBU, z mocniejszym spadkiem góry dozwolonym przez ITU.", 0.0, -1.5, 2000.0, 0.0, 100.0 },
        { "harman", "W STYLU KRZYWEJ HARMANA (przybliżenie)", "Przybliżenie krzywej preferencji odsłuchu w pomieszczeniu z badań Olive i Toole: równy spadek ok. 0,8 dB/okt. i +2 dB basu. To nie jest oficjalna krzywa.", -0.8, 0.0, 2000.0, 2.0, 105.0 },
        { "mastering", "REŻYSERKA MASTERINGOWA (typowo)", "Typowe ustawienie studiów masteringowych: prawie płasko, łagodne -0,5 dB/okt. powyżej 1 kHz.", 0.0, -0.5, 1000.0, 0.0, 100.0 },
        { "large", "DUŻA REŻYSERKA, MONITORY GŁÓWNE (typowo)", "Typowy odsłuch z daleka w dużej reżyserce: -1,5 dB/okt. powyżej 1 kHz i +2 dB basu.", 0.0, -1.5, 1000.0, 2.0, 80.0 },
        { "nearfield", "BLISKIE POLE NA KONSOLI (typowo)", "Monitory bliskiego pola: płasko, delikatny spadek -1 dB/okt. dopiero od 4 kHz.", 0.0, -1.0, 4000.0, 0.0, 100.0 },
        { "loud", "GŁOŚNY ODSŁUCH / KLUB (typowo)", "Więcej basu do odsłuchu jak w klubie: +6 dB poniżej ok. 90 Hz, lekko ciemniej.", 0.0, -1.0, 2000.0, 6.0, 90.0 } };
    return t;
}

inline const TargetCurve* findTarget (const std::string& id)
{
    for (const auto& t : targetPresets())
        if (t.id == id) return &t;
    return nullptr;
}

inline TargetCurve customTarget (double tilt, double hfSlope, double hfFrom, double bassDb, double bassHz)
{
    TargetCurve t;
    t.id = "custom";
    t.name = "WŁASNA";
    t.description = "Twoje ustawienia: nachylenie, spadek góry i bas.";
    t.tiltDbPerOct = std::clamp (tilt, -3.0, 1.0);
    t.hfSlopeDbPerOct = std::clamp (hfSlope, -4.0, 1.0);
    t.hfFromHz = std::clamp (hfFrom, 500.0, 10000.0);
    t.bassDb = std::clamp (bassDb, -3.0, 10.0);
    t.bassHz = std::clamp (bassHz, 40.0, 300.0);
    return t;
}

} // namespace mateo::acoustic
