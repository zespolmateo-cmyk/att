// Mateo Infinity Pro - head related impulse responses (etap M7).
// Directions: azimuth in degrees, 0 = straight ahead, positive to the LEFT (the SOFA convention),
// elevation positive up. Speaker L of a stereo pair is at +30, P at -30.
//   * SphericalHeadModel: the structural model of Brown and Duda (IEEE Trans. Speech Audio Proc. 6(5),
//     1998): head shadow of a rigid sphere (one pole, one zero per ear, depending on the angle between
//     the source and the ear) and the delay around the sphere (Woodworth). No pinna: front and back
//     differ in the shadow only. Built in, no data set needed.
//   * SofaHrir: a measured set (an AES69 SOFA file the user opens) read with libmysofa, resampled to the
//     project rate, interpolated between the measured directions.
#pragma once

#include <memory>
#include <string>
#include <vector>

struct MYSOFA_EASY;      // libmysofa (global namespace)

namespace mateo::spatial
{

struct Hrir
{
    std::vector<double> left, right;
};

class HrirSource
{
public:
    virtual ~HrirSource() = default;
    virtual Hrir get (double azDeg, double elDeg) const = 0;
    virtual std::string name() const = 0;
    virtual double sampleRate() const = 0;
};

class SphericalHeadModel : public HrirSource
{
public:
    explicit SphericalHeadModel (double fs, double headRadiusM = 0.0875, int taps = 256);
    Hrir get (double azDeg, double elDeg) const override;
    std::string name() const override { return "model głowy kulistej (Brown i Duda)"; }
    double sampleRate() const override { return fs; }

    // delay of the sound at one ear relative to the centre of the head (seconds, Woodworth / Brown-Duda);
    // incidenceRad: angle between the source direction and the ear axis
    static double earDelay (double incidenceRad, double headRadiusM, double c = 343.0);
    // magnitude of the head shadow at one ear (dB)
    static double shadowDb (double incidenceRad, double hz, double headRadiusM, double c = 343.0);

private:
    double fs, a;
    int taps;
};

#if MATEO_WITH_SOFA
class SofaHrir : public HrirSource
{
public:
    ~SofaHrir() override;
    // nullptr and a Polish error when the file cannot be used
    static std::unique_ptr<SofaHrir> open (const std::string& path, double fs, std::string& error);
    Hrir get (double azDeg, double elDeg) const override;
    std::string name() const override { return label; }
    double sampleRate() const override { return fs; }
    int filterLength() const noexcept { return length; }
    int measuredDirections() const noexcept { return directions; }

private:
    SofaHrir() = default;
    ::MYSOFA_EASY* easy = nullptr;
    double fs = 48000.0;
    int length = 0, directions = 0;
    std::string label;
};
#endif

// fractional delay into an impulse response (windowed sinc, 32 taps); adds gain * delta(t - delaySamples)
void addDelayedImpulse (std::vector<double>& ir, double delaySamples, double gain);
// adds h (scaled, delayed by a fractional number of samples) into ir
void addDelayed (std::vector<double>& ir, const std::vector<double>& h, double delaySamples, double gain);

} // namespace mateo::spatial
