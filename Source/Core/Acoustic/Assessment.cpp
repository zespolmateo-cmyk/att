// Mateo Infinity Pro - room assessment (EBU Tech 3276, ITU-R BS.1116-3)
#include "Assessment.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mateo::acoustic
{

namespace
{
    std::string num (double v, int d)
    {
        char buf[48];
        std::snprintf (buf, sizeof (buf), "%.*f", d, v);
        std::string s (buf);
        std::replace (s.begin(), s.end(), '.', ',');
        if (s == "-0" || s == "-0,0" || s == "-0,00") s = s.substr (1);
        return s;
    }
    std::string signedNum (double v, int d) { return (v > 0.0 ? "+" : "") + num (v, d); }
    std::string hzText (double hz) { return hz >= 1000.0 ? num (hz / 1000.0, hz >= 10000.0 ? 0 : 1) + " kHz" : num (hz, 0) + " Hz"; }
    double lerpLog (double f, double f0, double f1, double v0, double v1)
    {
        const double t = std::clamp (std::log (f / f0) / std::log (f1 / f0), 0.0, 1.0);
        return v0 + t * (v1 - v0);
    }
    bool nearInteger (double r) { return std::abs (r - std::round (r)) <= 0.05 * r; }
}

double orrUpperDb (double) { return 3.0; }
double orrLowerEbuDb (double hz) { return hz <= 2000.0 ? -3.0 : -3.0 - 1.0 * std::log2 (hz / 2000.0); }
double orrLowerItuDb (double hz) { return hz <= 2000.0 ? -3.0 : -3.0 - 1.5 * std::log2 (hz / 2000.0); }

double rtUpperS (double hz)
{
    if (hz <= 63.0) return 0.3;
    if (hz < 200.0) return lerpLog (hz, 63.0, 200.0, 0.3, 0.05);
    if (hz <= 4000.0) return 0.05;
    return lerpLog (hz, 4000.0, 8000.0, 0.05, 0.1);
}

double rtLowerS (double hz)
{
    if (hz <= 63.0) return -0.1;
    if (hz < 100.0) return lerpLog (hz, 63.0, 100.0, -0.1, -0.05);
    if (hz <= 4000.0) return -0.05;
    return lerpLog (hz, 4000.0, 8000.0, -0.05, -0.1);
}

OperationalResponse operationalResponse (const std::vector<double>& hz, const std::vector<double>& db)
{
    OperationalResponse r;
    if (hz.empty()) return r;
    for (double c : bandCentres (48.0, 16500.0, 3))
        if (c * std::pow (2.0, 1.0 / 6.0) <= hz.back() * 1.02 && c / std::pow (2.0, 1.0 / 6.0) >= hz.front() * 0.98) r.centres.push_back (c);
    r.levels = bandLevels (hz, db, r.centres, 3);
    double s = 0.0;
    int n = 0;
    for (size_t i = 0; i < r.centres.size(); ++i)
        if (r.centres[i] >= 195.0 && r.centres[i] <= 4100.0) { s += r.levels[i]; ++n; }
    r.lm = n > 0 ? s / n : 0.0;
    for (double l : r.levels) r.relative.push_back (l - r.lm);
    return r;
}

RoomAssessment assessRoom (const AssessmentInput& in)
{
    RoomAssessment out;
    auto add = [&out] (Criterion c) { out.items.push_back (std::move (c)); };
    std::vector<const AssessedSpeaker*> mains;
    for (const auto& s : in.speakers) if (! s.isSub && ! s.hz.empty()) mains.push_back (&s);

    // 1. operational room response of each main speaker ----------------------------------------
    std::vector<OperationalResponse> orr;
    for (const auto* s : mains)
    {
        orr.push_back (operationalResponse (s->hz, s->db));
        const auto& o = orr.back();
        for (int std_ = 0; std_ < 2; ++std_)
        {
            int inside = 0, total = 0;
            double worst = 0.0, worstHz = 0.0;
            for (size_t i = 0; i < o.centres.size(); ++i)
            {
                const double f = o.centres[i], v = o.relative[i];
                const double lo = std_ == 0 ? orrLowerEbuDb (f) : orrLowerItuDb (f), hi = orrUpperDb (f);
                ++total;
                const double ex = v > hi ? v - hi : (v < lo ? v - lo : 0.0);
                if (ex == 0.0) ++inside;
                if (std::abs (ex) > std::abs (worst)) { worst = ex; worstHz = f; }
            }
            Criterion c;
            c.group = "CHARAKTERYSTYKA W PUNKCIE ODSŁUCHU";
            c.name = "Głośnik " + s->name + ": tolerancja charakterystyki";
            c.standard = std_ == 0 ? "EBU Tech 3276" : "ITU-R BS.1116-3";
            c.required = std_ == 0 ? "±3 dB 50 Hz-2 kHz, potem dół -1 dB/okt." : "±3 dB 50 Hz-2 kHz, potem dół -1,5 dB/okt.";
            if (total == 0) { c.verdict = Verdict::Missing; c.measured = "brak pasm w zakresie pomiaru"; add (c); continue; }
            const double pct = 100.0 * inside / total;
            c.measured = num (pct, 0) + "% pasm 1/3 okt. w tolerancji";
            if (worstHz > 0.0) c.measured += ", najdalej " + signedNum (worst, 1) + " dB poza przy " + hzText (worstHz);
            c.verdict = inside == total ? Verdict::Pass : (pct >= 80.0 ? Verdict::Warn : Verdict::Fail);
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : (worstHz < 300.0 ? "Odstępstwa w basie: korekcja (zakładka KOREKCJA), ustawienie głośników i miejsca odsłuchu, pułapki basowe."
                                                                             : "Odstępstwa powyżej 300 Hz: akustyka (panele, dyfuzory), kąt i wysokość głośników; korekcja tylko łagodnie.");
            add (c);
        }
    }
    if (mains.size() >= 2)
    {
        double worst = 0.0, worstHz = 0.0;
        const auto& a = orr[0];
        const auto& b = orr[1];
        for (size_t i = 0; i < a.centres.size() && i < b.centres.size(); ++i)
        {
            const double d = a.levels[i] - b.levels[i];
            if (std::abs (d) > std::abs (worst)) { worst = d; worstHz = a.centres[i]; }
        }
        Criterion c;
        c.group = "CHARAKTERYSTYKA W PUNKCIE ODSŁUCHU";
        c.name = "Zgodność " + mains[0]->name + " i " + mains[1]->name;
        c.standard = "ITU-R BS.1116-3";
        c.required = "różnica pasm 1/3 okt. do 2 dB";
        c.measured = "największa różnica " + signedNum (worst, 1) + " dB przy " + hzText (worstHz);
        c.verdict = std::abs (worst) <= 2.0 ? Verdict::Pass : (std::abs (worst) <= 3.0 ? Verdict::Warn : Verdict::Fail);
        c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : "Ustaw głośniki symetrycznie względem ścian; resztę wyrówna korekcja (poziom i EQ osobno dla każdego).";
        add (c);
    }

    // 2. early reflections ---------------------------------------------------------------------------
    for (const auto* s : mains)
    {
        Criterion c;
        c.group = "WCZESNE ODBICIA";
        c.name = "Głośnik " + s->name + ": najsilniejsze odbicie do 15 ms";
        c.standard = "EBU Tech 3276, ITU-R BS.1116-3";
        c.required = "co najmniej 10 dB poniżej dźwięku bezpośredniego (1-8 kHz)";
        const auto& r = s->reflections;
        if (! r.valid) { c.verdict = Verdict::Missing; c.measured = "brak odpowiedzi impulsowej"; add (c); continue; }
        c.measured = signedNum (r.strongestEarlyDb, 1) + " dB po " + num (r.strongestEarlyMs, 1) + " ms (droga dłuższa o " + num (0.343 * r.strongestEarlyMs, 2) + " m)";
        c.verdict = r.strongestEarlyDb <= -10.0 ? Verdict::Pass : (r.strongestEarlyDb <= -6.0 ? Verdict::Warn : Verdict::Fail);
        c.advice = c.verdict == Verdict::Pass ? "Bez uwag."
                 : "Znajdź powierzchnię o drodze dłuższej o " + num (0.343 * r.strongestEarlyMs, 2) + " m (blat, biurko, ściana boczna, sufit): panel pochłaniający w punkcie lustrzanym albo zmiana ustawienia. Korekcja tego nie naprawi.";
        add (c);
    }

    // 3. reverberation -------------------------------------------------------------------------------
    std::vector<double> centres = decayOctaveCentres();
    std::vector<double> bandT (centres.size(), -1.0);
    for (size_t b = 0; b < centres.size(); ++b)
    {
        double s = 0.0;
        int n = 0;
        for (const auto* sp : mains)
            if (b < sp->decay.size() && sp->decay[b].reliable) { s += sp->decay[b].t60(); ++n; }
        if (n > 0) bandT[b] = s / n;
    }
    {
        double s = 0.0;
        int n = 0;
        for (size_t b = 0; b < centres.size(); ++b)
            if (centres[b] >= 250.0 && centres[b] <= 4000.0 && bandT[b] > 0.0) { s += bandT[b]; ++n; }
        Criterion c;
        c.group = "POGŁOS";
        c.name = "Średni czas pogłosu Tm (250 Hz-4 kHz)";
        c.standard = "EBU Tech 3276";
        c.required = "0,2 s < Tm < 0,4 s";
        if (n < 3) { c.verdict = Verdict::Missing; c.measured = "za mało wiarygodnych pasm (za mały odstęp od szumu)"; c.advice = "Zmierz głośniej albo w ciszy."; }
        else
        {
            out.tmMeasured = s / n;
            c.measured = "Tm = " + num (out.tmMeasured, 2) + " s";
            c.verdict = out.tmMeasured > 0.2 && out.tmMeasured < 0.4 ? Verdict::Pass : (out.tmMeasured > 0.15 && out.tmMeasured < 0.5 ? Verdict::Warn : Verdict::Fail);
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : (out.tmMeasured >= 0.4 ? "Pomieszczenie za żywe: więcej pochłaniania (panele szerokopasmowe)." : "Pomieszczenie bardzo wytłumione: mniej pochłaniania wysokich tonów, więcej dyfuzji.");
        }
        add (c);
    }
    if (in.dims.valid())
    {
        out.tmNominal = 0.25 * std::cbrt (in.dims.volume() / 100.0);
        Criterion c;
        c.group = "POGŁOS";
        c.name = "Tm względem objętości pomieszczenia";
        c.standard = "ITU-R BS.1116-3";
        c.required = "Tm = 0,25 (V/100 m³)^1/3 = " + num (out.tmNominal, 2) + " s";
        if (out.tmMeasured < 0.0) { c.verdict = Verdict::Missing; c.measured = "brak Tm"; }
        else
        {
            const double d = out.tmMeasured - out.tmNominal;
            c.measured = "Tm = " + num (out.tmMeasured, 2) + " s (" + signedNum (d, 2) + " s)";
            c.verdict = std::abs (d) <= 0.05 ? Verdict::Pass : (std::abs (d) <= 0.1 ? Verdict::Warn : Verdict::Fail);
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : (d > 0.0 ? "Za długi pogłos jak na ten rozmiar: więcej pochłaniania." : "Za krótki pogłos jak na ten rozmiar: mniej pochłaniania.");
        }
        add (c);
    }
    {
        Criterion c;
        c.group = "POGŁOS";
        c.name = "Pogłos w pasmach 63 Hz-8 kHz";
        c.standard = "ITU-R BS.1116-3 (rys. 1)";
        c.required = "+0,3 s przy 63 Hz ... ±0,05 s 200 Hz-4 kHz ... ±0,1 s przy 8 kHz";
        const double ref = out.tmNominal > 0.0 ? out.tmNominal : out.tmMeasured;
        if (ref <= 0.0) { c.verdict = Verdict::Missing; c.measured = "brak Tm"; }
        else
        {
            int outside = 0, measured = 0;
            double worst = 0.0, worstHz = 0.0;
            for (size_t b = 0; b < centres.size(); ++b)
            {
                if (bandT[b] <= 0.0) continue;
                ++measured;
                const double d = bandT[b] - ref, hi = rtUpperS (centres[b]), lo = rtLowerS (centres[b]);
                const double ex = d > hi ? d - hi : (d < lo ? d - lo : 0.0);
                if (ex != 0.0) ++outside;
                if (std::abs (ex) > std::abs (worst)) { worst = ex; worstHz = centres[b]; }
            }
            c.measured = std::to_string (measured - outside) + " z " + std::to_string (measured) + " pasm w tolerancji";
            if (outside > 0) c.measured += ", najdalej " + signedNum (worst, 2) + " s przy " + hzText (worstHz);
            c.verdict = measured == 0 ? Verdict::Missing : (outside == 0 ? Verdict::Pass : (outside == 1 ? Verdict::Warn : Verdict::Fail));
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : (worstHz < 250.0 ? "Za długi bas: pułapki basowe w narożnikach." : "Nierówny pogłos: pochłanianie dobrane do pasma (szersze panele, dyfuzory).");
        }
        add (c);
    }

    // 4. background noise ------------------------------------------------------------------------------
    {
        Criterion c;
        c.group = "SZUM TŁA";
        c.name = "Szum tła (krzywe NR)";
        c.standard = "EBU Tech 3276, ITU-R BS.1116-3";
        c.required = "najlepiej NR 10, najwyżej NR 15";
        if (in.noiseOctaves.empty()) { c.verdict = Verdict::Missing; c.measured = "nie zmierzono (ANALIZA → ZMIERZ SZUM TŁA)"; }
        else if (! in.calibrated) { c.verdict = Verdict::Missing; c.measured = "pomiar bez kalibracji dB SPL"; c.advice = "Skalibruj mikrofon (POMIAR) i zmierz szum ponownie."; }
        else
        {
            out.noiseRatingValue = noiseRating (in.noiseOctaves);
            int worst = 0;
            for (int b = 1; b < 9 && b < static_cast<int> (in.noiseOctaves.size()); ++b)
                if (nrOfBand (b, in.noiseOctaves[static_cast<size_t> (b)]) > nrOfBand (worst, in.noiseOctaves[static_cast<size_t> (worst)])) worst = b;
            c.measured = "NR " + num (std::ceil (out.noiseRatingValue), 0) + " (decyduje pasmo " + hzText (noiseOctaveCentres()[static_cast<size_t> (worst)]) + ")";
            c.verdict = out.noiseRatingValue <= 10.0 ? Verdict::Pass : (out.noiseRatingValue <= 15.0 ? Verdict::Warn : Verdict::Fail);
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : "Znajdź źródło w paśmie " + hzText (noiseOctaveCentres()[static_cast<size_t> (worst)]) + ": wentylator komputera, klimatyzacja, lodówka, ruch uliczny.";
        }
        add (c);
    }

    // 5. room ----------------------------------------------------------------------------------------------
    {
        Criterion area, prop, ints;
        area.group = prop.group = ints.group = "POMIESZCZENIE";
        area.name = "Powierzchnia podłogi";
        area.standard = "ITU-R BS.1116-3";
        area.required = "20-60 m² (stereo)";
        prop.name = "Proporcje pomieszczenia";
        prop.standard = "ITU-R BS.1116-3";
        prop.required = "1,1 w/h ≤ l/h ≤ 4,5 w/h - 4; l/h < 3; w/h < 3";
        ints.name = "Proporcje bliskie liczb całkowitych";
        ints.standard = "EBU Tech 3276";
        ints.required = "żaden stosunek wymiarów w granicach 5% liczby całkowitej";
        if (! in.dims.valid())
        {
            for (auto* c : { &area, &prop, &ints }) { c->verdict = Verdict::Missing; c->measured = "wpisz wymiary pomieszczenia (ANALIZA)"; }
        }
        else
        {
            const auto& d = in.dims;
            const double a = d.floorArea();
            area.measured = num (a, 1) + " m² (" + num (d.length, 2) + " × " + num (d.width, 2) + " × " + num (d.height, 2) + " m)";
            area.verdict = a >= 20.0 && a <= 60.0 ? Verdict::Pass : (a >= 12.0 && a <= 80.0 ? Verdict::Warn : Verdict::Fail);
            area.advice = area.verdict == Verdict::Pass ? "Bez uwag." : (a < 20.0 ? "Małe pomieszczenie: mody basowe gęsto i silnie - pułapki basowe, korekcja basu." : "Duże pomieszczenie: dłuższy pogłos, kontroluj go pochłanianiem.");
            const double lh = d.length / d.height, wh = d.width / d.height;
            const bool ok = lh >= 1.1 * wh && lh <= 4.5 * wh - 4.0 && lh < 3.0 && wh < 3.0;
            prop.measured = "l/h = " + num (lh, 2) + ", w/h = " + num (wh, 2);
            prop.verdict = ok ? Verdict::Pass : Verdict::Warn;
            prop.advice = ok ? "Bez uwag." : "Proporcje sprzyjają nierównym modom - ważniejsza będzie korekcja basu i pułapki basowe.";
            std::vector<std::string> bad;
            const std::pair<const char*, double> ratios[] = { { "l/w", d.length / d.width }, { "l/h", lh }, { "w/h", wh } };
            for (const auto& r : ratios)
            {
                const double v = r.second >= 1.0 ? r.second : 1.0 / r.second;
                if (nearInteger (v)) bad.push_back (std::string (r.first) + " = " + num (r.second, 2));
            }
            ints.measured = bad.empty() ? "brak" : "";
            for (size_t i = 0; i < bad.size(); ++i) ints.measured += (i > 0 ? ", " : "") + bad[i];
            ints.verdict = bad.empty() ? Verdict::Pass : Verdict::Warn;
            ints.advice = bad.empty() ? "Bez uwag." : "Mody różnych kierunków nakładają się na siebie: spodziewaj się silnych rezonansów basu.";
        }
        add (area);
        add (prop);
        add (ints);
    }

    // 6. placement -------------------------------------------------------------------------------------
    if (mains.size() >= 2)
    {
        Criterion c;
        c.group = "USTAWIENIE";
        c.name = "Odległość " + mains[0]->name + " i " + mains[1]->name + " od miejsca odsłuchu";
        c.standard = "ITU-R BS.1116-3 (100 µs)";
        c.required = "różnica do 3,4 cm (100 µs)";
        if (mains[0]->distanceM <= 0.0 || mains[1]->distanceM <= 0.0) { c.verdict = Verdict::Missing; c.measured = "brak odległości (test pętli w USTAWIENIACH)"; }
        else
        {
            const double d = mains[0]->distanceM - mains[1]->distanceM;
            c.measured = num (mains[0]->distanceM, 2) + " m i " + num (mains[1]->distanceM, 2) + " m, różnica " + signedNum (100.0 * d, 1) + " cm";
            c.verdict = std::abs (d) <= 0.034 ? Verdict::Pass : (std::abs (d) <= 0.10 ? Verdict::Warn : Verdict::Fail);
            c.advice = c.verdict == Verdict::Pass ? "Bez uwag." : "Przesuń bliższy głośnik o " + num (100.0 * std::abs (d), 1) + " cm do tyłu albo włącz wyrównanie czasu w korekcji.";
        }
        add (c);
    }

    // 7. low frequencies (good practice) ---------------------------------------------------------------------
    for (const auto* s : mains)
    {
        const auto res = findResonances (s->hz, s->db, 25.0, 300.0, 6.0, 6.0);
        Criterion pk, dp;
        pk.group = dp.group = "BAS (DOBRA PRAKTYKA)";
        pk.standard = dp.standard = "praktyka studyjna, nie norma";
        pk.name = "Głośnik " + s->name + ": rezonanse poniżej 300 Hz";
        pk.required = "bez wzmocnień powyżej +6 dB";
        dp.name = "Głośnik " + s->name + ": najgłębsze wcięcie poniżej 300 Hz";
        dp.required = "płycej niż -10 dB";
        std::string peaks;
        int np = 0;
        double deepest = 0.0, deepHz = 0.0;
        for (const auto& r : res)
        {
            if (r.peak && np < 3) { peaks += (np > 0 ? ", " : "") + hzText (r.hz) + " " + signedNum (r.gainDb, 1) + " dB"; ++np; }
            if (! r.peak && r.gainDb < deepest) { deepest = r.gainDb; deepHz = r.hz; }
        }
        pk.measured = np == 0 ? "brak" : peaks;
        pk.verdict = np == 0 ? Verdict::Pass : Verdict::Warn;
        pk.advice = np == 0 ? "Bez uwag." : "Rezonanse pokoju: korekcja je obetnie; pułapki basowe skrócą ich wybrzmiewanie.";
        dp.measured = deepHz > 0.0 ? signedNum (deepest, 1) + " dB przy " + hzText (deepHz) : "brak głębokich wcięć";
        dp.verdict = deepest > -10.0 ? Verdict::Pass : (deepest > -20.0 ? Verdict::Warn : Verdict::Fail);
        dp.advice = dp.verdict == Verdict::Pass ? "Bez uwag." : "Wcięcie to wygaszanie fal (odbicie od ściany lub podłogi): przesuń głośnik albo miejsce odsłuchu o 20-50 cm. Korekcja go nie wypełni.";
        add (pk);
        add (dp);
    }

    for (const auto& c : out.items)
    {
        if (c.verdict == Verdict::Pass) ++out.passed;
        else if (c.verdict == Verdict::Warn) ++out.warned;
        else if (c.verdict == Verdict::Fail) ++out.failed;
        else ++out.missing;
    }
    return out;
}

} // namespace mateo::acoustic
