// Mateo Engineering Studio Pro - Etap 5: photo-real rendering of hardware parts
#include <algorithm>   // GCC 15: no longer included indirectly
#include "Render3D.h"

#include <cmath>
#include <functional>
#include <map>
#include <mutex>
#include <tuple>

namespace mateo::gui::render
{

using namespace juce;

namespace
{
    struct V3 { float x, y, z; };
    inline V3 nrm (V3 v) { const float l = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z); return { v.x / l, v.y / l, v.z / l }; }
    inline float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline float sstep (float a, float b, float x) { float t = jlimit (0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
    inline float lin (float c) { return std::pow (c, 2.2f); }
    struct RGB { float r, g, b; };
    inline RGB toLin (Colour c) { return { lin (c.getFloatRed()), lin (c.getFloatGreen()), lin (c.getFloatBlue()) }; }

    enum Region { kTop = 0, kChamfer, kSide, kFoot, kSkirt, kPaint, kGlass, kRing, kCap, kEmissive, kInsert, kRim };

    struct HS { float h; int region; };

    // pointer stripe test in the knob's own frame (thl = angle from the pointer direction)
    inline bool stripe (float r, float thl, float r0, float r1, float halfWidth)
    {
        const float along = r * std::cos (thl), across = r * std::sin (thl);
        return along > 0.0f && std::abs (across) < halfWidth && r > r0 && r < r1;
    }

    HS heightAt (KnobStyle st, float r, float thl)
    {
        switch (st)
        {
            case KnobStyle::Machined:
            case KnobStyle::Anodized:
            {
                const bool anod = st == KnobStyle::Anodized;
                if (r < 0.60f)
                {
                    float h = 0.40f - 0.03f * (r / 0.60f) * (r / 0.60f);
                    if (anod && r < 0.30f) return { h + 0.004f, kCap };
                    if (stripe (r, thl, anod ? 0.33f : 0.16f, 0.57f, 0.024f)) return { h - 0.010f, kPaint };
                    return { h, kTop };
                }
                if (r < 0.66f) return { 0.37f - (r - 0.60f) / 0.06f * 0.06f, kChamfer };
                if (r < 0.90f)
                {
                    const float knurl = 0.010f * std::cos (44.0f * thl);
                    return { 0.31f - (r - 0.66f) / 0.24f * 0.26f + knurl * sstep (0.66f, 0.70f, r) * (1.0f - sstep (0.86f, 0.90f, r)), kSide };
                }
                const float u = (r - 0.90f) / 0.10f;
                return { 0.05f * (1.0f - u * u), kFoot };
            }
            case KnobStyle::Bakelite:
            {
                const float flute = -0.022f * (0.5f + 0.5f * std::cos (12.0f * thl));
                if (r < 0.37f) return { 0.50f, kInsert };
                if (r < 0.41f) { const float u = (r - 0.39f) / 0.02f; return { 0.505f - 0.012f * u * u, kRim }; }
                if (r < 0.56f) { const float u = (r - 0.41f) / 0.15f; return { 0.49f - 0.12f * u * u + flute * sstep (0.43f, 0.50f, r), kTop }; }
                if (r < 0.64f) return { 0.37f - (r - 0.56f) / 0.08f * 0.23f + flute, kSide };
                const float skirt = 0.15f - (r - 0.64f) / 0.31f * 0.12f;
                if (stripe (r, thl, 0.67f, 0.94f, 0.020f)) return { skirt + 0.002f, kPaint };
                if (r < 0.95f) return { skirt, kSkirt };
                const float u = (r - 0.95f) / 0.05f;
                return { 0.03f * (1.0f - u * u), kSkirt };
            }
            case KnobStyle::BlackGlass:
            {
                if (r < 0.80f)
                {
                    const float u = r / 0.80f;
                    const float h = 0.16f + 0.20f * std::sqrt (std::max (0.0f, 1.0f - u * u));
                    if (stripe (r, thl, 0.26f, 0.74f, 0.026f)) return { h + 0.002f, kEmissive };
                    return { h, kGlass };
                }
                if (r < 0.92f) { const float u = (r - 0.86f) / 0.06f; return { 0.16f - 0.03f * u * u, kRing }; }
                const float u = (r - 0.92f) / 0.08f;
                return { 0.13f * (1.0f - u * u), kRing };
            }
        }
        return { 0.0f, kTop };
    }

    const V3 kLight = nrm ({ -0.45f, -0.65f, 0.62f });
    const V3 kBox1 = nrm ({ -0.42f, -0.72f, 0.55f });
    const V3 kBox2 = nrm ({ 0.72f, -0.25f, 0.62f });

    inline float env (V3 R, float rough)
    {
        const float sky = 0.05f + 0.32f * sstep (-0.4f, 1.0f, -R.y) * sstep (-0.2f, 0.6f, R.z);
        const float b1 = sstep (0.935f - 0.25f * rough, 0.985f - 0.06f * rough, dot (R, kBox1)) * (3.2f - 1.5f * rough);
        const float b2 = sstep (0.92f - 0.25f * rough, 0.975f - 0.06f * rough, dot (R, kBox2)) * (1.0f - 0.4f * rough);
        const float floorDark = R.y > 0.2f ? -0.04f : 0.0f;
        return std::max (0.0f, sky + b1 + b2 + floorDark);
    }

    struct KnobCacheKey
    {
        int style, px; uint32 body, cap, acc; int angleQ;
        bool operator< (const KnobCacheKey& o) const
        {
            return std::tie (style, px, body, cap, acc, angleQ) < std::tie (o.style, o.px, o.body, o.cap, o.acc, o.angleQ);
        }
    };
}

KnobLook knobLookFor (const Theme& t, Colour accent)
{
    KnobLook k;
    k.accent = accent;
    if (t.neon) { k.style = KnobStyle::BlackGlass; k.body = Colour (0xff0c0b12); k.cap = Colour (0xffc9ccd2); }
    else if (t.name == "Modern") { k.style = KnobStyle::Machined; k.body = Colour (0xffc4c7cb); k.cap = Colour (0xffd4d7db); }
    else if (t.name == "Dark") { k.style = KnobStyle::Anodized; k.body = Colour (0xff1a1b1e); k.cap = accent; }
    else { k.style = KnobStyle::Bakelite; k.body = t.knobBody; k.cap = Colour (0xffd2d4d6); }
    return k;
}

Image renderKnob (const KnobLook& look, int px, float angle)
{
    px = jlimit (8, 1024, px);
    const int angleQ = static_cast<int> (std::lround (angle * 720.0f / MathConstants<float>::twoPi));
    static std::map<KnobCacheKey, Image> cache;
    static std::mutex cacheLock;
    const KnobCacheKey key { static_cast<int> (look.style), px, look.body.getARGB(), look.cap.getARGB(), look.accent.getARGB(), angleQ };
    {
        std::lock_guard<std::mutex> lk (cacheLock);
        auto it = cache.find (key);
        if (it != cache.end()) return it->second;
    }
    const float ang = angleQ * MathConstants<float>::twoPi / 720.0f;

    Image img (Image::ARGB, px, px, true);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    const float half = px * 0.5f;
    const float rk = half * 0.80f;                 // knob radius in pixels
    const float dR = 0.5f / rk;
    const RGB body = toLin (look.body), cap = toLin (look.cap), acc = toLin (look.accent);
    const RGB white = toLin (Colour (0xfff2efe6));
    const KnobStyle st = look.style;

    for (int py = 0; py < px; ++py)
        for (int pxl = 0; pxl < px; ++pxl)
        {
            float ar = 0, ag = 0, ab = 0, aa = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx)
                {
                    const float x = ((pxl + 0.25f + 0.5f * sx) - half) / rk;
                    const float y = ((py + 0.25f + 0.5f * sy) - half) / rk;
                    const float r = std::sqrt (x * x + y * y);
                    if (r > 1.0f)
                    {
                        // soft contact + cast shadow (light from the upper left)
                        const float dx = x - 0.07f, dy = y - 0.11f;
                        const float d = std::sqrt (dx * dx + dy * dy);
                        const float sh = 0.62f * (1.0f - sstep (0.80f, 1.28f, d)) + 0.25f * (1.0f - sstep (1.0f, 1.06f, r));
                        aa += sh;
                        continue;
                    }
                    const float th = std::atan2 (x, -y);
                    const float thl = th - ang;
                    const HS h0 = heightAt (st, r, thl);
                    const float rr = std::max (r, 0.04f);
                    const float hr = (heightAt (st, std::min (r + dR, 0.9999f), thl).h - h0.h) / dR;
                    const float dth = dR / rr;
                    const float ht = (heightAt (st, r, thl + dth).h - h0.h) / dth / rr;
                    const float ux = x / rr, uy = y / rr;          // radial
                    const float tx = -uy, ty = ux;                  // tangential (clockwise)
                    const float gx = hr * ux + ht * tx, gy = hr * uy + ht * ty;
                    const V3 n = nrm ({ -gx, -gy, 1.0f });
                    const V3 R { 2.0f * n.z * n.x, 2.0f * n.z * n.y, 2.0f * n.z * n.z - 1.0f };
                    const float ndl = std::max (0.0f, dot (n, kLight));
                    const float diff = 0.16f + 0.78f * ndl;
                    const float fres = std::pow (1.0f - std::max (0.0f, n.z), 5.0f);

                    RGB c { 0, 0, 0 };
                    auto metal = [&] (RGB alb, float rough, bool spun, float bright)
                    {
                        const float e = env (R, rough);
                        float k = 0.28f * diff + 0.80f * e;
                        if (spun)
                        {
                            // spun (circular brushed) aluminium: anisotropic highlight across the radius
                            const V3 T { tx, ty, 0.0f };
                            const V3 H = nrm ({ kLight.x, kLight.y, kLight.z + 1.0f });
                            const float th2 = dot (T, H);
                            const float sinTH = std::sqrt (std::max (0.0f, 1.0f - th2 * th2));
                            k += 0.55f * std::pow (sinTH, 90.0f) + 0.035f * std::sin (r * 900.0f + std::sin (thl * 3.0f));
                        }
                        k *= bright;
                        c = { alb.r * k, alb.g * k, alb.b * k };
                    };
                    auto dielectric = [&] (RGB alb, float rough, float f0)
                    {
                        const float e = env (R, rough) * (f0 + (1.0f - f0) * fres) * 1.9f;
                        c = { alb.r * diff + e, alb.g * diff + e, alb.b * diff + e };
                    };
                    switch (h0.region)
                    {
                        case kTop:
                            if (st == KnobStyle::Bakelite) dielectric (body, 0.15f, 0.05f);
                            else if (st == KnobStyle::Anodized) metal (body, 0.55f, true, 1.6f);
                            else metal (cap, 0.25f, true, 1.0f);
                            break;
                        case kChamfer: metal (st == KnobStyle::Anodized ? toLin (Colour (0xff9aa0a8)) : cap, 0.15f, false, 1.15f); break;
                        case kSide:
                            if (st == KnobStyle::Bakelite) dielectric (body, 0.2f, 0.05f);
                            else metal (body, 0.45f, false, st == KnobStyle::Anodized ? 1.5f : 0.95f);
                            break;
                        case kFoot: metal (body, 0.5f, false, st == KnobStyle::Anodized ? 1.3f : 0.8f); break;
                        case kSkirt: dielectric (body, 0.12f, 0.05f); break;
                        case kPaint:
                            c = { white.r * diff * 0.95f, white.g * diff * 0.95f, white.b * diff * 0.95f };
                            if (st == KnobStyle::Machined) { c.r = c.r * 0.25f + acc.r * diff * 0.9f; c.g = c.g * 0.25f + acc.g * diff * 0.9f; c.b = c.b * 0.25f + acc.b * diff * 0.9f; }
                            break;
                        case kGlass: dielectric (body, 0.05f, 0.06f); break;
                        case kRing: metal (cap, 0.12f, false, 1.1f); break;
                        case kCap: metal (cap, 0.35f, true, 1.0f); break;
                        case kInsert: metal (cap, 0.25f, true, 1.0f); break;
                        case kRim: dielectric (body, 0.1f, 0.06f); break;
                        case kEmissive:
                            c = { acc.r * 1.3f + 0.25f, acc.g * 1.3f + 0.25f, acc.b * 1.3f + 0.25f };
                            break;
                        default: break;
                    }
                    if (st == KnobStyle::BlackGlass && h0.region == kGlass)
                    {
                        // light of the pointer spilling into the glass
                        const float along = r * std::cos (thl), across = r * std::sin (thl);
                        if (along > 0.1f)
                        {
                            const float gl = std::exp (-across * across / 0.004f) * 0.55f;
                            c.r += acc.r * gl; c.g += acc.g * gl; c.b += acc.b * gl;
                        }
                    }
                    // ambient occlusion where the body meets the skirt / foot
                    if (st == KnobStyle::Bakelite) { const float ao = 1.0f - 0.35f * std::exp (-std::pow ((r - 0.645f) / 0.03f, 2.0f)); c.r *= ao; c.g *= ao; c.b *= ao; }
                    ar += std::pow (jlimit (0.0f, 1.0f, c.r), 1.0f / 2.2f);
                    ag += std::pow (jlimit (0.0f, 1.0f, c.g), 1.0f / 2.2f);
                    ab += std::pow (jlimit (0.0f, 1.0f, c.b), 1.0f / 2.2f);
                    aa += 1.0f;
                }
            // premultiplied average of the four samples
            const float a = aa * 0.25f;
            auto* p = reinterpret_cast<PixelARGB*> (bd.getPixelPointer (pxl, py));
            p->setARGB (static_cast<uint8> (jlimit (0.0f, 255.0f, a * 255.0f)),
                        static_cast<uint8> (jlimit (0.0f, 255.0f, ar * 0.25f * 255.0f)),
                        static_cast<uint8> (jlimit (0.0f, 255.0f, ag * 0.25f * 255.0f)),
                        static_cast<uint8> (jlimit (0.0f, 255.0f, ab * 0.25f * 255.0f)));
        }

    std::lock_guard<std::mutex> lk (cacheLock);
    if (cache.size() > 1500) cache.clear();
    cache[key] = img;
    return img;
}

//==============================================================================
namespace
{
    struct TexKey
    {
        int kind, w, h; uint32 a, b; int seed;
        bool operator< (const TexKey& o) const { return std::tie (kind, w, h, a, b, seed) < std::tie (o.kind, o.w, o.h, o.a, o.b, o.seed); }
    };
    std::map<TexKey, Image>& texCache() { static std::map<TexKey, Image> c; return c; }

    inline float hash2 (int x, int y, int seed)
    {
        uint32 h = static_cast<uint32> (x) * 374761393u + static_cast<uint32> (y) * 668265263u + static_cast<uint32> (seed) * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float> ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
    }
    inline float vnoise (float x, float y, int seed)
    {
        const int xi = static_cast<int> (std::floor (x)), yi = static_cast<int> (std::floor (y));
        float fx = x - xi, fy = y - yi;
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
        const float a = hash2 (xi, yi, seed), b = hash2 (xi + 1, yi, seed), c = hash2 (xi, yi + 1, seed), d = hash2 (xi + 1, yi + 1, seed);
        return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
    }
    inline float fbm (float x, float y, int seed)
    {
        float s = 0, a = 0.5f;
        for (int o = 0; o < 4; ++o) { s += a * vnoise (x, y, seed + o * 17); x *= 2.03f; y *= 2.03f; a *= 0.5f; }
        return s;
    }
    inline uint8 c8 (float v) { return static_cast<uint8> (jlimit (0.0f, 255.0f, v)); }

    Image cached (int kind, int w, int h, Colour a, Colour b, int seed, const std::function<void (Image::BitmapData&)>& fill)
    {
        w = jmax (1, w); h = jmax (1, h);
        const TexKey k { kind, w, h, a.getARGB(), b.getARGB(), seed };
        auto& c = texCache();
        auto it = c.find (k);
        if (it != c.end()) return it->second;
        Image img (Image::RGB, w, h, false);
        {
            Image::BitmapData bd (img, Image::BitmapData::writeOnly);
            fill (bd);
        }
        if (c.size() > 64) c.clear();
        c[k] = img;
        return img;
    }
}

Image brushedMetal (int w, int h, Colour base, int seed, bool vertical)
{
    return cached (vertical ? 1 : 0, w, h, base, {}, seed, [&] (Image::BitmapData& bd)
    {
        Random rnd (seed);
        const int len = vertical ? h : w, lines = vertical ? w : h;
        std::vector<float> row (static_cast<size_t> (len));
        float rowOff = 0.0f;
        for (int l = 0; l < lines; ++l)
        {
            rowOff = rowOff * 0.6f + (rnd.nextFloat() - 0.5f) * 0.05f;
            float walk = 0.0f;
            for (int i = 0; i < len; ++i)
            {
                walk = walk * 0.992f + (rnd.nextFloat() - 0.5f) * 0.012f;
                row[static_cast<size_t> (i)] = 1.0f + rowOff + walk + (rnd.nextFloat() - 0.5f) * 0.03f;
            }
            for (int i = 0; i < len; ++i)
            {
                const int x = vertical ? l : i, y = vertical ? i : l;
                const float k = row[static_cast<size_t> (i)];
                bd.setPixelColour (x, y, Colour (c8 (base.getRed() * k), c8 (base.getGreen() * k), c8 (base.getBlue() * k)));
            }
        }
    });
}

Image paintedSteel (int w, int h, Colour base, int seed)
{
    return cached (2, w, h, base, {}, seed, [&] (Image::BitmapData& bd)
    {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float k = 1.0f + (hash2 (x, y, seed) - 0.5f) * 0.035f + (vnoise (x * 0.08f, y * 0.08f, seed) - 0.5f) * 0.03f
                              + (vnoise (x * 0.007f, y * 0.007f, seed + 5) - 0.5f) * 0.04f;
                bd.setPixelColour (x, y, Colour (c8 (base.getRed() * k), c8 (base.getGreen() * k), c8 (base.getBlue() * k)));
            }
    });
}

Image walnut (int w, int h, Colour light, Colour dark, int seed)
{
    return cached (3, w, h, light, dark, seed, [&] (Image::BitmapData& bd)
    {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float warp = fbm (x * 0.01f, y * 0.0016f, seed) * 9.0f;
                const float t = x * 0.09f + warp;
                float v = 0.5f + 0.5f * std::sin (t * 2.0f);
                v = std::pow (v, 2.2f);
                const float fine = fbm (x * 0.35f, y * 0.012f, seed + 3);
                float k = jlimit (0.0f, 1.0f, 0.55f * v + 0.45f * fine);
                if (hash2 (x, y / 7, seed + 9) > 0.985f) k *= 0.55f;   // pores
                const float r = dark.getRed() + (light.getRed() - dark.getRed()) * k;
                const float g = dark.getGreen() + (light.getGreen() - dark.getGreen()) * k;
                const float b = dark.getBlue() + (light.getBlue() - dark.getBlue()) * k;
                bd.setPixelColour (x, y, Colour (c8 (r), c8 (g), c8 (b)));
            }
    });
}

Image meterPaper (int w, int h, Colour base, int seed)
{
    return cached (4, w, h, base, {}, seed, [&] (Image::BitmapData& bd)
    {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float k = 1.0f + (hash2 (x, y, seed) - 0.5f) * 0.03f + (vnoise (x * 0.25f, y * 0.05f, seed) - 0.5f) * 0.025f;
                bd.setPixelColour (x, y, Colour (c8 (base.getRed() * k), c8 (base.getGreen() * k), c8 (base.getBlue() * k)));
            }
    });
}

//==============================================================================
static void softShadow (Graphics& g, Rectangle<float> r, float radius, float size, float alpha)
{
    for (int i = 0; i < 6; ++i)
    {
        const float e = size * (i + 1) / 6.0f;
        g.setColour (Colours::black.withAlpha (alpha * (1.0f - i / 6.0f) * 0.35f));
        g.drawRoundedRectangle (r.translated (0.0f, size * 0.35f).expanded (e * 0.5f), radius + e * 0.5f, 1.6f);
    }
}

void drawScrew (Graphics& g, Point<float> c, float rad, float slot, bool phillips)
{
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (Rectangle<float> (rad * 2.4f, rad * 2.4f).withCentre (c.translated (0.4f, 0.9f)));
    ColourGradient head (Colour (0xffeef0f2), c.x - rad * 0.6f, c.y - rad * 0.7f, Colour (0xff5d6168), c.x + rad * 0.7f, c.y + rad, true);
    g.setGradientFill (head);
    g.fillEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c));
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c), 0.8f);
    auto slotLine = [&] (float a)
    {
        const Point<float> d (std::cos (a) * rad * 0.72f, std::sin (a) * rad * 0.72f);
        g.setColour (Colours::black.withAlpha (0.75f));
        g.drawLine ({ c - d, c + d }, rad * 0.32f);
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawLine ({ c - d + Point<float> (0.0f, rad * 0.2f), c + d + Point<float> (0.0f, rad * 0.2f) }, rad * 0.1f);
    };
    slotLine (slot);
    if (phillips) slotLine (slot + MathConstants<float>::halfPi);
    g.setColour (Colours::white.withAlpha (0.5f));
    g.fillEllipse (Rectangle<float> (rad * 0.5f, rad * 0.35f).withCentre (c.translated (-rad * 0.35f, -rad * 0.5f)));
}

void drawFaceplate (Graphics& g, Rectangle<float> r, const Theme& t, int seed, bool screws, float radius, bool metalOverride)
{
    softShadow (g, r, radius, 9.0f, 0.9f);
    Path p;
    p.addRoundedRectangle (r, radius);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (p);
        const int w = jmax (1, static_cast<int> (r.getWidth())), h = jmax (1, static_cast<int> (r.getHeight()));
        const bool brushed = metalOverride || t.name == "Modern" || t.name == "Dark";
        Image tex = brushed ? brushedMetal (w, h, t.faceplate, seed) : paintedSteel (w, h, t.faceplate, seed);
        g.setOpacity (1.0f);
        g.drawImageAt (tex, static_cast<int> (r.getX()), static_cast<int> (r.getY()));
        // broad light fall-off (lit from the top left)
        ColourGradient light (Colours::white.withAlpha (t.neon ? 0.05f : 0.10f), r.getX(), r.getY(), Colours::black.withAlpha (0.16f), r.getRight(), r.getBottom(), false);
        g.setGradientFill (light);
        g.fillRect (r);
    }
    // bevel
    g.setColour (Colours::white.withAlpha (t.neon ? 0.10f : 0.38f));
    g.drawLine (r.getX() + radius, r.getY() + 0.8f, r.getRight() - radius, r.getY() + 0.8f, 1.2f);
    g.drawLine (r.getX() + 0.8f, r.getY() + radius, r.getX() + 0.8f, r.getBottom() - radius, 1.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawLine (r.getX() + radius, r.getBottom() - 0.8f, r.getRight() - radius, r.getBottom() - 0.8f, 1.2f);
    g.drawLine (r.getRight() - 0.8f, r.getY() + radius, r.getRight() - 0.8f, r.getBottom() - radius, 1.0f);
    g.setColour (Colours::black.withAlpha (0.65f));
    g.drawRoundedRectangle (r, radius, 1.0f);
    if (t.neon)
    {
        g.setColour (t.accent.withAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (1.5f), radius, 1.0f);
    }
    if (screws && r.getWidth() > 60.0f && r.getHeight() > 40.0f)
    {
        Random rnd (seed);
        const float in = 8.0f, sr = 3.6f;
        for (auto c : { r.getTopLeft() + Point<float> (in, in), r.getTopRight() + Point<float> (-in, in),
                        r.getBottomLeft() + Point<float> (in, -in), r.getBottomRight() + Point<float> (-in, -in) })
            drawScrew (g, c, sr, rnd.nextFloat() * MathConstants<float>::pi);
    }
}

void drawRecess (Graphics& g, Rectangle<float> r, float radius, float depth)
{
    Path p;
    p.addRoundedRectangle (r, radius);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (r.expanded (0.8f), radius + 0.8f, 1.2f);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (p);
    for (int i = 0; i < 7; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.22f * (1.0f - i / 7.0f)));
        g.drawRoundedRectangle (r.translated (0.0f, depth * 0.45f).expanded (1.5f + i * depth * 0.12f), radius + i, depth * 0.25f + 1.0f);
    }
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawLine (r.getX() + radius, r.getBottom() - 0.7f, r.getRight() - radius, r.getBottom() - 0.7f, 1.0f);
}

void drawBezel (Graphics& g, Rectangle<float> r, float radius, float width, Colour metal)
{
    softShadow (g, r, radius, 8.0f, 1.0f);
    ColourGradient grad (metal.brighter (0.6f), r.getX(), r.getY(), metal.darker (0.8f), r.getRight(), r.getBottom(), false);
    grad.addColour (0.5, metal);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, radius);
    g.setColour (Colours::white.withAlpha (0.45f));
    g.drawRoundedRectangle (r.reduced (0.6f), radius, 0.9f);
    auto inner = r.reduced (width);
    ColourGradient lip (metal.darker (0.9f), inner.getX(), inner.getY(), metal.brighter (0.4f), inner.getX(), inner.getBottom(), false);
    g.setGradientFill (lip);
    g.drawRoundedRectangle (inner.expanded (1.0f), jmax (1.0f, radius - width * 0.5f), 2.0f);
}

void drawGlass (Graphics& g, Rectangle<float> r, float radius, float strength)
{
    Path p;
    p.addRoundedRectangle (r, radius);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (p);
    // main diagonal sheen
    Path sheen;
    sheen.startNewSubPath (r.getX(), r.getY());
    sheen.lineTo (r.getX() + r.getWidth() * 0.78f, r.getY());
    sheen.quadraticTo (r.getX() + r.getWidth() * 0.45f, r.getY() + r.getHeight() * 0.30f, r.getX(), r.getY() + r.getHeight() * 0.52f);
    sheen.closeSubPath();
    ColourGradient sg (Colours::white.withAlpha (0.20f * strength), r.getX(), r.getY(), Colours::white.withAlpha (0.02f * strength), r.getX() + r.getWidth() * 0.4f, r.getY() + r.getHeight() * 0.4f, false);
    g.setGradientFill (sg);
    g.fillPath (sheen);
    // thin highlight along the top edge, darker edge at the bottom (glass thickness)
    g.setColour (Colours::white.withAlpha (0.28f * strength));
    g.drawLine (r.getX() + radius, r.getY() + 1.2f, r.getRight() - radius, r.getY() + 1.2f, 1.0f);
    ColourGradient bottom (Colours::transparentBlack, r.getX(), r.getBottom() - r.getHeight() * 0.18f, Colours::black.withAlpha (0.25f * strength), r.getX(), r.getBottom(), false);
    g.setGradientFill (bottom);
    g.fillRect (r.withTop (r.getBottom() - r.getHeight() * 0.18f));
}

void drawLed (Graphics& g, Point<float> c, float rad, Colour col, float level)
{
    level = jlimit (0.0f, 1.0f, level);
    if (level > 0.02f)
    {
        ColourGradient bloom (col.withAlpha (0.55f * level), c.x, c.y, col.withAlpha (0.0f), c.x + rad * 3.6f, c.y, true);
        g.setGradientFill (bloom);
        g.fillEllipse (Rectangle<float> (rad * 7.2f, rad * 7.2f).withCentre (c));
    }
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillEllipse (Rectangle<float> (rad * 2.5f, rad * 2.5f).withCentre (c));
    const Colour off = col.darker (0.9f).withMultipliedSaturation (0.6f).withMultipliedBrightness (0.45f);
    const Colour on = col.brighter (0.25f);
    const Colour body = off.interpolatedWith (on, level);
    ColourGradient lens (body.brighter (0.5f + level), c.x - rad * 0.2f, c.y - rad * 0.25f, body.darker (0.5f), c.x + rad, c.y + rad, true);
    g.setGradientFill (lens);
    g.fillEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c));
    if (level > 0.3f)
    {
        g.setColour (Colours::white.withAlpha (0.55f * level));
        g.fillEllipse (Rectangle<float> (rad * 0.9f, rad * 0.9f).withCentre (c));
    }
    g.setColour (Colours::white.withAlpha (0.65f));
    g.fillEllipse (Rectangle<float> (rad * 0.6f, rad * 0.42f).withCentre (c.translated (-rad * 0.35f, -rad * 0.45f)));
}

void drawEngraved (Graphics& g, const String& text, Rectangle<float> r, Font f, Colour ink, bool darkPlate, Justification j)
{
    g.setFont (f);
    if (darkPlate)
    {
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawText (text, r.translated (0.0f, -0.8f), j, false);
        g.setColour (Colours::white.withAlpha (0.12f));
        g.drawText (text, r.translated (0.0f, 0.9f), j, false);
    }
    else
    {
        g.setColour (Colours::white.withAlpha (0.45f));
        g.drawText (text, r.translated (0.0f, 0.9f), j, false);
    }
    g.setColour (ink);
    g.drawText (text, r, j, false);
}

void drawGlowText (Graphics& g, const String& text, Rectangle<float> r, Font f, Colour c, Justification j, float glow)
{
    g.setFont (f);
    if (glow > 0.0f)
    {
        g.setColour (c.withAlpha (0.13f * glow));
        for (int k = 0; k < 8; ++k)
        {
            const float a = k * MathConstants<float>::twoPi / 8.0f;
            g.drawText (text, r.translated (std::cos (a) * 1.6f, std::sin (a) * 1.6f), j, false);
        }
    }
    g.setColour (c.brighter (0.25f));
    g.drawText (text, r, j, false);
}

Rectangle<float> drawDisplayWindow (Graphics& g, Rectangle<float> r, const Theme& t, Colour tint)
{
    const Colour metal = t.neon ? Colour (0xff23203a) : (t.name == "Modern" ? Colour (0xff8a9096) : Colour (0xff3a3b3f));
    drawBezel (g, r, 7.0f, 5.0f, metal);
    auto inner = r.reduced (5.0f);
    ColourGradient glass (t.screen.interpolatedWith (tint, 0.10f).brighter (0.10f), inner.getCentreX(), inner.getY() + inner.getHeight() * 0.35f,
                          t.screen.darker (0.6f), inner.getX(), inner.getBottom() + inner.getHeight() * 0.4f, true);
    g.setGradientFill (glass);
    g.fillRoundedRectangle (inner, 4.0f);
    drawRecess (g, inner, 4.0f, 5.0f);
    return inner;
}

void finishDisplayWindow (Graphics& g, Rectangle<float> inner)
{
    drawGlass (g, inner, 4.0f, 0.8f);
}

} // namespace mateo::gui::render
