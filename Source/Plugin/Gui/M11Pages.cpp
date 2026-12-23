// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA, etap M11: SPATIAL LAB → OBIEKTY / ADM
// An ADM BWF programme (ITU-R BS.2076 / BS.2088): what it holds, where every object and channel is now
// (azimuth x elevation map with the last two seconds as a trail, the room seen from above), mute and
// solo per channel, the transport, and how it is rendered (straight to the speakers of the system, or
// through Ambisonics 3rd order to the headphones, the stereo pair or a DAW Ambisonics bus).
#include <algorithm>   // GCC 15: no longer included indirectly
#include "Pages.h"
#include "../PluginProcessor.h"

#include <cmath>

namespace mateo::gui
{

using namespace juce;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8), kGrey (0xff9aa0a8), kCyan (0xff3ee6e0), kViolet (0xffb68cff);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }
    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String deg (double v) { return n2 (v, 0) + String::fromUTF8 ("°"); }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }
    String clock (double s)
    {
        s = std::max (0.0, s);
        const int m = static_cast<int> (s / 60.0);
        return String (m) + ":" + String (s - m * 60.0, 1).replaceCharacter ('.', ',').paddedLeft ('0', 4);
    }
    Colour typeColour (adm::Type t)
    {
        switch (t)
        {
            case adm::Type::Objects: return kAmber;
            case adm::Type::DirectSpeakers: return kBlue;
            case adm::Type::HOA: return kViolet;
            default: return kGrey;
        }
    }
    // lines wrapped to the width of the window
    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, const std::vector<Colour>& cs, float size = 10.0f)
    {
        const float lh = size + 5.0f;
        const auto f = mfont (size, true);
        for (int i = 0; i < ls.size(); ++i)
        {
            const auto c = cs[static_cast<size_t> (jmin (i, static_cast<int> (cs.size()) - 1))];
            String line;
            auto flush = [&] { if (r.getHeight() >= lh * 0.8f && line.isNotEmpty()) render::drawGlowText (g, line, r.removeFromTop (lh), f, c, Justification::centredLeft, 0.4f); line.clear(); };
            for (const auto& w : StringArray::fromTokens (ls[i], " ", ""))
            {
                const String next = line.isEmpty() ? w : line + " " + w;
                if (line.isNotEmpty() && GlyphArrangement::getStringWidth (f, next) > r.getWidth()) { flush(); line = "   " + w; }
                else line = next;
            }
            flush();
            if (r.getHeight() < lh * 0.8f) break;
        }
    }
    constexpr int kRowH = 19;
}

ObjectsPage::ObjectsPage (MateoProcessor& p) : proc (p)
{
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Plik ADM BWF (ITU-R BS.2076 / BS.2088): WAV / BW64 / RF64 z blokami axml i chna"), proc.admFilePath(), "*.wav;*.bw64;*.rf64");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            proc.loadAdmFile (f);
            auto o = proc.spatialOptions();
            o.sceneSource = 2;
            proc.setSpatialOptions (o);
            msg = pl ("Wczytywanie ") + f.getFileName() + " ...";
            msgColour = kBlue;
        });
    };
    saveBtn.onClick = [this]
    {
        const auto start = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("mateo_scena_adm.wav");
        chooser = std::make_unique<FileChooser> (pl ("Zapisz scenę testową jako ADM BWF"), start, "*.wav");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == File()) return;
            if (! f.hasFileExtension ("wav")) f = f.withFileExtension ("wav");
            String err;
            if (proc.writeAdmTestScene (f, err))
            {
                msg = pl ("Zapisano ") + f.getFileName() + pl (" (16 s, 7 ścieżek, 24 bit) - wczytuję.");
                msgColour = kGreen;
                proc.loadAdmFile (f);
                auto o = proc.spatialOptions();
                o.sceneSource = 2;
                proc.setSpatialOptions (o);
            }
            else { msg = pl ("Nie zapisano: ") + err; msgColour = kRed; }
        });
    };
    saveBtn.setTooltip (pl ("Program 16 s: łoże 2.0 i LFE, obiekt krążący, przelot nad głową, skoki między narożnikami, szeroki obiekt z tyłu"));
    clearBtn.onClick = [this] { proc.clearAdmFile(); msg.clear(); };
    playBtn.onClick = [this] { proc.setAdmPlaying (! proc.admPlaying()); };
    startBtn.onClick = [this] { proc.admSeek (0.0); };
    unsoloBtn.onClick = [this]
    {
        if (const auto* d = proc.admDocument())
            for (size_t k = 0; k < d->channels.size(); ++k) proc.setAdmFlags (static_cast<int> (k), 0);
    };
    auditionBtn.onClick = [this]
    {
        if (updating) return;
        auto o = proc.spatialOptions();
        o.sceneSource = 2;
        proc.setSpatialOptions (o);
        proc.sceneAudition = auditionBtn.getToggleState();
    };
    directBtn.setTooltip (pl ("Standalone przez cały system: obiekty panoramowane VBAP prosto na głośniki (zamiast dekodowania Ambisonics)"));
    directBtn.onClick = [this] { if (! updating) apply(); };
    loopBtn.onClick = [this] { if (! updating) apply(); };
    seek.setSliderStyle (Slider::LinearHorizontal);
    seek.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    seek.setRange (0.0, 1.0, 0.0);
    seek.onDragEnd = [this] { proc.admSeek (seek.getValue()); };
    seek.onValueChange = [this] { if (! updating && ! seek.isMouseButtonDown()) proc.admSeek (seek.getValue()); };
    for (Component* c : std::initializer_list<Component*> { &loadBtn, &saveBtn, &clearBtn, &playBtn, &startBtn, &unsoloBtn, &auditionBtn, &directBtn, &loopBtn, &seek })
        addAndMakeVisible (c);
    listView.setViewedComponent (&list, false);
    listView.setScrollBarsShown (true, false);
    addAndMakeVisible (listView);
}

ObjectsPage::~ObjectsPage() = default;

void ObjectsPage::themeChanged()
{
    for (auto* b : { &auditionBtn, &directBtn, &loopBtn })
    {
        b->setColour (ToggleButton::tickColourId, kGreen);
        b->setColour (ToggleButton::textColourId, th.text);
    }
    loadBtn.setColour (TextButton::buttonColourId, Colour (0xff1d5fa8));
    loadBtn.setColour (TextButton::textColourOffId, Colours::white);
    saveBtn.setColour (TextButton::buttonColourId, Colour (0xff6a3fb0));
    saveBtn.setColour (TextButton::textColourOffId, Colours::white);
    playBtn.setColour (TextButton::buttonColourId, Colour (0xff1f7a3e));
    playBtn.setColour (TextButton::textColourOffId, Colours::white);
}

void ObjectsPage::apply()
{
    auto o = proc.spatialOptions();
    o.admDirect = directBtn.getToggleState();
    o.admLoop = loopBtn.getToggleState();
    proc.setSpatialOptions (o);
}

const mateo::ambi::Layout* ObjectsPage::shownLayout() const
{
    if (proc.immersiveRouting()) return proc.immersivePlayLayout();
    return proc.spatialLayout();
}

void ObjectsPage::refresh (engine::AnalogEngine&)
{
    const auto* d = proc.admDocument();
    const auto o = proc.spatialOptions();
    {
        const ScopedValueSetter<bool> sv (updating, true);
        auditionBtn.setButtonText (proc.ambisonicBusOrder() > 0 ? pl ("PROGRAM ADM ZAMIAST WEJŚCIA (MONITOR)") : pl ("ODSŁUCH PROGRAMU ADM"));
        auditionBtn.setToggleState (proc.sceneAudition.load() && o.sceneSource == 2, dontSendNotification);
        directBtn.setToggleState (o.admDirect, dontSendNotification);
        loopBtn.setToggleState (o.admLoop, dontSendNotification);
        const double len = proc.admLengthSeconds();
        if (len > 0.0 && seek.getMaximum() != len) seek.setRange (0.0, len, 0.0);
        now = proc.admPositionSeconds();
        if (! seek.isMouseButtonDown()) seek.setValue (now, dontSendNotification);
    }
    directBtn.setEnabled (proc.speakerRouting());
    for (Component* c : std::initializer_list<Component*> { &clearBtn, &playBtn, &startBtn, &seek, &unsoloBtn, &auditionBtn })
        c->setEnabled (d != nullptr);
    loadBtn.setEnabled (! proc.admBusy());
    playBtn.setButtonText (proc.admPlaying() ? pl ("PAUZA") : pl ("GRAJ"));
    if (d != shownDoc)
    {
        shownDoc = d;
        list.setSize (jmax (10, listView.getWidth() - listView.getScrollBarThickness()), jmax (kRowH, (d != nullptr ? static_cast<int> (d->channels.size()) : 0) * kRowH + 4));
        if (d != nullptr) { msg = pl ("Program wczytany."); msgColour = kGreen; }
    }
    if (proc.admBusy()) { msg = pl ("Wczytywanie ..."); msgColour = kBlue; }
    list.repaint();
    repaint();
}

void ObjectsPage::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    col1 = r.removeFromLeft (roundToInt (r.getWidth() * 0.24f));
    r.removeFromLeft (10);
    col2 = r.removeFromLeft (roundToInt (r.getWidth() * 0.43f));
    r.removeFromLeft (10);
    col3 = r;
    {
        auto b = col1.reduced (16, 28);
        loadBtn.setBounds (b.removeFromTop (30));
        b.removeFromTop (5);
        saveBtn.setBounds (b.removeFromTop (26));
        b.removeFromTop (5);
        auditionBtn.setBounds (b.removeFromTop (22));
        b.removeFromTop (2);
        directBtn.setBounds (b.removeFromTop (22));
        b.removeFromTop (2);
        auto lr = b.removeFromTop (22);
        clearBtn.setBounds (lr.removeFromRight (70));
        loopBtn.setBounds (lr);
        b.removeFromTop (8);
        renderArea = b.removeFromBottom (jmin (170, b.getHeight() / 2));
        b.removeFromBottom (6);
        infoArea = b;
    }
    {
        auto b = col2.reduced (16, 28);
        auto t = b.removeFromBottom (28);
        startBtn.setBounds (t.removeFromLeft (40).reduced (0, 2));
        t.removeFromLeft (4);
        playBtn.setBounds (t.removeFromLeft (80).reduced (0, 2));
        t.removeFromLeft (8);
        unsoloBtn.setBounds (t.removeFromRight (110).reduced (0, 2));
        t.removeFromRight (8);
        timeArea = t;
        b.removeFromBottom (2);
        seek.setBounds (b.removeFromBottom (22));
        b.removeFromBottom (6);
        headArea = b.removeFromTop (16);
        listView.setBounds (b);
        list.setSize (jmax (10, b.getWidth() - listView.getScrollBarThickness()), jmax (list.getHeight(), kRowH));
    }
    {
        auto b = col3.reduced (16, 28);
        mapArea = b.removeFromTop (roundToInt (b.getHeight() * 0.52f));
        b.removeFromTop (8);
        roomArea = b;
    }
}

void ObjectsPage::paint (Graphics& g)
{
    const auto* d = proc.admDocument();
    plate (g, col1, th, pl ("PLIK ADM BWF  ·  PROGRAM"), d != nullptr ? kGreen : (proc.admBusy() ? kAmber : kGrey), 51);
    plate (g, col2, th, pl ("OBIEKTY I KANAŁY  ·  ITU-R BS.2076"), d != nullptr && proc.admPlaying() ? kAmber : kGrey, 52);
    plate (g, col3, th, pl ("GDZIE SĄ TERAZ"), proc.sceneAudition.load() && proc.spatialOptions().sceneSource == 2 ? kCyan : kGrey, 53);
    drawInfo (g, infoArea.toFloat());
    drawRender (g, renderArea.toFloat());
    // the head of the list
    {
        g.setFont (mfont (9.5f, true));
        g.setColour (th.text.withAlpha (0.75f));
        auto h = headArea.toFloat();
        const float w = h.getWidth();
        const char* heads[] = { "ŚC.", "NAZWA", "TYP", "AZ / EL TERAZ", "POZIOM", "ROZCIĄGŁ.", "M  S" };
        const float xs[] = { 0.0f, 0.06f, 0.37f, 0.48f, 0.66f, 0.77f, 0.905f };
        for (int i = 0; i < 7; ++i) g.drawText (pl (heads[i]), Rectangle<float> (h.getX() + xs[i] * w, h.getY(), w * 0.2f, h.getHeight()), Justification::centredLeft);
    }
    if (d == nullptr)
    {
        auto lr = listView.getBounds().toFloat();
        g.setColour (th.text.withAlpha (0.6f));
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (pl ("Wczytaj plik ADM BWF (np. eksport ADM z Cubase / Nuendo albo z renderera Dolby Atmos)\nlub zapisz i wczytaj scenę testową Mateo."), lr.reduced (20.0f).toNearestInt(), Justification::centred, 4);
    }
    g.setColour (th.text.withAlpha (0.85f));
    g.setFont (mfont (11.0f, true));
    g.drawText (clock (now) + " / " + clock (proc.admLengthSeconds()), timeArea, Justification::centred);
    drawMap (g, mapArea.toFloat());
    drawRoom (g, roomArea.toFloat());
}

void ObjectsPage::drawInfo (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue).reduced (10.0f, 6.0f);
    StringArray ls;
    std::vector<Colour> cs;
    if (msg.isNotEmpty()) { ls.add (msg); cs.push_back (msgColour); }
    const auto status = proc.admStatus();
    const auto* d = proc.admDocument();
    const auto* info = proc.admInfo();
    if (d == nullptr && status.isNotEmpty() && ! proc.admBusy()) { ls.add (status); cs.push_back (kRed); }
    if (d != nullptr && info != nullptr)
    {
        ls.add (proc.admFilePath().getFileName());
        cs.push_back (kBlue);
        if (! d->programmes.empty())
        {
            const auto& pr = d->programmes[static_cast<size_t> (d->programme)];
            ls.add (pl ("Program: ") + u8 (pr.name) + (d->programmes.size() > 1 ? pl (" (1 z ") + String (static_cast<int> (d->programmes.size())) + ")" : String()));
            cs.push_back (kCyan);
            if (! pr.contentNames.empty())
            {
                String c;
                for (const auto& n : pr.contentNames) c += (c.isEmpty() ? "" : ", ") + u8 (n);
                ls.add (pl ("Zawartość: ") + c);
                cs.push_back (kGrey);
            }
            if (! std::isnan (pr.loudness))
            {
                ls.add (pl ("Głośność z pliku: ") + n2 (pr.loudness, 1) + " LUFS" + (std::isnan (pr.truePeak) ? String() : ", TP " + n2 (pr.truePeak, 1) + " dBTP")
                        + (std::isnan (pr.range) ? String() : ", LRA " + n2 (pr.range, 1) + " LU"));
                cs.push_back (kAmber);
            }
        }
        else { ls.add (pl ("Bez audioProgramme: grają obiekty najwyższego poziomu")); cs.push_back (kAmber); }
        ls.add (String (d->objectsCount) + pl (" obiektów, ") + String (d->speakersCount) + pl (" kanałów głośników, ") + String (d->hoaCount) + " HOA"
                + (d->unsupportedCount > 0 ? ", " + String (d->unsupportedCount) + pl (" nieobsługiwanych") : String()));
        cs.push_back (kGreen);
        ls.add (String (info->channels) + pl (" ścieżek, ") + String (roundToInt (info->fs)) + " Hz, " + String (info->bits) + (info->isFloat ? " bit float, " : " bit, ")
                + info->container + ", " + n2 (info->seconds(), 1) + " s");
        cs.push_back (kGrey);
        for (const auto& w : d->warnings) { ls.add (u8 (w)); cs.push_back (kAmber); }
    }
    else if (proc.admBusy()) { ls.add (pl ("Czytanie axml i chna ...")); cs.push_back (kBlue); }
    lines (g, inner, ls, cs, 10.0f);
}

void ObjectsPage::drawRender (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kCyan).reduced (10.0f, 6.0f);
    StringArray ls;
    std::vector<Colour> cs;
    const bool on = proc.sceneAudition.load() && proc.spatialOptions().sceneSource == 2;
    ls.add (on ? pl ("GRA: ") + proc.admRenderInfo() : pl ("Odsłuch programu wyłączony"));
    cs.push_back (on ? (proc.admDirectActive() ? kGreen : kCyan) : kGrey);
    if (on && proc.monitorState.headphones.load()) { ls.add (pl ("Słuchawki: dekoder binauralny SPATIAL LAB (MagLS) i korekcja z HEADPHONE LAB")); cs.push_back (kCyan); }
    if (proc.admDocument() != nullptr)
    {
        ls.add (pl ("Strumień z dysku: ") + (proc.admFinished() ? pl ("koniec programu") : (proc.admPlaying() ? pl ("gra") : pl ("pauza")))
                + pl (", niedobory: ") + String (proc.admUnderruns()));
        cs.push_back (proc.admUnderruns() > 0 ? kAmber : kGrey);
    }
    ls.add (pl ("Tylko MONITOR / Standalone: w MIX i przy eksporcie program nie gra."));
    cs.push_back (kGrey);
    lines (g, inner, ls, cs, 10.0f);
}

void ObjectsPage::List::paint (Graphics& g)
{
    const auto* d = owner.proc.admDocument();
    if (d == nullptr) return;
    const float w = static_cast<float> (getWidth());
    const float xs[] = { 0.0f, 0.06f, 0.37f, 0.48f, 0.66f, 0.77f, 0.905f };
    for (size_t k = 0; k < d->channels.size(); ++k)
    {
        const auto& c = d->channels[k];
        const Rectangle<float> row (0.0f, static_cast<float> (k * kRowH), w, static_cast<float> (kRowH));
        if (k % 2 == 1) { g.setColour (Colours::white.withAlpha (0.04f)); g.fillRect (row); }
        auto cell = [&] (int i, float span) { return Rectangle<float> (row.getX() + xs[i] * w, row.getY(), w * span, row.getHeight()); };
        double az = 0.0, el = 0.0, wd = 0.0, ht = 0.0, gain = 0.0;
        const bool active = adm::positionAt (c, owner.now, az, el, wd, ht, gain);
        const auto col = c.playable ? typeColour (c.type) : kGrey;
        g.setColour (col.withAlpha (active ? 1.0f : 0.35f));
        g.fillEllipse (row.getX() + 2.0f, row.getCentreY() - 3.5f, 7.0f, 7.0f);
        g.setFont (mfont (10.0f, true));
        g.setColour (owner.th.text.withAlpha (0.9f));
        g.drawText (String (c.track + 1), cell (0, 0.06f).withTrimmedLeft (12.0f), Justification::centredLeft);
        String name = u8 (c.objectName);
        if (c.type == adm::Type::DirectSpeakers || c.type == adm::Type::HOA) name += ": " + u8 (c.channelName);
        if (! c.blocks.empty() && ! c.blocks[0].speakerLabel.empty()) name += " (" + u8 (c.blocks[0].speakerLabel) + ")";
        g.drawText (name, cell (1, 0.33f), Justification::centredLeft, true);
        g.setColour (col);
        const String typ = c.type == adm::Type::DirectSpeakers ? pl ("kanał") : pl (adm::typeName (c.type));
        g.drawText (typ + (c.commonDefinition ? pl (" *") : String()), cell (2, 0.11f), Justification::centredLeft, true);
        g.setColour (owner.th.text.withAlpha (active ? 0.95f : 0.4f));
        if (! c.playable) { g.setColour (kRed.withAlpha (0.9f)); g.drawText (u8 (c.note), cell (3, 0.42f), Justification::centredLeft, true); }
        else
        {
            if (c.type == adm::Type::HOA) g.drawText (pl ("rząd ") + String (c.blocks[0].order) + ", m " + String (c.blocks[0].degree), cell (3, 0.17f), Justification::centredLeft);
            else g.drawText (active ? deg (az) + " / " + deg (el) : String::fromUTF8 ("—"), cell (3, 0.17f), Justification::centredLeft);
            g.drawText (active && gain > 0.0 ? n2 (20.0 * std::log10 (gain), 1) + " dB" : String::fromUTF8 ("—"), cell (4, 0.1f), Justification::centredLeft);
            g.drawText (c.type == adm::Type::Objects && active ? (wd > 0.0 || ht > 0.0 ? deg (wd) + "x" + deg (ht) : String ("0")) : String::fromUTF8 ("—"), cell (5, 0.1f), Justification::centredLeft);
        }
        // mute / solo
        const auto f = owner.proc.admFlags (static_cast<int> (k));
        auto box = [&] (float x, bool lit, Colour on, const char* t)
        {
            const Rectangle<float> b (row.getX() + x * w, row.getY() + 2.0f, 18.0f, row.getHeight() - 4.0f);
            g.setColour (lit ? on : Colours::white.withAlpha (0.12f));
            g.fillRoundedRectangle (b, 3.0f);
            g.setColour (lit ? Colours::black : owner.th.text.withAlpha (0.7f));
            g.setFont (mfont (9.5f, true));
            g.drawText (t, b, Justification::centred);
        };
        if (c.playable)
        {
            box (0.905f, (f & obj::Renderer::kMute) != 0, kRed, "M");
            box (0.95f, (f & obj::Renderer::kSolo) != 0, kAmber, "S");
        }
        if (c.playable && ! c.note.empty())
        {
            g.setColour (kAmber.withAlpha (0.8f));
            g.fillEllipse (row.getX() + xs[2] * w - 9.0f, row.getCentreY() - 2.5f, 5.0f, 5.0f);
        }
    }
}

void ObjectsPage::List::mouseDown (const MouseEvent& e)
{
    const auto* d = owner.proc.admDocument();
    if (d == nullptr) return;
    const int k = e.y / kRowH;
    if (k < 0 || k >= static_cast<int> (d->channels.size()) || ! d->channels[static_cast<size_t> (k)].playable) return;
    const float x = static_cast<float> (e.x) / static_cast<float> (getWidth());
    auto f = owner.proc.admFlags (k);
    if (x >= 0.905f && x < 0.95f) f ^= obj::Renderer::kMute;
    else if (x >= 0.95f) f ^= obj::Renderer::kSolo;
    else return;
    owner.proc.setAdmFlags (k, f);
    repaint();
}

void ObjectsPage::drawMap (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    auto plot = inner.reduced (36.0f, 14.0f).withTrimmedBottom (10.0f).withTrimmedTop (8.0f);
    auto X = [&plot] (double az) { return plot.getCentreX() - plot.getWidth() * static_cast<float> (az / 360.0); };
    auto Y = [&plot] (double el) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((el + 30.0) / 120.0); };
    g.setFont (mfont (9.0f, true));
    for (int az = -180; az <= 180; az += 45)
    {
        g.setColour (Colours::white.withAlpha (az == 0 ? 0.3f : 0.12f));
        g.drawVerticalLine (roundToInt (X (az)), plot.getY(), plot.getBottom());
    }
    for (int el = -30; el <= 90; el += 30)
    {
        g.setColour (Colours::white.withAlpha (el == 0 ? 0.3f : 0.12f));
        g.drawHorizontalLine (roundToInt (Y (el)), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawText (deg (el), Rectangle<float> (plot.getX() - 34.0f, Y (el) - 6.0f, 30.0f, 12.0f), Justification::centredRight);
    }
    const std::pair<int, const char*> names[] = { { 180, "TYŁ" }, { 90, "LEWO" }, { 0, "PRZÓD" }, { -90, "PRAWO" }, { -180, "TYŁ" } };
    for (const auto& n : names)
    {
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawText (String::fromUTF8 (n.second), Rectangle<float> (X (n.first) - 30.0f, plot.getBottom() + 2.0f, 60.0f, 12.0f), Justification::centred);
    }
    if (const auto* lay = shownLayout())
        for (const auto& s : lay->speakers)
        {
            if (s.lfe) continue;
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawRect (X (s.az) - 4.0f, Y (s.el) - 4.0f, 8.0f, 8.0f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.35f));
            g.drawText (u8 (s.name), Rectangle<float> (X (s.az) - 20.0f, Y (s.el) + 4.0f, 40.0f, 10.0f), Justification::centred);
        }
    const auto* d = proc.admDocument();
    std::vector<Rectangle<float>> labels;                 // labels of sources at the same place go one under another
    auto freeSpot = [&labels] (Rectangle<float> r)
    {
        for (int tries = 0; tries < 4; ++tries)
        {
            bool hit = false;
            for (const auto& l : labels) hit = hit || l.intersects (r);
            if (! hit) break;
            r = r.translated (0.0f, 12.0f);
        }
        labels.push_back (r);
        return r;
    };
    if (d != nullptr)
    {
        for (size_t k = 0; k < d->channels.size(); ++k)
        {
            const auto& c = d->channels[k];
            if (c.type == adm::Type::HOA || ! c.playable) continue;
            const auto f = proc.admFlags (static_cast<int> (k));
            const bool silenced = (f & obj::Renderer::kMute) != 0;
            const auto col = typeColour (c.type).withMultipliedAlpha (silenced ? 0.3f : 1.0f);
            // the trail: the last two seconds
            if (c.type == adm::Type::Objects)
            {
                double pa = 0.0, pe = 0.0, w = 0.0, h = 0.0, gn = 0.0;
                bool have = false;
                for (int s = 20; s >= 0; --s)
                {
                    double a = 0.0, e = 0.0;
                    if (! adm::positionAt (c, now - s * 0.1, a, e, w, h, gn)) { have = false; continue; }
                    // a jump (jumpPosition) or the way over the zenith is not drawn as a line
                    const auto v0 = ambi::direction (pa, pe), v1 = ambi::direction (a, e);
                    const double step = std::acos (std::clamp (v0.x * v1.x + v0.y * v1.y + v0.z * v1.z, -1.0, 1.0)) * 180.0 / MathConstants<double>::pi;
                    if (have && std::abs (a - pa) < 180.0 && step < 20.0)
                    {
                        g.setColour (col.withAlpha (0.08f + 0.5f * static_cast<float> (20 - s) / 20.0f));
                        g.drawLine (X (pa), Y (pe), X (a), Y (e), 2.0f);
                    }
                    pa = a; pe = e; have = true;
                }
            }
            double az = 0.0, el = 0.0, w = 0.0, h = 0.0, gn = 0.0;
            if (! adm::positionAt (c, now, az, el, w, h, gn)) continue;
            if (c.blocks[0].lfe) continue;
            if (w > 0.0 || h > 0.0)
            {
                const float rw = plot.getWidth() * static_cast<float> (w / 360.0), rh = plot.getHeight() * static_cast<float> (h / 120.0);
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (plot.toNearestInt());
                g.setColour (col.withAlpha (0.18f));
                for (double wrap : { 0.0, 360.0, -360.0 })        // the extent crosses the back (+-180 degrees)
                    g.fillRoundedRectangle (Rectangle<float> (X (az + wrap) - rw * 0.5f, Y (el) - rh * 0.5f, std::max (rw, 4.0f), std::max (rh, 4.0f)), 4.0f);
            }
            g.setColour (col);
            if (c.type == adm::Type::DirectSpeakers) g.fillRect (X (az) - 3.5f, Y (el) - 3.5f, 7.0f, 7.0f);
            else g.fillEllipse (X (az) - 5.0f, Y (el) - 5.0f, 10.0f, 10.0f);
            const auto label = c.type == adm::Type::DirectSpeakers ? u8 (c.channelName) : u8 (c.objectName);
            const auto spot = freeSpot (Rectangle<float> (X (az) + 7.0f, Y (el) - 13.0f, GlyphArrangement::getStringWidth (mfont (9.5f, true), label) + 4.0f, 12.0f));
            render::drawGlowText (g, label, spot, mfont (9.5f, true), col, Justification::centredLeft, 0.4f);
        }
    }
    g.setColour (Colours::white.withAlpha (0.6f));
    g.setFont (mfont (9.0f, true));
    g.drawText (pl ("● obiekt (ślad: 2 s)   ■ kanał głośnika   □ głośniki: ") + (shownLayout() != nullptr ? u8 (shownLayout()->name) : String()),
                inner.reduced (10.0f, 3.0f).removeFromTop (12.0f), Justification::centredLeft);
}

void ObjectsPage::drawRoom (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    auto area = inner.reduced (12.0f, 18.0f);
    const float side = std::min (area.getWidth(), area.getHeight());
    const auto sq = Rectangle<float> (side, side).withCentre (area.getCentre().translated (0.0f, 6.0f));
    g.setColour (Colours::white.withAlpha (0.25f));
    g.drawRect (sq, 1.0f);
    g.setColour (Colours::white.withAlpha (0.1f));
    g.drawLine (sq.getCentreX(), sq.getY(), sq.getCentreX(), sq.getBottom(), 1.0f);
    g.drawLine (sq.getX(), sq.getCentreY(), sq.getRight(), sq.getCentreY(), 1.0f);
    auto P = [&sq] (double x, double y) { return Point<float> (sq.getCentreX() + static_cast<float> (x) * sq.getWidth() * 0.5f, sq.getCentreY() - static_cast<float> (y) * sq.getHeight() * 0.5f); };
    g.setFont (mfont (9.0f, true));
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawText (pl ("PRZÓD"), Rectangle<float> (sq.getCentreX() - 30.0f, sq.getY() - 13.0f, 60.0f, 12.0f), Justification::centred);
    g.drawText (pl ("POKÓJ Z GÓRY (współrzędne ADM X / Y, jasność = wysokość)"), inner.reduced (10.0f, 3.0f).removeFromTop (12.0f), Justification::centredLeft);
    if (const auto* lay = shownLayout())
        for (const auto& s : lay->speakers)
        {
            if (s.lfe) continue;
            double x = 0.0, y = 0.0, z = 0.0;
            adm::polarToCart (s.az, s.el, 1.0, x, y, z);
            const auto p = P (x, y);
            g.setColour (Colours::white.withAlpha (s.el > 20.0 ? 0.35f : 0.55f));
            g.drawRect (p.x - 4.0f, p.y - 4.0f, 8.0f, 8.0f, 1.0f);
        }
    const auto* d = proc.admDocument();
    if (d == nullptr) return;
    std::vector<Rectangle<float>> labels;
    for (size_t k = 0; k < d->channels.size(); ++k)
    {
        const auto& c = d->channels[k];
        if (c.type == adm::Type::HOA || ! c.playable || c.blocks[0].lfe) continue;
        double az = 0.0, el = 0.0, w = 0.0, h = 0.0, gn = 0.0;
        if (! adm::positionAt (c, now, az, el, w, h, gn)) continue;
        double x = 0.0, y = 0.0, z = 0.0;
        const auto& b0 = c.blocks[0];
        const double dist = b0.cartesian ? 1.0 : std::clamp (b0.dist, 0.1, 1.0);
        adm::polarToCart (az, el, dist, x, y, z);
        const auto p = P (std::clamp (x, -1.0, 1.0), std::clamp (y, -1.0, 1.0));
        const auto col = typeColour (c.type).withMultipliedBrightness (0.6f + 0.4f * static_cast<float> (std::clamp ((el + 30.0) / 120.0, 0.0, 1.0)));
        const float rad = 5.0f + static_cast<float> (std::min (w, 180.0) / 180.0) * side * 0.15f;
        g.setColour (col.withAlpha (0.2f));
        g.fillEllipse (p.x - rad, p.y - rad, 2.0f * rad, 2.0f * rad);
        g.setColour (col);
        g.fillEllipse (p.x - 4.5f, p.y - 4.5f, 9.0f, 9.0f);
        const auto label = c.type == adm::Type::DirectSpeakers ? u8 (c.channelName) : u8 (c.objectName);
        auto spot = Rectangle<float> (p.x + 6.0f, p.y - 12.0f, GlyphArrangement::getStringWidth (mfont (9.0f, true), label) + 4.0f, 11.0f);
        for (int tries = 0; tries < 4; ++tries)
        {
            bool hit = false;
            for (const auto& l : labels) hit = hit || l.intersects (spot);
            if (! hit) break;
            spot = spot.translated (0.0f, -12.0f);
        }
        labels.push_back (spot);
        g.drawText (label, spot, Justification::centredLeft);
    }
}

} // namespace mateo::gui
