// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA, etap M9: SPATIAL LAB (Ambisonics)
#include "Pages.h"
#include "../PluginProcessor.h"

#include <algorithm>
#include <cmath>

namespace mateo::gui
{

using namespace juce;
namespace am = mateo::ambi;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8), kGrey (0xff9aa0a8), kCyan (0xff3ee6e0);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }
    void label (Graphics& g, Rectangle<int> r, const Theme& th, const String& t)
    {
        if (r.isEmpty()) return;
        g.setColour (th.text.withAlpha (0.85f));
        g.setFont (mfont (10.5f, true));
        g.drawText (t, r, Justification::centredLeft);
    }
    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String sgn (double v, int d) { return (v > 0.0 ? "+" : "") + n2 (v, d); }
    String deg (double v) { return n2 (v, 0) + String::fromUTF8 ("°"); }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }
    // the layout of a decoder: a table layout, or "Twój system" (etap M10)
    const am::Layout* layoutOf (const MateoProcessor& p, const am::SpeakerDecoder& d)
    {
        if (d.layoutId == "zmierzony") return p.systemLayoutObject();
        return am::findLayout (d.layoutId);
    }

    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, const std::vector<Colour>& cs, float size = 10.0f)
    {
        const float lh = size + 5.0f;
        for (int i = 0; i < ls.size(); ++i)
        {
            if (r.getHeight() < lh * 0.8f) break;
            render::drawGlowText (g, ls[i], r.removeFromTop (lh), mfont (size, true), cs[static_cast<size_t> (jmin (i, static_cast<int> (cs.size()) - 1))], Justification::centredLeft, 0.4f);
        }
    }

    // colour scale of the maps: dark blue -> blue -> cyan -> yellow -> white
    Colour heat (float t)
    {
        t = jlimit (0.0f, 1.0f, t);
        static const Colour stops[] = { Colour (0xff070a1e), Colour (0xff1d3ca8), Colour (0xff14aac8), Colour (0xfff0c83c), Colour (0xfffffae6) };
        const float x = t * 4.0f;
        const int i = jmin (3, static_cast<int> (x));
        return stops[i].interpolatedWith (stops[i + 1], x - static_cast<float> (i));
    }

    // an equirectangular plot: azimuth +180 (left edge, behind) .. 0 (front, centre) .. -180 (right edge)
    struct Equi
    {
        Rectangle<float> plot;
        double elLo = -90.0, elHi = 90.0;
        float X (double az) const { return plot.getCentreX() - plot.getWidth() * static_cast<float> (az / 360.0); }
        float Y (double el) const { return plot.getBottom() - plot.getHeight() * static_cast<float> ((el - elLo) / (elHi - elLo)); }
    };

    Equi equiFrame (Rectangle<float> inner, double elLo, double elHi)
    {
        Equi e;
        e.plot = inner.reduced (34.0f, 20.0f).withTrimmedTop (8.0f).withTrimmedRight (-20.0f);
        e.elLo = elLo;
        e.elHi = elHi;
        return e;
    }

    void equiGrid (Graphics& g, const Equi& e, const Theme& th)
    {
        g.setFont (mfont (9.0f, true));
        for (int az = -180; az <= 180; az += 45)
        {
            g.setColour (Colours::white.withAlpha (az == 0 ? 0.35f : 0.16f));
            g.drawVerticalLine (roundToInt (e.X (az)), e.plot.getY(), e.plot.getBottom());
        }
        for (int el = -90; el <= 90; el += 30)
        {
            if (el < e.elLo - 0.1 || el > e.elHi + 0.1) continue;
            g.setColour (Colours::white.withAlpha (el == 0 ? 0.35f : 0.16f));
            g.drawHorizontalLine (roundToInt (e.Y (el)), e.plot.getX(), e.plot.getRight());
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawText (deg (el), Rectangle<float> (e.plot.getX() - 34.0f, e.Y (el) - 6.0f, 31.0f, 12.0f), Justification::centredRight);
        }
        const std::pair<int, const char*> names[] = { { 180, "TYŁ" }, { 90, "LEWO" }, { 0, "PRZÓD" }, { -90, "PRAWO" }, { -180, "TYŁ" } };
        for (const auto& n : names)
        {
            g.setColour (Colours::white.withAlpha (0.6f));
            g.drawText (String::fromUTF8 (n.second) + " " + deg (n.first), Rectangle<float> (e.X (n.first) - 40.0f, e.plot.getBottom() + 2.0f, 80.0f, 12.0f), Justification::centred);
        }
        ignoreUnused (th);
    }

    // a 72 x 37 grid (azimuth -180..175, elevation -90..90) into an image, column 0 = azimuth +180
    Image gridImage (const std::vector<float>& v, float lo, float hi, bool invert)
    {
        Image img (Image::ARGB, am::SceneSnapshot::kAz, am::SceneSnapshot::kEl, false);
        if (v.size() < static_cast<size_t> (am::SceneSnapshot::kAz * am::SceneSnapshot::kEl)) { img.clear (img.getBounds(), Colours::black); return img; }
        for (int e = 0; e < am::SceneSnapshot::kEl; ++e)
            for (int a = 0; a < am::SceneSnapshot::kAz; ++a)
            {
                const float x = v[static_cast<size_t> (e * am::SceneSnapshot::kAz + a)];
                float t = (x - lo) / (hi - lo);
                if (invert) t = 1.0f - t;
                img.setPixelAt ((am::SceneSnapshot::kAz - a) % am::SceneSnapshot::kAz, am::SceneSnapshot::kEl - 1 - e, heat (t));
            }
        return img;
    }

    void drawGrid (Graphics& g, const Equi& e, const Image& img)
    {
        // cells centred on their directions: half a cell beyond the edges, clipped to the plot
        const float cw = e.plot.getWidth() / am::SceneSnapshot::kAz;
        const float rows = static_cast<float> ((e.elHi - e.elLo) / 5.0);
        const float ch = e.plot.getHeight() / rows;
        const float top = e.Y (90.0) - 0.5f * ch;
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (e.plot.toNearestInt());
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (img, Rectangle<float> (e.plot.getX() - 0.5f * cw, top, e.plot.getWidth() + cw, ch * am::SceneSnapshot::kEl).reduced (0.0f), RectanglePlacement::stretchToFit);
        // the 360 degree wrap: the first column again past the right edge
        g.drawImage (img.getClippedImage ({ 0, 0, 1, am::SceneSnapshot::kEl }), Rectangle<float> (e.plot.getRight() - 0.5f * cw, top, cw, ch * am::SceneSnapshot::kEl), RectanglePlacement::stretchToFit);
    }

    String methodName (am::Method m)
    {
        return m == am::Method::ModeMatching ? String ("Mode matching") : (m == am::Method::Cardioids ? String::fromUTF8 ("dwa kardioidy") : String ("AllRAD"));
    }
}

//==============================================================================
AmbisonicsPage::AmbisonicsPage (MateoProcessor& p) : proc (p)
{
    formatBox.addItem ("AmbiX (ACN / SN3D)", 1);
    formatBox.addItem ("N3D (ACN)", 2);
    formatBox.addItem ("FuMa (B-format)", 3);
    formatBox.setTooltip (pl ("Kodowanie sceny na szynie. Cubase i większość wtyczek: AmbiX. FuMa: stare nagrania B-format (W X Y Z ...)."));
    sourceBox.addItem (pl ("Scena testowa"), 1);
    sourceBox.addItem (pl ("Plik Ambisonics"), 2);
    sourceBox.addItem (pl ("Program ADM (OBIEKTY / ADM)"), 3);          // etap M11
    kindBox.addItem (pl ("Jedno źródło (szum różowy)"), 1);
    kindBox.addItem (pl ("Źródło dookoła (8 s)"), 2);
    kindBox.addItem (pl ("Kierunki po kolei (9)"), 3);
    kindBox.addItem (pl ("Pole rozproszone"), 4);
    for (int o = 1; o <= 3; ++o) orderBox.addItem (String (o) + pl (". rząd (") + String (am::channelsFor (o)) + pl (" kan.)"), o);
    fileFormatBox.addItem ("AmbiX", 1);
    fileFormatBox.addItem ("N3D", 2);
    fileFormatBox.addItem ("FuMa", 3);
    fileFormatBox.setTooltip (pl ("Kodowanie pliku; plik zostaje zamieniony na AmbiX przy wczytaniu."));
    for (const auto& l : am::layouts()) layoutBox.addItem (u8 (l.name), layoutBox.getNumItems() + 1);
    layoutBox.addItem (pl ("Twój system (IMMERSIVE LAB)"), static_cast<int> (am::layouts().size()) + 1);      // etap M10
    methodBox.addItem (pl ("AllRAD (zalecany)"), 1);
    methodBox.addItem (pl ("Mode matching"), 2);
    methodBox.setTooltip (pl ("AllRAD: wirtualne głośniki panoramowane VBAP - równa głośność na każdym układzie. Mode matching: odwrotność macierzy - tylko dla układów regularnych."));
    hrirBox.addItem (pl ("Model głowy (wbudowany)"), 1);
    hrirBox.addItem (pl ("Plik SOFA"), 2);
    qualityBox.addItem (pl ("ENERGIA (głośność)"), 1);
    qualityBox.addItem (pl ("SKUPIENIE |rE|"), 2);
    qualityBox.addItem (pl ("BŁĄD KIERUNKU"), 3);
    qualityBox.setSelectedId (jlimit (1, 3, static_cast<int> (proc.uiState.getProperty ("spQuality", 1))), dontSendNotification);
    qualityBox.onChange = [this] { proc.uiState.setProperty ("spQuality", qualityBox.getSelectedId(), nullptr); qualityFor = -1; repaint(); };
    for (auto* b : { &formatBox, &sourceBox, &kindBox, &orderBox, &fileFormatBox, &layoutBox, &methodBox, &hrirBox })
        b->onChange = [this] { apply(); };
    for (auto* b : { &formatBox, &sourceBox, &kindBox, &orderBox, &fileFormatBox, &layoutBox, &methodBox, &hrirBox, &qualityBox })
        addAndMakeVisible (*b);

    auto setupSlider = [this] (Slider& s, double lo, double hi, double step, const String& suffix)
    {
        s.setRange (lo, hi, step);
        s.setTextValueSuffix (suffix);
        s.setTextBoxStyle (Slider::TextBoxRight, false, 64, 20);
        s.onValueChange = [this] { apply(); };
        addAndMakeVisible (s);
    };
    setupSlider (azSlider, -180.0, 180.0, 1.0, String::fromUTF8 ("°"));
    setupSlider (elSlider, -90.0, 90.0, 1.0, String::fromUTF8 ("°"));
    setupSlider (levelSlider, -40.0, -6.0, 1.0, " dBFS");
    setupSlider (yawSlider, -180.0, 180.0, 1.0, String::fromUTF8 ("°"));
    setupSlider (pitchSlider, -90.0, 90.0, 1.0, String::fromUTF8 ("°"));
    setupSlider (rollSlider, -180.0, 180.0, 1.0, String::fromUTF8 ("°"));
    yawSlider.setTooltip (pl ("Obrót sceny w lewo (dodatni) / w prawo; jak obrót głowy w przeciwną stronę."));
    pitchSlider.setTooltip (pl ("Pochylenie: dodatnie podnosi przód sceny."));
    rollSlider.setTooltip (pl ("Przechył: dodatni podnosi lewą stronę sceny."));

    auditionBtn.onClick = [this] { proc.sceneAudition = auditionBtn.getToggleState(); repaint(); };
    auditionBtn.setTooltip (pl ("Tylko odsłuch (MONITOR / Standalone). Do eksportu nigdy nie trafia."));
    maxReBtn.onClick = [this] { apply(); };
    maxReBtn.setTooltip (pl ("Wagi rzędów max-rE: najmniejsze listki boczne, równa głośność. Bez nich: ostrzejszy, ale nierówny obraz."));
    magLsBtn.onClick = [this] { apply(); };
    magLsBtn.setTooltip (pl ("Powyżej granicy rzędu (N·c/2πr) dopasowanie tylko modułów HRTF: zachowuje różnice poziomów i jasność."));
    for (auto* b : { &auditionBtn, &maxReBtn, &magLsBtn }) addAndMakeVisible (*b);

    fileBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Plik Ambisonics: 4, 9 albo 16 kanałów (WAV, AIFF, FLAC)"), proc.sceneFilePath(), "*.wav;*.aif;*.aiff;*.flac;*.amb");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            auto o = proc.spatialOptions();
            if (f.hasFileExtension ("amb")) o.fileFormat = 2;        // .amb is FuMa by definition
            o.sceneSource = 1;
            proc.setSpatialOptions (o);
            proc.loadSceneFile (f);
            repaint();
        });
    };
    clearFileBtn.onClick = [this] { proc.clearSceneFile(); repaint(); };
    sofaBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Zestaw HRTF w formacie SOFA (AES69)"), File(), "*.sofa");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            auto o = proc.spatialOptions();
            o.hrir = 1;
            o.sofaPath = f.getFullPathName();
            proc.setSpatialOptions (o);
            repaint();
        });
    };
    resetRotBtn.onClick = [this]
    {
        auto o = proc.spatialOptions();
        o.yaw = o.pitch = o.roll = 0.0;
        proc.setSpatialOptions (o);
    };
    for (auto* b : { &speakersBtn, &phonesBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (9101);
        addAndMakeVisible (*b);
    }
    speakersBtn.onClick = [this] { if (speakersBtn.getToggleState()) { proc.monitorState.headphones = false; proc.refreshSpeakerRouting(); repaint(); } };
    phonesBtn.onClick = [this] { if (phonesBtn.getToggleState()) { proc.monitorState.headphones = true; proc.refreshSpeakerRouting(); repaint(); } };
    phonesBtn.setTooltip (pl ("To samo przełączenie co ODSŁUCH NA SŁUCHAWKACH w HEADPHONE LAB."));
    for (auto* b : { &fileBtn, &clearFileBtn, &sofaBtn, &resetRotBtn }) addAndMakeVisible (*b);

    window.assign (16, std::vector<float> (kWindow, 0.0f));
    popBuf.assign (16, std::vector<float> (16384, 0.0f));
    mapSmooth.assign (static_cast<size_t> (am::SceneSnapshot::kAz * am::SceneSnapshot::kEl), -30.0f);
}

AmbisonicsPage::~AmbisonicsPage() = default;

void AmbisonicsPage::apply()
{
    if (updating) return;
    auto o = proc.spatialOptions();
    o.format = jmax (0, formatBox.getSelectedId() - 1);
    o.sceneSource = juce::jlimit (0, 2, sourceBox.getSelectedId() - 1);
    o.sceneKind = jmax (0, kindBox.getSelectedId() - 1);
    if (orderBox.isEnabled() && orderBox.getSelectedId() > 0) o.sceneOrder = orderBox.getSelectedId();
    o.fileFormat = jmax (0, fileFormatBox.getSelectedId() - 1);
    const int li = layoutBox.getSelectedId() - 1;
    if (li >= 0 && li < static_cast<int> (am::layouts().size())) o.layout = u8 (am::layouts()[static_cast<size_t> (li)].id);
    else if (li == static_cast<int> (am::layouts().size())) o.layout = "zmierzony";
    o.method = methodBox.getSelectedId() == 2 ? 1 : 0;
    o.maxRe = maxReBtn.getToggleState();
    o.hrir = hrirBox.getSelectedId() == 2 && o.sofaPath.isNotEmpty() ? 1 : 0;
    o.magLs = magLsBtn.getToggleState();
    o.sceneAz = azSlider.getValue();
    o.sceneEl = elSlider.getValue();
    o.sceneLevelDb = levelSlider.getValue();
    o.yaw = yawSlider.getValue();
    o.pitch = pitchSlider.getValue();
    o.roll = rollSlider.getValue();
    proc.setSpatialOptions (o);
    repaint();
}

void AmbisonicsPage::themeChanged()
{
    for (auto* b : { &auditionBtn, &maxReBtn, &magLsBtn })
        b->setColour (ToggleButton::textColourId, th.text);
    auditionBtn.setColour (ToggleButton::tickColourId, kAmber);
    maxReBtn.setColour (ToggleButton::tickColourId, kGreen);
    magLsBtn.setColour (ToggleButton::tickColourId, kGreen);
    fileBtn.setColour (TextButton::buttonColourId, kBlue.darker (0.4f));
    sofaBtn.setColour (TextButton::buttonColourId, kAmber.darker (0.5f));
    speakersBtn.setColour (TextButton::buttonOnColourId, kGreen.darker (0.3f));
    phonesBtn.setColour (TextButton::buttonOnColourId, kBlue.darker (0.2f));
    repaint();
}

StringArray AmbisonicsPage::outputNames() const
{
    StringArray n;
    const int t = proc.spatialTargetNow();
    if (t == 1 || t == 2) { n.add ("L"); n.add ("P"); return n; }
    if (proc.immersiveRouting())                       // etap M10: Standalone through the whole system
    {
        for (const auto& s : proc.immersivePlayLayout()->speakers) n.add (u8 (s.name));
        return n;
    }
    if (const auto* d = proc.plannedDecoder())
        if (const auto* l = layoutOf (proc, *d))
            for (const auto& s : l->speakers) n.add (u8 (s.name));
    return n;
}

void AmbisonicsPage::pullScene()
{
    auto& ring = proc.sceneRing();
    const int order = proc.spatialOrder();
    if (order != analyzerOrder) { analyzer.prepare (order); analyzerOrder = order; windowFill = 0; }
    std::vector<float*> ptr;
    for (auto& v : popBuf) ptr.push_back (v.data());
    int got = 0;
    while (ring.available() > 0)
    {
        const int n = ring.pop (ptr.data(), static_cast<int> (popBuf[0].size()));
        if (n <= 0) break;
        got += n;
        // keep the last kWindow frames
        for (size_t c = 0; c < window.size(); ++c)
        {
            auto& w = window[c];
            if (n >= kWindow) std::copy (popBuf[c].begin() + (n - kWindow), popBuf[c].begin() + n, w.begin());
            else
            {
                std::move (w.begin() + n, w.end(), w.begin());
                std::copy (popBuf[c].begin(), popBuf[c].begin() + n, w.end() - n);
            }
        }
        windowFill = jmin (kWindow, windowFill + n);
    }
    if (++analyseTick < 3) return;
    analyseTick = 0;
    if (got == 0 && windowFill > 0)
    {
        // nothing new (transport stopped, MIX without signal): the map fades
        sceneValid = false;
        return;
    }
    if (windowFill < 2048) { sceneValid = false; return; }
    const int K = am::channelsFor (order);
    // the analyzer reads AmbiX: a bus in N3D or FuMa is converted first (the test scene is AmbiX)
    const auto s = proc.chainSettings();
    const bool sceneIsAmbix = proc.ambisonicBusOrder() == 0 || (proc.sceneAudition.load() && monitor::InfinityChain::listeningAllowed (s));
    const int fmt = sceneIsAmbix ? 0 : proc.spatialOptions().format;
    std::vector<const float*> cp;
    std::vector<std::vector<float>> conv;
    if (fmt != 0)
    {
        std::vector<std::vector<double>> d (static_cast<size_t> (K), std::vector<double> (static_cast<size_t> (windowFill)));
        std::vector<double*> dp;
        for (int k = 0; k < K; ++k)
        {
            for (int i = 0; i < windowFill; ++i) d[static_cast<size_t> (k)][static_cast<size_t> (i)] = window[static_cast<size_t> (k)][static_cast<size_t> (kWindow - windowFill + i)];
            dp.push_back (d[static_cast<size_t> (k)].data());
        }
        am::toSn3dAcn (dp.data(), order, fmt == 2 ? am::Norm::FuMa : am::Norm::N3D, windowFill);
        conv.assign (static_cast<size_t> (K), std::vector<float> (static_cast<size_t> (windowFill)));
        for (int k = 0; k < K; ++k)
        {
            for (int i = 0; i < windowFill; ++i) conv[static_cast<size_t> (k)][static_cast<size_t> (i)] = static_cast<float> (d[static_cast<size_t> (k)][static_cast<size_t> (i)]);
            cp.push_back (conv[static_cast<size_t> (k)].data());
        }
    }
    else
        for (int k = 0; k < K; ++k) cp.push_back (window[static_cast<size_t> (k)].data() + (kWindow - windowFill));
    analyzer.analyse (cp.data(), windowFill, snap);
    sceneValid = snap.valid;
    if (! sceneValid) return;
    for (size_t i = 0; i < mapSmooth.size() && i < snap.mapDb.size(); ++i) mapSmooth[i] = 0.5f * mapSmooth[i] + 0.5f * jmax (-30.0f, snap.mapDb[i]);
    doaAz = snap.doaAz;
    doaEl = snap.doaEl;
    psi = 0.7 * psi + 0.3 * snap.diffuseness;
    wDb = snap.wRmsDb;
    mapImage = gridImage (mapSmooth, -24.0f, 0.0f, false);
}

void AmbisonicsPage::refresh (engine::AnalogEngine&)
{
    updating = true;
    const auto o = proc.spatialOptions();
    const bool ambBus = proc.ambisonicBusOrder() > 0;
    if (! formatBox.isPopupActive()) formatBox.setSelectedId (o.format + 1, dontSendNotification);
    formatBox.setEnabled (ambBus);
    if (! sourceBox.isPopupActive()) sourceBox.setSelectedId (o.sceneSource + 1, dontSendNotification);
    if (! kindBox.isPopupActive()) kindBox.setSelectedId (o.sceneKind + 1, dontSendNotification);
    if (! orderBox.isPopupActive()) orderBox.setSelectedId (ambBus || o.sceneSource != 0 ? proc.spatialOrder() : o.sceneOrder, dontSendNotification);
    orderBox.setEnabled (! ambBus && o.sceneSource == 0);
    if (! fileFormatBox.isPopupActive()) fileFormatBox.setSelectedId (o.fileFormat + 1, dontSendNotification);
    for (size_t i = 0; i < am::layouts().size(); ++i)
        if (u8 (am::layouts()[i].id) == o.layout && ! layoutBox.isPopupActive()) layoutBox.setSelectedId (static_cast<int> (i) + 1, dontSendNotification);
    if (o.layout == "zmierzony" && ! layoutBox.isPopupActive()) layoutBox.setSelectedId (static_cast<int> (am::layouts().size()) + 1, dontSendNotification);
    layoutBox.setItemEnabled (static_cast<int> (am::layouts().size()) + 1, proc.hasSystemLayout() || o.layout == "zmierzony");
    if (! methodBox.isPopupActive()) methodBox.setSelectedId (o.method + 1, dontSendNotification);
    maxReBtn.setToggleState (o.maxRe, dontSendNotification);
    hrirBox.setItemEnabled (2, o.sofaPath.isNotEmpty());
    if (! hrirBox.isPopupActive()) hrirBox.setSelectedId (o.hrir == 1 ? 2 : 1, dontSendNotification);
    magLsBtn.setToggleState (o.magLs, dontSendNotification);
    auto setIfIdle = [] (Slider& s, double v) { if (! s.isMouseButtonDown() && s.getValue() != v) s.setValue (v, dontSendNotification); };
    setIfIdle (azSlider, o.sceneAz);
    setIfIdle (elSlider, o.sceneEl);
    setIfIdle (levelSlider, o.sceneLevelDb);
    setIfIdle (yawSlider, o.yaw);
    setIfIdle (pitchSlider, o.pitch);
    setIfIdle (rollSlider, o.roll);
    auditionBtn.setToggleState (proc.sceneAudition.load(), dontSendNotification);
    auditionBtn.setButtonText (ambBus ? pl ("SCENA TESTOWA ZAMIAST WEJŚCIA") : (proc.speakerRouting() ? pl ("ODSŁUCH SCENY (PROGRAM)") : pl ("ODSŁUCH SCENY ZAMIAST WEJŚCIA")));
    const bool file = o.sceneSource != 0;
    for (auto* c : std::initializer_list<Component*> { &kindBox, &azSlider, &elSlider, &levelSlider })
        c->setEnabled (! file);
    azSlider.setEnabled (! file && (o.sceneKind == 0 || o.sceneKind == 1));
    elSlider.setEnabled (! file && (o.sceneKind == 0 || o.sceneKind == 1));
    clearFileBtn.setEnabled (proc.sceneFileInfo() != nullptr);
    const bool phones = proc.monitorState.headphones.load();
    speakersBtn.setToggleState (! phones, dontSendNotification);
    phonesBtn.setToggleState (phones, dontSendNotification);
    layoutBox.setEnabled (true);
    updating = false;

    pullScene();
    // output meters (peak, falling 20 dB/s, held 1 s)
    for (int c = 0; c < 16; ++c)
    {
        const double pk = proc.spatialOutputPeak (c);
        const float db = pk > 1e-6 ? static_cast<float> (20.0 * std::log10 (pk)) : -90.0f;
        outLevel[static_cast<size_t> (c)] = jmax (db, outLevel[static_cast<size_t> (c)] - 0.67f);
        if (db >= outHold[static_cast<size_t> (c)]) { outHold[static_cast<size_t> (c)] = db; holdTicks[static_cast<size_t> (c)] = 30; }
        else if (--holdTicks[static_cast<size_t> (c)] < 0) outHold[static_cast<size_t> (c)] = jmax (-90.0f, outHold[static_cast<size_t> (c)] - 0.67f);
    }
    proc.resetSpatialPeaks();
    repaint();
}

void AmbisonicsPage::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    col1 = r.removeFromLeft (roundToInt (r.getWidth() * 0.27f));
    r.removeFromLeft (10);
    col2 = r.removeFromLeft (roundToInt (r.getWidth() * 0.50f));
    r.removeFromLeft (10);
    col3 = r;
    auto row = [] (Rectangle<int>& b, int h, Rectangle<int>& lab, int lw)
    {
        auto x = b.removeFromTop (h);
        lab = x.removeFromLeft (lw);
        b.removeFromTop (4);
        return x;
    };
    {
        auto b = col1.reduced (18, 28);
        formatBox.setBounds (row (b, 24, formatLabel, 74));
        b.removeFromTop (6);
        auditionBtn.setBounds (b.removeFromTop (24));
        b.removeFromTop (4);
        sourceBox.setBounds (row (b, 24, sourceLabel, 74));
        kindBox.setBounds (row (b, 24, kindLabel, 74));
        azSlider.setBounds (row (b, 22, azLabel, 74));
        elSlider.setBounds (row (b, 22, elLabel, 74));
        levelSlider.setBounds (row (b, 22, levelLabel, 74));
        orderBox.setBounds (row (b, 24, orderLabel, 74));
        auto fr = row (b, 26, fileLabel, 74);
        clearFileBtn.setBounds (fr.removeFromRight (58));
        fr.removeFromRight (4);
        fileFormatBox.setBounds (fr.removeFromRight (74));
        fr.removeFromRight (4);
        fileBtn.setBounds (fr);
        b.removeFromTop (6);
        statusArea = b;
    }
    {
        auto b = col2.reduced (16, 28);
        mapArea = b.removeFromTop (roundToInt (b.getHeight() * 0.56f));
        b.removeFromTop (8);
        auto rr = b.removeFromTop (22);
        const int w = (rr.getWidth() - 64) / 3;
        auto cell = [&] (Slider& s, Rectangle<int>& lab)
        {
            auto c = rr.removeFromLeft (w);
            lab = c.removeFromLeft (50);
            s.setBounds (c.withTrimmedRight (6));
        };
        cell (yawSlider, yawLabel);
        cell (pitchSlider, pitchLabel);
        cell (rollSlider, rollLabel);
        resetRotBtn.setBounds (rr.withTrimmedLeft (4));
        b.removeFromTop (8);
        readArea = b;
    }
    {
        auto b = col3.reduced (16, 28);
        auto t = row (b, 26, targetLabel, 52);
        speakersBtn.setBounds (t.removeFromLeft (t.getWidth() / 2).withTrimmedRight (3));
        phonesBtn.setBounds (t.withTrimmedLeft (3));
        layoutBox.setBounds (row (b, 24, layoutLabel, 52));
        auto m = row (b, 24, methodLabel, 52);
        maxReBtn.setBounds (m.removeFromRight (116));
        methodBox.setBounds (m.withTrimmedRight (6));
        auto h = row (b, 24, hrirLabel, 52);
        sofaBtn.setBounds (h.removeFromRight (116));
        hrirBox.setBounds (h.withTrimmedRight (6));
        magLsBtn.setBounds (b.removeFromTop (22).withTrimmedLeft (52));
        b.removeFromTop (4);
        qualityBox.setBounds (row (b, 24, qualityLabel, 52));
        decoderText = b.removeFromBottom (120);
        b.removeFromBottom (6);
        qualityArea = b.removeFromTop (roundToInt (b.getHeight() * 0.52f));
        b.removeFromTop (6);
        layoutArea = b;
    }
}

void AmbisonicsPage::drawStatus (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    StringArray ls;
    std::vector<Colour> cs;
    const auto s = proc.chainSettings();
    const bool listening = monitor::InfinityChain::listeningAllowed (s);
    const int bus = proc.ambisonicBusOrder();
    const auto dim = Colours::white.withAlpha (0.75f);
    if (bus > 0) { ls.add (pl ("SZYNA: AMBISONICS ") + String (bus) + pl (". RZĘDU (") + String (am::channelsFor (bus)) + pl (" kan.)")); cs.push_back (kGreen); }
    else if (proc.immersiveRouting()) { ls.add (pl ("STANDALONE: scena gra przez cały system (") + String (proc.systemChannels()) + pl (" głośników)")); cs.push_back (kCyan); }
    else if (proc.speakerRouting()) { ls.add (pl ("STANDALONE: scena gra przez L / P")); cs.push_back (kBlue); }
    else { ls.add (pl ("SZYNA: ") + proc.busLayoutName() + pl (" - nie Ambisonics")); cs.push_back (kAmber); ls.add (pl ("Cubase: tor / Control Room w formacie Ambisonics")); cs.push_back (dim); }
    const int t = proc.spatialTargetNow();
    if (! listening) { ls.add (bus > 0 ? pl ("MIX: scena bit w bit, tylko analiza") : pl ("MIX: odsłuch sceny wyłączony")); cs.push_back (kAmber); }
    else if (t < 0) { ls.add (bus > 0 ? pl ("dekoder nie gra") : pl ("scena nie gra - włącz odsłuch sceny")); cs.push_back (dim); }
    else
    {
        String what = t == 1 ? pl ("SŁUCHAWKI (binauralnie)") : (t == 2 ? pl ("STEREO (dwa kardioidy)") : pl ("GŁOŚNIKI ") + (proc.plannedDecoder() != nullptr ? u8 (proc.plannedDecoder()->layoutId) : String()));
        if (t == 0 && proc.immersiveRouting()) what = pl ("GŁOŚNIKI: ") + u8 (proc.immersivePlayLayout()->name);
        else if (t == 0 && proc.plannedDecoder() != nullptr && proc.plannedDecoder()->layoutId == "zmierzony") what = pl ("GŁOŚNIKI: Twój system");
        ls.add (pl ("GRA: ") + what);
        cs.push_back (kGreen);
        if (t == 1 && bus > 0) { ls.add (pl ("latencja ") + String (proc.ambisonicStage().appliedLatency()) + pl (" próbek zgłoszona do DAW")); cs.push_back (dim); }
        const double gr = proc.ambisonicStage().limiterDb();
        if (gr > 0.1) { ls.add (pl ("ogranicznik -0,2 dBFS: ") + n2 (-gr, 1) + " dB"); cs.push_back (kRed); }
    }
    if (bus == 0 && proc.monitorState.headphones.load() && proc.monitorState.virtualRoom.load())
    {
        ls.add (pl ("wirtualna reżyserka: scena przez jej L / P")); cs.push_back (dim);
    }
    if (proc.sceneAudition.load())
    {
        const auto o = proc.spatialOptions();
        if (o.sceneSource == 2)
        {
            if (proc.admDocument() != nullptr) { ls.add (pl ("ADM: ") + n2 (proc.admPositionSeconds(), 1) + " / " + n2 (proc.admLengthSeconds(), 1) + " s" + (proc.admDirectActive() ? pl ("  (bezpośrednio)") : String())); cs.push_back (kCyan); }
            else { ls.add (pl ("brak programu - wczytaj plik w OBIEKTY / ADM")); cs.push_back (kAmber); }
        }
        else if (o.sceneSource == 1)
        {
            if (const auto* f = proc.sceneFileInfo()) { ls.add (pl ("PLIK: ") + n2 (proc.sceneFilePosition(), 1) + " / " + n2 (f->seconds(), 1) + " s"); cs.push_back (kCyan); }
            else { ls.add (pl ("brak pliku - wczytaj plik Ambisonics")); cs.push_back (kAmber); }
        }
        else if (proc.testScene().getKind() == am::SceneKind::Diffuse) { ls.add (pl ("SCENA: pole rozproszone, 31 źródeł")); cs.push_back (kCyan); }
        else { ls.add (pl ("SCENA: ") + deg (proc.testScene().currentAz()) + " / " + deg (proc.testScene().currentEl())); cs.push_back (kCyan); }
    }
    const auto fs = proc.sceneFileStatus();
    if (fs.isNotEmpty())
    {
        const auto col = proc.sceneFileBusy() ? kAmber : (proc.sceneFileInfo() != nullptr ? dim : kRed);
        for (const auto& part : StringArray::fromTokens (fs.replace ("  |  ", "\n").replace (" - ", "\n"), "\n", ""))
            if (part.trim().isNotEmpty()) { ls.add (part.trim()); cs.push_back (col); }
    }
    lines (g, inner.reduced (12.0f, 8.0f), ls, cs, 10.0f);
    const StringArray how { pl ("JAK UŻYWAĆ"),
                            pl ("Cubase: tor / Control Room Ambisonics"),
                            pl ("(AmbiX 1.-3. rzędu); ta wtyczka jako"),
                            pl ("insert, tryb MONITOR: dekoduje do"),
                            pl ("głośników układu albo na słuchawki."),
                            pl ("Kanały wyjścia w kolejności układu"),
                            pl ("(L P C LFE ...) od 1. kanału szyny."),
                            pl ("MIX: scena nietknięta, tylko mapa.") };
    auto hb = inner.reduced (12.0f, 8.0f);
    hb = hb.removeFromBottom (how.size() * 14.5f);
    std::vector<Colour> hc (static_cast<size_t> (how.size()), Colours::white.withAlpha (0.55f));
    hc[0] = kBlue;
    if (hb.getY() > inner.getY() + (ls.size() + 1) * 15.0f) lines (g, hb, how, hc, 9.5f);
}

void AmbisonicsPage::drawMap (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kCyan);
    render::drawGlowText (g, pl ("MAPA ENERGII SCENY (wiązki max-rE, 5°)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kCyan, Justification::topLeft, 0.6f);
    const auto e = equiFrame (inner, -90.0, 90.0);
    g.setColour (Colours::black);
    g.fillRect (e.plot);
    if (sceneValid && mapImage.isValid()) drawGrid (g, e, mapImage);
    else
    {
        g.setColour (kCyan.withAlpha (0.6f));
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (pl ("Brak sygnału sceny. Odtwórz tor Ambisonics albo włącz odsłuch sceny testowej."), e.plot.reduced (30.0f).toNearestInt(), Justification::centred, 3);
    }
    equiGrid (g, e, th);
    // the speakers of the layout the decoder plays (or the chosen one)
    if (const auto* d = proc.plannedDecoder())
        if (const auto* l = layoutOf (proc, *d))
            for (const auto& s : l->speakers)
            {
                if (s.lfe) continue;
                const float x = e.X (s.az), y = e.Y (s.el);
                g.setColour (Colours::black.withAlpha (0.6f));
                g.fillRect (x - 5.0f, y - 5.0f, 10.0f, 10.0f);
                g.setColour (kGreen);
                g.drawRect (x - 5.0f, y - 5.0f, 10.0f, 10.0f, 1.4f);
                g.setFont (mfont (8.5f, true));
                g.drawText (u8 (s.name), Rectangle<float> (x - 20.0f, y + 5.0f, 40.0f, 11.0f), Justification::centred);
            }
    // the test source (where it is now) and the direction of the intensity
    if (proc.sceneAudition.load() && proc.spatialOptions().sceneSource == 0 && proc.testScene().getKind() != am::SceneKind::Diffuse && proc.testScene().sounding())
    {
        const float x = e.X (proc.testScene().currentAz()), y = e.Y (proc.testScene().currentEl());
        g.setColour (kAmber);
        g.drawEllipse (x - 9.0f, y - 9.0f, 18.0f, 18.0f, 1.6f);
    }
    if (sceneValid)
    {
        const float x = e.X (doaAz), y = e.Y (doaEl);
        g.setColour (Colours::white);
        g.drawLine (x - 7.0f, y, x + 7.0f, y, 1.6f);
        g.drawLine (x, y - 7.0f, x, y + 7.0f, 1.6f);
    }
    // the colour scale
    auto sc = Rectangle<float> (e.plot.getRight() - 120.0f, inner.getY() + 6.0f, 110.0f, 8.0f);
    for (int i = 0; i < 110; ++i)
    {
        g.setColour (heat (i / 109.0f));
        g.fillRect (sc.getX() + i, sc.getY(), 1.0f, sc.getHeight());
    }
    g.setColour (Colours::white.withAlpha (0.6f));
    g.setFont (mfont (8.5f, true));
    g.drawText ("-24 dB", Rectangle<float> (sc.getX() - 44.0f, sc.getY() - 3.0f, 42.0f, 12.0f), Justification::centredRight);
    g.drawText ("0", Rectangle<float> (sc.getRight() + 2.0f, sc.getY() - 3.0f, 14.0f, 12.0f), Justification::centredLeft);
}

void AmbisonicsPage::drawReadouts (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kCyan);
    auto a = inner.reduced (12.0f, 8.0f);
    auto left = a.removeFromLeft (a.getWidth() * 0.42f);
    StringArray ls;
    std::vector<Colour> cs;
    const auto dim = Colours::white.withAlpha (0.8f);
    ls.add (pl ("ANALIZA SCENY (") + String (proc.spatialOrder()) + pl (". rząd)")); cs.push_back (kCyan);
    if (sceneValid)
    {
        ls.add (pl ("poziom W (dookólny): ") + n2 (wDb, 1) + " dBFS"); cs.push_back (dim);
        ls.add (pl ("kierunek natężenia: ") + deg (doaAz) + " / " + deg (doaEl)); cs.push_back (dim);
        ls.add (pl ("najsilniejszy kierunek: ") + deg (snap.peakAz) + " / " + deg (snap.peakEl)); cs.push_back (dim);
        ls.add (pl ("rozproszenie ψ: ") + n2 (psi, 2) + (psi < 0.2 ? pl (" (fala płaska)") : (psi > 0.7 ? pl (" (pole rozproszone)") : pl (" (mieszane)")))); cs.push_back (dim);
    }
    else { ls.add (pl ("brak sygnału")); cs.push_back (Colours::white.withAlpha (0.55f)); }
    const auto o = proc.spatialOptions();
    if (o.yaw != 0.0 || o.pitch != 0.0 || o.roll != 0.0) { ls.add (pl ("obrót: ") + sgn (o.yaw, 0) + " / " + sgn (o.pitch, 0) + " / " + sgn (o.roll, 0) + String::fromUTF8 ("°")); cs.push_back (kAmber); }
    ls.add (pl ("mapa i kierunek: przed obrotem")); cs.push_back (Colours::white.withAlpha (0.5f));
    lines (g, left, ls, cs, 9.8f);
    // the decoded outputs
    a.removeFromLeft (8.0f);
    const auto names = outputNames();
    render::drawGlowText (g, pl ("WYJŚCIA DEKODERA (szczyt dBFS)"), a.removeFromTop (14.0f), mfont (9.5f, true), kGreen, Justification::centredLeft, 0.4f);
    const int n = jmin (16, names.size());
    if (n == 0 || proc.spatialTargetNow() < 0)
    {
        g.setColour (Colours::white.withAlpha (0.5f));
        g.setFont (mfont (10.0f, true));
        g.drawText (pl ("dekoder nie gra"), a, Justification::centred);
        return;
    }
    const float bw = jmin (30.0f, a.getWidth() / n);
    auto bars = a.withTrimmedBottom (14.0f).withTrimmedTop (4.0f);
    auto Y = [&] (float db) { return bars.getBottom() - bars.getHeight() * (jlimit (-60.0f, 0.0f, db) + 60.0f) / 60.0f; };
    for (float db : { -6.0f, -20.0f, -40.0f })
    {
        g.setColour (Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine (roundToInt (Y (db)), bars.getX(), bars.getX() + bw * n);
        g.setColour (Colours::white.withAlpha (0.45f));
        g.setFont (mfont (8.0f, true));
        g.drawText (n2 (db, 0), Rectangle<float> (bars.getX() + bw * n + 2.0f, Y (db) - 6.0f, 26.0f, 12.0f), Justification::centredLeft);
    }
    for (int c = 0; c < n; ++c)
    {
        const float x = bars.getX() + c * bw;
        const float lv = outLevel[static_cast<size_t> (c)], hv = outHold[static_cast<size_t> (c)];
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRect (x + 2.0f, bars.getY(), bw - 4.0f, bars.getHeight());
        const Colour col = lv > -1.0f ? kRed : (lv > -12.0f ? kAmber : kGreen);
        g.setColour (col);
        g.fillRect (x + 2.0f, Y (lv), bw - 4.0f, bars.getBottom() - Y (lv));
        g.setColour (Colours::white.withAlpha (0.8f));
        g.drawHorizontalLine (roundToInt (Y (hv)), x + 2.0f, x + bw - 2.0f);
        g.setFont (mfont (8.0f, true));
        g.drawText (names[c], Rectangle<float> (x - 4.0f, bars.getBottom() + 1.0f, bw + 8.0f, 12.0f), Justification::centred);
    }
}

void AmbisonicsPage::drawQuality (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    const auto* q = proc.plannedQuality();
    const auto* d = proc.plannedDecoder();
    const int kind = qualityBox.getSelectedId();
    const String title = kind == 2 ? pl ("SKUPIENIE ENERGII |rE| (1 = jak z jednego głośnika)")
                                   : (kind == 3 ? pl ("BŁĄD KIERUNKU rE [°] (0 = tam, gdzie źródło)") : pl ("ENERGIA ODTWORZENIA [dB] (0 = średnia)"));
    render::drawGlowText (g, title, inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    if (q == nullptr || d == nullptr) return;
    const auto e = equiFrame (inner, -45.0, 90.0);
    if (qualityFor != proc.spatialRevision() || qualityKind != kind)
    {
        qualityFor = proc.spatialRevision();
        qualityKind = kind;
        if (kind == 2) qualityImage = gridImage (q->reLength, 0.4f, 1.0f, false);
        else if (kind == 3) qualityImage = gridImage (q->errorDeg, 0.0f, 30.0f, true);
        else
        {
            std::vector<float> v (q->energyDb);
            qualityImage = gridImage (v, -6.0f, 3.0f, false);
        }
    }
    g.setColour (Colours::black);
    g.fillRect (e.plot);
    {
        // the full grid drawn over -90..90, shown from -45 up
        Equi full = e;
        const float perDeg = e.plot.getHeight() / static_cast<float> (e.elHi - e.elLo);
        full.plot = Rectangle<float> (e.plot.getX(), e.plot.getY(), e.plot.getWidth(), perDeg * 180.0f);
        full.elLo = -90.0;
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (e.plot.toNearestInt());
        drawGrid (g, full, qualityImage);
    }
    // below the ear plane the layouts have no speakers: shaded
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRect (Rectangle<float> (e.plot.getX(), e.Y (0.0), e.plot.getWidth(), e.plot.getBottom() - e.Y (0.0)));
    equiGrid (g, e, th);
    if (const auto* l = layoutOf (proc, *d))
        for (const auto& s : l->speakers)
            if (! s.lfe)
            {
                g.setColour (Colours::white);
                g.drawRect (e.X (s.az) - 4.0f, e.Y (s.el) - 4.0f, 8.0f, 8.0f, 1.2f);
            }
    auto sc = Rectangle<float> (e.plot.getRight() - 120.0f, inner.getY() + 22.0f, 110.0f, 7.0f);
    for (int i = 0; i < 110; ++i)
    {
        g.setColour (heat (kind == 3 ? 1.0f - i / 109.0f : i / 109.0f));
        g.fillRect (sc.getX() + i, sc.getY(), 1.0f, sc.getHeight());
    }
    g.setColour (Colours::white.withAlpha (0.65f));
    g.setFont (mfont (8.5f, true));
    const String lo = kind == 2 ? "0,4" : (kind == 3 ? String::fromUTF8 ("0°") : "-6"), hi = kind == 2 ? "1" : (kind == 3 ? String::fromUTF8 ("30°") : "+3");
    g.drawText (lo, Rectangle<float> (sc.getX() - 34.0f, sc.getY() - 3.0f, 32.0f, 12.0f), Justification::centredRight);
    g.drawText (hi, Rectangle<float> (sc.getRight() + 2.0f, sc.getY() - 3.0f, 30.0f, 12.0f), Justification::centredLeft);
}

void AmbisonicsPage::drawLayout (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    const auto* d = proc.plannedDecoder();
    const auto* q = proc.plannedQuality();
    const auto* l = d != nullptr ? layoutOf (proc, *d) : nullptr;
    render::drawGlowText (g, pl ("UKŁAD Z GÓRY I KOLEJNOŚĆ KANAŁÓW"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    if (l == nullptr || q == nullptr) return;
    auto a = inner.reduced (12.0f, 8.0f).withTrimmedTop (16.0f);
    auto view = a.removeFromLeft (jmin (a.getHeight(), a.getWidth() * 0.42f));
    const float rad = view.getWidth() * 0.5f - 12.0f;
    const auto c = view.getCentre();
    g.setColour (Colours::white.withAlpha (0.2f));
    g.drawEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad, 1.0f);
    g.drawEllipse (c.x - rad * 0.707f, c.y - rad * 0.707f, 2.0f * rad * 0.707f, 2.0f * rad * 0.707f, 0.8f);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.drawEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f, 1.2f);
    g.fillEllipse (c.x - 1.5f, c.y - 8.5f, 3.0f, 3.0f);
    for (int i = 0; i < l->channels(); ++i)
    {
        const auto& s = l->speakers[static_cast<size_t> (i)];
        if (s.lfe) continue;
        const float a2 = static_cast<float> (s.az * MathConstants<double>::pi / 180.0);
        const float rr = rad * static_cast<float> (std::cos (s.el * MathConstants<double>::pi / 180.0));
        const float x = c.x - std::sin (a2) * rr, y = c.y - std::cos (a2) * rr;
        const Colour col = s.el > 1.0 ? kAmber : kGreen;
        g.setColour (col);
        g.fillRect (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
        g.setColour (Colours::black);
        g.setFont (mfont (8.0f, true));
        g.drawText (String (i + 1), Rectangle<float> (x - 6.0f, y - 6.0f, 12.0f, 12.0f), Justification::centred);
    }
    // the channel order and the numbers of the quality
    a.removeFromLeft (10.0f);
    StringArray ls;
    std::vector<Colour> cs;
    String order;
    for (int i = 0; i < l->channels(); ++i) order << String (i + 1) << " " << u8 (l->speakers[static_cast<size_t> (i)].name) << (i + 1 < l->channels() ? "  " : "");
    ls.add (u8 (l->name) + pl (": ") + String (l->channels()) + pl (" kanałów")); cs.push_back (kGreen);
    const auto dim = Colours::white.withAlpha (0.8f);
    const bool flat = d->imaginaryTop;          // a layout in one plane
    ls.add (methodName (d->method) + " " + String (d->effectiveOrder) + pl (". rzędu") + (d->maxRe ? ", max-rE" : "")
            + (d->imaginaryTop ? pl (", zenit wirtualny") : juce::String()) + (d->imaginaryBottom ? pl (", nadir pominięty") : juce::String()));
    cs.push_back (dim);
    if (flat)
    {
        ls.add (pl ("w płaszczyźnie uszu:")); cs.push_back (kGreen);
        ls.add (pl ("  |rE| ") + n2 (q->horizontalMeanRe, 2) + pl (", błąd śr. ") + n2 (q->horizontalMeanErrorDeg, 1) + String::fromUTF8 ("°") + ", maks. " + n2 (q->horizontalMaxErrorDeg, 1) + String::fromUTF8 ("°")); cs.push_back (dim);
        ls.add (pl ("  energia: rozrzut ") + n2 (q->horizontalEnergySpreadDb, 2) + " dB"); cs.push_back (dim);
        ls.add (pl ("bez głośników wysokości góra zlewa się z uszami")); cs.push_back (kAmber);
    }
    else
    {
        ls.add (pl ("górna półsfera:")); cs.push_back (kGreen);
        ls.add (pl ("  |rE| ") + n2 (q->meanRe, 2) + pl (", błąd śr. ") + n2 (q->meanErrorDeg, 1) + String::fromUTF8 ("°") + ", maks. " + n2 (q->maxErrorDeg, 1) + String::fromUTF8 ("°")); cs.push_back (dim);
        ls.add (pl ("  energia: rozrzut ") + n2 (q->energySpreadDb, 2) + " dB"); cs.push_back (dim);
        ls.add (pl ("uszy: błąd śr. ") + n2 (q->horizontalMeanErrorDeg, 1) + String::fromUTF8 ("°") + pl (", rozrzut ") + n2 (q->horizontalEnergySpreadDb, 2) + " dB"); cs.push_back (kGreen);
    }
    lines (g, a.removeFromTop (a.getHeight() - 30.0f), ls, cs, 9.6f);
    g.setColour (Colours::white.withAlpha (0.65f));
    g.setFont (mfont (9.0f, true));
    g.drawFittedText (pl ("Kolejność: ") + order, a.toNearestInt(), Justification::topLeft, 2, 0.8f);
}

void AmbisonicsPage::drawDecoderText (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    StringArray ls;
    std::vector<Colour> cs;
    const auto dim = Colours::white.withAlpha (0.8f);
    ls.add (proc.spatialStatus()); cs.push_back (proc.spatialFallback() ? kAmber : dim);
    if (const auto* b = proc.binauralDecoder())
    {
        ls.add (pl ("słuchawki: ") + String (b->length) + pl (" próbek na kanał i ucho, granica rzędu ") + n2 (b->crossoverHz, 0) + " Hz");
        cs.push_back (dim);
        ls.add (pl ("korekcja pola rozproszonego do ") + n2 (b->maxEqDb, 1) + pl (" dB, głośność ") + sgn (b->gainDb, 1) + " dB, splot 128 / " + String (2 * am::channelsFor (b->order)) + pl (" filtrów"));
        cs.push_back (dim);
        if (proc.spatialOptions().hrir == 0 || proc.spatialFallback()) { ls.add (pl ("Model głowy nie ma małżowiny: przód / tył i góra tylko z cienia głowy. Plik SOFA daje pełny obraz.")); cs.push_back (kAmber.withAlpha (0.85f)); }
    }
    if (proc.immersiveRouting()) { ls.add (pl ("Standalone gra scenę przez cały system z IMMERSIVE LAB (") + u8 (proc.immersivePlayLayout()->name) + pl ("); mapy jakości pokazują układ wybrany powyżej.")); cs.push_back (kCyan.withAlpha (0.85f)); }
    else if (proc.ambisonicBusOrder() == 0) { ls.add (pl ("Ta szyna nie jest Ambisonics: mapy jakości pokazują wybrany układ, scena gra w stereo / na słuchawkach.")); cs.push_back (Colours::white.withAlpha (0.6f)); }
    auto a = inner.reduced (10.0f, 6.0f);
    for (int i = 0; i < ls.size(); ++i)
    {
        g.setColour (cs[static_cast<size_t> (i)]);
        g.setFont (mfont (9.5f, true));
        const float h = ls[i].length() > 70 ? 26.0f : 14.0f;
        g.drawFittedText (ls[i], a.removeFromTop (h).toNearestInt(), Justification::topLeft, 2, 0.85f);
    }
}

void AmbisonicsPage::paint (Graphics& g)
{
    const int t = proc.spatialTargetNow();
    plate (g, col1, th, pl ("SCENA"), proc.sceneAudition.load() ? kAmber : (proc.ambisonicBusOrder() > 0 ? kGreen : kGrey), 91);
    plate (g, col2, th, pl ("MAPA SCENY I OBRÓT"), sceneValid ? kCyan : kGrey, 92);
    plate (g, col3, th, pl ("DEKODER"), t >= 0 ? kGreen : kGrey, 93);
    label (g, formatLabel, th, pl ("FORMAT"));
    label (g, sourceLabel, th, pl ("ŹRÓDŁO"));
    label (g, kindLabel, th, pl ("SCENA"));
    label (g, azLabel, th, pl ("AZYMUT"));
    label (g, elLabel, th, pl ("WYSOKOŚĆ"));
    label (g, levelLabel, th, pl ("POZIOM W"));
    label (g, orderLabel, th, pl ("RZĄD"));
    label (g, fileLabel, th, pl ("PLIK"));
    label (g, yawLabel, th, "YAW");
    label (g, pitchLabel, th, "PITCH");
    label (g, rollLabel, th, "ROLL");
    label (g, targetLabel, th, pl ("CEL"));
    label (g, layoutLabel, th, pl ("UKŁAD"));
    label (g, methodLabel, th, pl ("METODA"));
    label (g, hrirLabel, th, "HRTF");
    label (g, qualityLabel, th, pl ("MAPA"));
    drawStatus (g, statusArea.toFloat());
    drawMap (g, mapArea.toFloat());
    drawReadouts (g, readArea.toFloat());
    drawQuality (g, qualityArea.toFloat());
    drawLayout (g, layoutArea.toFloat());
    drawDecoderText (g, decoderText.toFloat());
}

//==============================================================================
SpatialLabPage::SpatialLabPage (MateoProcessor& p) : proc (p), ambisonics (p), immersive (p), objects (p)
{
    tabs.addTab (pl ("AMBISONICS  ·  SCENA I DEKODER"), Colours::transparentBlack, &ambisonics, false);
    tabs.addTab (pl ("IMMERSIVE LAB  ·  KALIBRACJA"), Colours::transparentBlack, &immersive, false);
    tabs.addTab (pl ("OBIEKTY / ADM  ·  PROGRAM"), Colours::transparentBlack, &objects, false);
    tabs.setTabBarDepth (28);
    tabs.getTabbedButtonBar().getProperties().set ("wide", true);
    tabs.setCurrentTabIndex (jlimit (0, 2, static_cast<int> (proc.uiState.getProperty ("spTab", 0))));
    tabs.getTabbedButtonBar().addChangeListener (&tabListener);
    tabListener.onChange = [this] { proc.uiState.setProperty ("spTab", tabs.getCurrentTabIndex(), nullptr); };
    addAndMakeVisible (tabs);
}

SpatialLabPage::~SpatialLabPage() { tabs.getTabbedButtonBar().removeChangeListener (&tabListener); }

void SpatialLabPage::refresh (engine::AnalogEngine& e)
{
    if (auto* pg = dynamic_cast<Page*> (tabs.getCurrentContentComponent())) pg->refresh (e);
}

void SpatialLabPage::themeChanged() { ambisonics.setTheme (th); immersive.setTheme (th); objects.setTheme (th); }

void SpatialLabPage::resized() { tabs.setBounds (getLocalBounds()); }

} // namespace mateo::gui
