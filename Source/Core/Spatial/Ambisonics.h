// Mateo Infinity Pro - Ambisonics (etap M9): real spherical harmonics up to order 3 (16 channels),
// ACN channel order, SN3D (AmbiX), N3D and FuMa (MaxN) normalisation, encoding of a direction,
// rotation of a whole scene, point sets on the sphere and max-rE weights.
//
// Directions as everywhere in Mateo: x to the front, y to the left, z up; azimuth positive to the
// left (counter-clockwise seen from above), elevation positive up. The spherical harmonics follow
// AmbiX: no Condon-Shortley phase, W = 1 for SN3D.
#pragma once

#include <array>
#include <string>
#include <vector>

namespace mateo::ambi
{

constexpr int kMaxOrder = 3;
constexpr int kMaxChannels = (kMaxOrder + 1) * (kMaxOrder + 1);

constexpr int channelsFor (int order) noexcept { return (order + 1) * (order + 1); }
constexpr int orderOf (int acn) noexcept { return acn < 1 ? 0 : (acn < 4 ? 1 : (acn < 9 ? 2 : 3)); }
constexpr int degreeOf (int acn) noexcept { return acn - orderOf (acn) * orderOf (acn) - orderOf (acn); }   // m
int orderForChannels (int channels) noexcept;          // 4 -> 1, 9 -> 2, 16 -> 3, otherwise -1

enum class Norm { SN3D = 0, N3D = 1, FuMa = 2 };       // FuMa: also its channel order (W X Y Z R S T U V K L M N O P Q)

struct Vec3 { double x = 1.0, y = 0.0, z = 0.0; };
Vec3 direction (double azDeg, double elDeg) noexcept;
void angles (const Vec3& v, double& azDeg, double& elDeg) noexcept;

// real spherical harmonics in ACN order (channelsFor (order) values) for one direction
void sh (int order, const Vec3& d, Norm n, double* out) noexcept;
inline void sh (int order, double azDeg, double elDeg, Norm n, double* out) noexcept { sh (order, direction (azDeg, elDeg), n, out); }

// gain that turns SN3D into the given normalisation, for an ACN channel (FuMa: weight of the MaxN scheme)
double normGain (int acn, Norm n) noexcept;
// FuMa channel position of an ACN channel and back (orders 0..3)
int fumaIndexOfAcn (int acn) noexcept;
int acnOfFumaIndex (int fuma) noexcept;
// a block of channels in any normalisation / order -> ACN SN3D, in place (channels: channelsFor (order))
void toSn3dAcn (double* const* ch, int order, Norm from, int n) noexcept;

// max-rE weights per order (Zotter & Frank): g_n = P_n (cos (137.9 deg / (N + 1.51)))
std::array<double, kMaxOrder + 1> maxReWeights (int order) noexcept;
double legendre (int n, double x) noexcept;

// a rotation of the scene: yaw (turn to the left), pitch (front up), roll (left side up), degrees
struct Rotation { double yaw = 0.0, pitch = 0.0, roll = 0.0; bool identity() const noexcept { return yaw == 0.0 && pitch == 0.0 && roll == 0.0; } };
std::array<std::array<double, 3>, 3> rotationMatrix (const Rotation& r) noexcept;
Vec3 rotate (const std::array<std::array<double, 3>, 3>& m, const Vec3& v) noexcept;

// the 16 x 16 matrix (block diagonal per order) that rotates ACN SN3D coefficients: a' = M a puts a
// source from d at R d. Exact: every order is fitted on 32 directions of a fixed point set.
class ShRotator
{
public:
    ShRotator();
    void compute (const Rotation& r, int order, double* matrix16x16) const noexcept;   // row-major, no allocation

private:
    static constexpr int kPoints = 32;
    std::array<Vec3, kPoints> pts {};
    // per order n: pinv of the (2n+1) x kPoints matrix of the harmonics of order n at the points
    std::array<std::vector<double>, kMaxOrder + 1> pinv;
};

// points on the sphere (spherical Fibonacci lattice, nearly uniform)
std::vector<Vec3> fibonacciSphere (int count);
// the same lattice made exactly left / right symmetric (every point with y != 0 has its mirror y -> -y);
// about count points. Decoders built on it treat L and P alike.
std::vector<Vec3> symmetricSphere (int count);

// small dense linear algebra (row-major)
bool invert (std::vector<double>& a, int n);                                       // in place, Gauss-Jordan with pivoting
std::vector<double> pseudoInverse (const std::vector<double>& a, int rows, int cols);   // cols <= rows: (A^T A)^-1 A^T

} // namespace mateo::ambi
