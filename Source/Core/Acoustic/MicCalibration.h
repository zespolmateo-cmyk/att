// Mateo Infinity Pro - measurement microphone calibration file.
// Text files with "frequency  dB [phase]" per line: Sonarworks (TXT, 0/30/90 degrees), miniDSP,
// Dayton, REW. Comment lines, tabs, semicolons, commas and decimal commas are accepted; a
// "Sens Factor" line (miniDSP / REW) is read as the sensitivity offset. The file describes the
// deviation of the microphone, so it is subtracted from every measurement.
#pragma once

#include <string>
#include <vector>

namespace mateo::acoustic
{

struct MicCalibration
{
    std::string name;
    std::vector<double> hz, db;
    double sensFactorDb = 0.0;
    bool hasSensFactor = false;

    bool loaded() const noexcept { return hz.size() >= 3; }
    // deviation of the microphone at a frequency (dB), interpolated in log frequency, held at the ends
    double deviationDb (double f) const noexcept;

    // returns an empty calibration and a Polish error message when the text cannot be used
    static MicCalibration parse (const std::string& text, const std::string& name, std::string& error);
};

} // namespace mateo::acoustic
