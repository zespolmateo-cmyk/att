// M∞ Mateo Infinity Pro - MASZYNA POMIAROWA, etap M7: HEADPHONE LAB and ANALYZER LAB
#include "Pages.h"
#include "../PluginProcessor.h"
#include "../HeadphoneProfiles.h"

#include <algorithm>
#include <cmath>

namespace mateo::gui
{

using namespace juce;
namespace an = mateo::analysis;
namespace sp = mateo::spatial;

namespace
{
    const Colour kBlue (0xff2aa6ff), kAmber (0xffffb02a), kGreen (0xff2ee860), kRed (0xffff4a3a), kPink (0xffff6aa8), kGrey (0xff9aa0a8);

    void plate (Graphics& g, Rectangle<int> r, const Theme& th, const String& title, Colour led, int seed)
    {
        const auto rf = r.toFloat();
        render::drawFaceplate (g, rf, th, seed, true, 6.0f);
        auto t = rf.reduced (20.0f, 6.0f).removeFromTop (18.0f);
        render::drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 3.6f, led, 1.0f);
        const bool darkPlate = th.neon || th.faceplate.getPerceivedBrightness() < 0.5f;
        render::drawEngraved (g, title, t.withTrimmedLeft (14.0f), mfont (13.0f, true), th.text, darkPlate, Justification::centredLeft);
    }
    void styleToggle (ToggleButton& b, const Theme& th, Colour led)
    {
        b.setColour (ToggleButton::tickColourId, led);
        b.setColour (ToggleButton::textColourId, th.text);
    }
    void label (Graphics& g, Rectangle<int> r, const Theme& th, const String& t)
    {
        g.setColour (th.text.withAlpha (0.85f));
        g.setFont (mfont (10.5f, true));
        g.drawText (t, r, Justification::centredLeft);
    }
    String n2 (double v, int d) { return d <= 0 ? String (roundToInt (v)) : String (v, d).replaceCharacter ('.', ','); }
    String sgn (double v, int d) { return (v > 0.0 ? "+" : "") + n2 (v, d); }
    String hzText (double hz) { return hz >= 1000.0 ? n2 (hz / 1000.0, hz >= 10000.0 ? 0 : 1) + " kHz" : n2 (hz, 0) + " Hz"; }
    String u8 (const std::string& s) { return String::fromUTF8 (s.c_str()); }

    void lines (Graphics& g, Rectangle<float> r, const StringArray& ls, const std::vector<Colour>& cs, float size = 10.0f)
    {
        const float lh = size + 5.0f;
        for (int i = 0; i < ls.size(); ++i)
        {
            if (r.getHeight() < lh * 0.8f) break;
            render::drawGlowText (g, ls[i], r.removeFromTop (lh), mfont (size, true), cs[static_cast<size_t> (jmin (i, static_cast<int> (cs.size()) - 1))], Justification::centredLeft, 0.4f);
        }
    }

    Rectangle<float> frame (Graphics& g, Rectangle<float> inner, const Theme& th, double fLo, double fHi, double y0, double y1, double yStep, const String& yUnit)
    {
        auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (6.0f).withTrimmedRight (-22.0f);
        auto X = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / fLo) / std::log (fHi / fLo)); };
        auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((v - y0) / (y1 - y0)); };
        g.setFont (mfont (9.0f, true));
        for (double v = y0; v <= y1 + 1e-9; v += yStep)
        {
            g.setColour (th.screenGrid);
            g.drawHorizontalLine (roundToInt (Y (v)), plot.getX(), plot.getRight());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (n2 (v, 0) + yUnit, Rectangle<float> (plot.getX() - 40.0f, Y (v) - 6.0f, 37.0f, 12.0f), Justification::centredRight);
        }
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            if (f < fLo * 0.99 || f > fHi * 1.01) continue;
            g.setColour (th.screenGrid.withAlpha (0.8f));
            g.drawVerticalLine (roundToInt (X (f)), plot.getY(), plot.getBottom());
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText (f >= 1000.0 ? n2 (f / 1000.0, 0) + "k" : n2 (f, 0), Rectangle<float> (X (f) - 18.0f, plot.getBottom() + 2.0f, 36.0f, 11.0f), Justification::centred);
        }
        return plot;
    }

    void curve (Graphics& g, Rectangle<float> plot, const std::vector<double>& hz, const std::vector<double>& db, double fLo, double fHi, double y0, double y1,
                Colour c, float width, bool dashed = false)
    {
        if (hz.empty() || hz.size() != db.size()) return;
        Path p;
        bool started = false;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            if (hz[i] < fLo || hz[i] > fHi) continue;
            const float x = plot.getX() + plot.getWidth() * static_cast<float> (std::log (hz[i] / fLo) / std::log (fHi / fLo));
            const float y = plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, db[i]) - y0) / (y1 - y0));
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        if (dashed)
        {
            const float d[] = { 5.0f, 4.0f };
            PathStrokeType (width).createDashedStroke (p, p, d, 2);
            g.setColour (c);
            g.fillPath (p);
            return;
        }
        if (width > 1.5f)
        {
            g.setColour (c.withAlpha (0.22f));
            g.strokePath (p, PathStrokeType (width * 2.6f));
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (width));
    }

    void legend (Graphics& g, Rectangle<float> plot, const std::vector<std::pair<String, Colour>>& items)
    {
        float lx = plot.getRight() - 4.0f;
        for (int i = static_cast<int> (items.size()) - 1; i >= 0; --i)
        {
            const auto& it = items[static_cast<size_t> (i)];
            const float w = 18.0f + GlyphArrangement::getStringWidth (mfont (9.5f, true), it.first);
            auto box = Rectangle<float> (lx - w, plot.getY() + 2.0f, w, 13.0f);
            g.setColour (it.second);
            g.fillRect (box.removeFromLeft (12.0f).reduced (1.0f, 5.0f));
            g.setFont (mfont (9.5f, true));
            g.drawText (it.first, box.withTrimmedLeft (4.0f), Justification::centredLeft);
            lx -= w + 8.0f;
        }
    }

    void noData (Graphics& g, Rectangle<float> r, const String& text, Colour c)
    {
        g.setColour (c.withAlpha (0.75f));
        g.setFont (mfont (11.0f, true));
        g.drawFittedText (text, r.reduced (20.0f).toNearestInt(), Justification::centred, 4, 0.85f);
    }

    // energy-time curves (1 ms windows) of both ears on one scale: 0 dB is the loudest window of either ear
    void etcPair (const std::vector<double>& a, const std::vector<double>& b, double fs, int ms, std::vector<float>& ea, std::vector<float>& eb)
    {
        const int w = std::max (1, static_cast<int> (fs / 1000.0));
        auto energy = [&] (const std::vector<double>& h)
        {
            std::vector<double> v (static_cast<size_t> (ms), 0.0);
            for (int i = 0; i < ms; ++i)
                for (int k = 0; k < w; ++k)
                {
                    const size_t idx = static_cast<size_t> (i * w + k);
                    if (idx < h.size()) v[static_cast<size_t> (i)] += h[idx] * h[idx];
                }
            return v;
        };
        const auto va = energy (a), vb = energy (b);
        const double top = std::max (1e-30, std::max (*std::max_element (va.begin(), va.end()), *std::max_element (vb.begin(), vb.end())));
        auto toDb = [top] (const std::vector<double>& v)
        {
            std::vector<float> e (v.size());
            for (size_t i = 0; i < v.size(); ++i) e[i] = static_cast<float> (10.0 * std::log10 (std::max (1e-12, v[i] / top)));
            return e;
        };
        ea = toDb (va);
        eb = toDb (vb);
    }
}

//==============================================================================
HeadphoneLabPage::HeadphoneLabPage (MateoProcessor& p) : proc (p)
{
    phonesBtn.onClick = [this]
    {
        proc.monitorState.headphones = phonesBtn.getToggleState();
        proc.refreshSpeakerRouting();
        repaint();
    };
    phonesBtn.setTooltip (pl ("Ta instancja zasila słuchawki: korekcja pomieszczenia i SUB są wyłączone, działa korekcja słuchawek i wirtualna reżyserka."));
    eqBtn.onClick = [this] { proc.monitorState.headphoneEq = eqBtn.getToggleState(); repaint(); };
    roomBtn.onClick = [this]
    {
        proc.monitorState.virtualRoom = roomBtn.getToggleState();
        if (roomBtn.getToggleState() && proc.virtualRoomSet() == nullptr) proc.rebuildVirtualRoom();
        repaint();
    };
    roomBtn.setTooltip (pl ("Głośniki w pomieszczeniu słyszane w słuchawkach: HRTF dla każdego głośnika i każdego odbicia, pogłos pomieszczenia."));
    for (auto* b : { &phonesBtn, &eqBtn, &roomBtn }) addAndMakeVisible (*b);

    profileBox.onChange = [this]
    {
        const int id = profileBox.getSelectedId();
        if (id <= 1) { proc.clearHeadphoneProfile(); message.clear(); }
        else
        {
            String err;
            if (proc.useHeadphoneProfile (profileBox.getItemText (profileBox.getSelectedItemIndex()), err)) message.clear();
            else { message = err; messageColour = kRed; }
        }
        repaint();
    };
    addAndMakeVisible (profileBox);
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Profil słuchawek: Equalizer APO / AutoEQ (.txt) albo wyniki AutoEQ (.csv)"), File(), "*.txt;*.csv");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            headphone::HeadphoneProfile hp;
            String err;
            if (! HeadphoneProfiles::importFile (f, hp, err)) { message = err; messageColour = kRed; repaint(); return; }
            const auto e = HeadphoneProfiles::save (hp);
            if (e.isNotEmpty()) { message = e; messageColour = kRed; repaint(); return; }
            proc.useHeadphoneProfile (hp);
            proc.monitorState.headphoneEq = true;
            message = pl ("Zaimportowano: ") + u8 (hp.name);
            messageColour = kGreen;
            fillProfiles();
            repaint();
        });
    };
    importBtn.setTooltip (pl ("Pomiar słuchawek wykonany na symulatorze ucha (np. AutoEQ). Mikrofonem w studiu nie da się zmierzyć słuchawek tak, jak słyszy je ucho."));
    addAndMakeVisible (importBtn);

    outBox.onChange = [this]
    {
        auto& s = proc.acousticSession();
        s.phonesOut = outBox.getSelectedId() >= 10 ? outBox.getSelectedId() - 10 : -1;
        proc.acousticSessionChanged();
        repaint();
    };
    addChildComponent (outBox);

    roomBox.addItem (pl ("Twoja reżyserka (z pomiaru)"), 1);
    roomBox.addItem (pl ("Reżyserka EBU Tech 3276"), 2);
    roomBox.addItem (pl ("Bez pomieszczenia (sama głowa)"), 3);
    hrirBox.addItem (pl ("Model głowy (wbudowany)"), 1);
    hrirBox.addItem (pl ("Plik SOFA"), 2);
    for (int a = 20; a <= 45; a += 5) angleBox.addItem (String::fromUTF8 ("±") + String (a) + String::fromUTF8 ("°"), a);
    for (auto* b : { &roomBox, &hrirBox, &angleBox })
    {
        b->onChange = [this] { applyRoomOptions(); };
        addAndMakeVisible (*b);
    }
    sofaBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (pl ("Zestaw HRTF w formacie SOFA (AES69)"), File(), "*.sofa");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == File()) return;
            auto o = proc.phoneOptions();
            o.hrir = 1;
            o.sofaPath = f.getFullPathName();
            proc.setPhoneOptions (o);
            repaint();
        });
    };
    sofaBtn.setTooltip (pl ("Zmierzone HRTF (np. własne albo z bazy SADIE II, MIT KEMAR). Program nie dołącza żadnego zestawu."));
    addAndMakeVisible (sofaBtn);
    fillProfiles();
}

HeadphoneLabPage::~HeadphoneLabPage() = default;

void HeadphoneLabPage::fillProfiles()
{
    const auto names = HeadphoneProfiles::list();
    shownProfiles = names;
    profileBox.clear (dontSendNotification);
    profileBox.addItem (pl ("bez korekcji słuchawek"), 1);
    for (int i = 0; i < names.size(); ++i) profileBox.addItem (names[i], i + 2);
    const int idx = names.indexOf (proc.headphoneProfileName());
    profileBox.setSelectedId (proc.headphoneProfile() != nullptr && idx >= 0 ? idx + 2 : 1, dontSendNotification);
}

void HeadphoneLabPage::fillOutputs()
{
    outBox.clear (dontSendNotification);
    outBox.addItem (pl ("jak głośniki L / P"), 1);
    if (auto* dm = proc.deviceManager())
        if (auto* d = dm->getCurrentAudioDevice())
        {
            const auto names = d->getOutputChannelNames();
            for (int c = 0; c + 1 < names.size(); c += 2) outBox.addItem (pl ("wyjścia ") + String (c + 1) + "/" + String (c + 2) + "  (" + names[c] + ")", 10 + c);
        }
    const int po = proc.acousticSession().phonesOut;
    outBox.setSelectedId (po >= 0 ? 10 + po : 1, dontSendNotification);
}

void HeadphoneLabPage::applyRoomOptions()
{
    auto o = proc.phoneOptions();
    o.room = jmax (0, roomBox.getSelectedId() - 1);
    o.hrir = hrirBox.getSelectedId() == 2 && o.sofaPath.isNotEmpty() ? 1 : 0;
    if (angleBox.getSelectedId() > 0) o.angleDeg = angleBox.getSelectedId();
    proc.setPhoneOptions (o);
    repaint();
}

void HeadphoneLabPage::themeChanged()
{
    styleToggle (phonesBtn, th, kBlue);
    styleToggle (eqBtn, th, kGreen);
    styleToggle (roomBtn, th, kAmber);
    importBtn.setColour (TextButton::buttonColourId, kBlue.darker (0.4f));
    sofaBtn.setColour (TextButton::buttonColourId, kAmber.darker (0.5f));
    repaint();
}

void HeadphoneLabPage::refresh (engine::AnalogEngine&)
{
    phonesBtn.setToggleState (proc.monitorState.headphones.load(), dontSendNotification);
    eqBtn.setToggleState (proc.monitorState.headphoneEq.load(), dontSendNotification);
    roomBtn.setToggleState (proc.monitorState.virtualRoom.load(), dontSendNotification);
    const auto o = proc.phoneOptions();
    if (! roomBox.isPopupActive()) roomBox.setSelectedId (o.room + 1, dontSendNotification);
    hrirBox.setItemEnabled (2, o.sofaPath.isNotEmpty());
    if (! hrirBox.isPopupActive()) hrirBox.setSelectedId (o.hrir == 1 ? 2 : 1, dontSendNotification);
    if (! angleBox.isPopupActive()) angleBox.setSelectedId (roundToInt (o.angleDeg), dontSendNotification);
    eqBtn.setEnabled (proc.headphoneProfile() != nullptr);
    const bool standalone = proc.speakerRouting();
    outBox.setVisible (standalone);
    if (standalone && outputsFor != proc.acousticRevision() && ! outBox.isPopupActive()) { outputsFor = proc.acousticRevision(); fillOutputs(); }
    if (++profileTick >= 60)
    {
        profileTick = 0;
        if (HeadphoneProfiles::list() != shownProfiles && ! profileBox.isPopupActive()) fillProfiles();
    }
    const auto* set = proc.virtualRoomSet();
    if (proc.virtualRoomRevision() != shownRoomRev)
    {
        shownRoomRev = proc.virtualRoomRevision();
        String note;
        shownModel = proc.currentRoomModel (note, shownDist);
        etcL.clear();
        etcR.clear();
        if (set != nullptr && set->ok())
        {
            auto ear = [set] (int e)
            {
                auto h = set->early[0][static_cast<size_t> (e)];
                const auto& l = set->late[static_cast<size_t> (e)];
                if (h.size() < l.size()) h.resize (l.size(), 0.0);
                for (size_t i = 0; i < l.size(); ++i) h[i] += l[i];
                return h;
            };
            etcPair (ear (0), ear (1), set->fs, 250, etcL, etcR);
        }
    }
    repaint();
}

void HeadphoneLabPage::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    col1 = r.removeFromLeft (roundToInt (r.getWidth() * 0.29f));
    r.removeFromLeft (10);
    col2 = r.removeFromLeft (roundToInt (r.getWidth() * 0.47f));
    r.removeFromLeft (10);
    col3 = r;
    {
        auto b = col1.reduced (20, 30);
        phonesBtn.setBounds (b.removeFromTop (26));
        b.removeFromTop (4);
        if (outBox.isVisible() || proc.speakerRouting())
        {
            auto row = b.removeFromTop (26);
            outLabel = row.removeFromLeft (80);
            outBox.setBounds (row);
            b.removeFromTop (8);
        }
        else outLabel = {};
        b.removeFromTop (6);
        auto row = b.removeFromTop (26);
        profileBox.setBounds (row);
        b.removeFromTop (6);
        importBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (6);
        eqBtn.setBounds (b.removeFromTop (26));
        b.removeFromTop (10);
        statusArea = b;
    }
    {
        auto b = col2.reduced (16, 30);
        eqArea = b.removeFromTop (roundToInt (b.getHeight() * 0.58f));
        b.removeFromTop (8);
        filterArea = b;
    }
    {
        auto b = col3.reduced (16, 30);
        roomBtn.setBounds (b.removeFromTop (26));
        b.removeFromTop (4);
        auto row = b.removeFromTop (24);
        roomLabel = row.removeFromLeft (92);
        roomBox.setBounds (row);
        b.removeFromTop (4);
        row = b.removeFromTop (24);
        hrirLabel = row.removeFromLeft (92);
        sofaBtn.setBounds (row.removeFromRight (130));
        row.removeFromRight (6);
        hrirBox.setBounds (row);
        b.removeFromTop (4);
        row = b.removeFromTop (24);
        angleLabel = row.removeFromLeft (92);
        angleBox.setBounds (row.removeFromLeft (90));
        b.removeFromTop (8);
        settingsText = b.removeFromBottom (92);
        b.removeFromBottom (6);
        roomArea = b.removeFromTop (roundToInt (b.getHeight() * 0.55f));
        b.removeFromTop (6);
        brirArea = b;
    }
}

void HeadphoneLabPage::drawStatus (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    StringArray ls;
    std::vector<Colour> cs;
    const auto s = proc.chainSettings();
    const bool listening = monitor::InfinityChain::listeningAllowed (s);
    if (! s.headphones) { ls.add (pl ("Ta instancja: GŁOŚNIKI.")); cs.push_back (Colours::white.withAlpha (0.7f)); ls.add (pl ("Włącz ODSŁUCH NA SŁUCHAWKACH w instancji")); cs.push_back (Colours::white.withAlpha (0.7f)); ls.add (pl ("na wyjściu słuchawkowym (Cubase: Control Room).")); cs.push_back (Colours::white.withAlpha (0.7f)); }
    else
    {
        ls.add (pl ("Ta instancja: SŁUCHAWKI")); cs.push_back (kGreen);
        ls.add (pl ("korekcja pomieszczenia i SUB wyłączone")); cs.push_back (Colours::white.withAlpha (0.75f));
        if (! listening) { ls.add (pl ("w MIX nieaktywne - działa w MONITOR i Standalone")); cs.push_back (kAmber); }
        const auto bus = proc.busLayoutName();
        if (proc.numMonitorChannels() > 2 && ! s.virtualRoom) { ls.add (pl ("szyna ") + bus + pl (": downmix ITU do L/P")); cs.push_back (Colours::white.withAlpha (0.75f)); }
        if (proc.speakerRouting())
        {
            const int po = proc.acousticSession().phonesOut;
            ls.add (po >= 0 ? pl ("słuchawki na wyjściach ") + String (po + 1) + "/" + String (po + 2) : pl ("słuchawki na wyjściach głośników L/P"));
            cs.push_back (Colours::white.withAlpha (0.75f));
        }
    }
    ls.add (""); cs.push_back (Colours::white);
    if (const auto* p = proc.headphoneProfile())
    {
        ls.add (pl ("PROFIL: ") + u8 (p->name)); cs.push_back (kGreen);
        ls.add (p->source == "CSV" ? pl ("AutoEQ CSV - filtry dopasowane tutaj") : pl ("Equalizer APO / AutoEQ - filtry z pliku")); cs.push_back (Colours::white.withAlpha (0.75f));
        ls.add (String ((int) p->bands.size()) + pl (" filtrów, preamp ") + n2 (p->preampDb, 1) + " dB"); cs.push_back (Colours::white.withAlpha (0.75f));
        if (p->source == "CSV") { ls.add (pl ("odchyłka od celu ") + n2 (p->rmsBeforeDb, 1) + String::fromUTF8 (" → ") + n2 (p->rmsAfterDb, 1) + " dB RMS"); cs.push_back (Colours::white.withAlpha (0.75f)); }
        const bool on = proc.chain().headphoneStage().eqRunning();
        ls.add (on ? pl ("korekcja słuchawek PRACUJE") : pl ("korekcja słuchawek nie gra")); cs.push_back (on ? kGreen : Colours::white.withAlpha (0.6f));
    }
    else if (proc.headphoneProfileName().isNotEmpty()) { ls.add (pl ("brak pliku profilu: ") + proc.headphoneProfileName()); cs.push_back (kRed); }
    else { ls.add (pl ("brak profilu słuchawek - importuj plik")); cs.push_back (Colours::white.withAlpha (0.7f)); }
    if (message.isNotEmpty()) { ls.add (""); cs.push_back (Colours::white); ls.add (message); cs.push_back (messageColour); }
    lines (g, inner.reduced (12.0f, 8.0f), ls, cs, 10.0f);
    // how to use it, at the bottom of the panel
    const StringArray how { pl ("JAK UŻYWAĆ"),
                            pl ("Cubase: druga instancja w Control Room,"),
                            pl ("na wyjściu Phones; tryb MONITOR."),
                            pl ("Profil: plik ParametricEQ.txt z AutoEQ"),
                            pl ("(pomiar Twojego modelu słuchawek) albo"),
                            pl ("wyniki AutoEQ .csv z kolumną target."),
                            pl ("Wirtualna reżyserka: L / P (i C, Ls, Ps"),
                            pl ("na szynie 5.1) grają z głośników w pokoju."),
                            pl ("Twoja reżyserka: wymiary i pogłos"),
                            pl ("z pomiaru w ACOUSTIC LAB.") };
    auto hb = inner.reduced (12.0f, 8.0f);
    hb = hb.removeFromBottom (how.size() * 15.0f);
    std::vector<Colour> hc (static_cast<size_t> (how.size()), Colours::white.withAlpha (0.55f));
    hc[0] = kBlue;
    if (hb.getY() > inner.getY() + (ls.size() + 1) * 15.0f) lines (g, hb, how, hc, 9.5f);
}

void HeadphoneLabPage::drawEq (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    render::drawGlowText (g, pl ("KOREKCJA SŁUCHAWEK (z preampem)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    const auto* p = proc.headphoneProfile();
    if (p == nullptr) { noData (g, inner, pl ("Zaimportuj profil słuchawek: plik ParametricEQ.txt z AutoEQ / Equalizer APO albo plik wyników AutoEQ (.csv z kolumną target)."), kGreen); return; }
    const auto grid = acoustic::logGrid (20.0, 20000.0, 24);
    std::vector<double> eq, eqNoPre;
    for (double f : grid) { eq.push_back (p->eqDb (f)); eqNoPre.push_back (p->eqDb (f) - p->preampDb); }
    const bool resp = ! p->hz.empty();
    double ref = 0.0;
    if (resp)
        for (size_t k = 0; k < p->hz.size(); ++k) if (p->hz[k] >= 1000.0) { ref = p->targetDb[k]; break; }
    const double y0 = resp ? -20.0 : -18.0, y1 = resp ? 15.0 : 12.0;
    auto plot = frame (g, inner, th, 20.0, 20000.0, y0, y1, resp ? 5.0 : 6.0, "");
    if (resp)
    {
        std::vector<double> raw, tgt, after;
        for (size_t k = 0; k < p->hz.size(); ++k)
        {
            raw.push_back (p->rawDb[k] - ref);
            tgt.push_back (p->targetDb[k] - ref);
            after.push_back (p->rawDb[k] - ref + dsp::eqDb (p->bands, p->hz[k], 48000.0));
        }
        curve (g, plot, p->hz, tgt, 20.0, 20000.0, y0, y1, Colours::white.withAlpha (0.7f), 1.3f, true);
        curve (g, plot, p->hz, raw, 20.0, 20000.0, y0, y1, kAmber, 1.2f);
        curve (g, plot, p->hz, after, 20.0, 20000.0, y0, y1, kBlue, 1.6f);
    }
    curve (g, plot, grid, eqNoPre, 20.0, 20000.0, y0, y1, kGreen.withAlpha (0.45f), 1.0f, true);
    curve (g, plot, grid, eq, 20.0, 20000.0, y0, y1, kGreen, 2.0f);
    if (resp) legend (g, plot, { { pl ("słuchawki"), kAmber }, { "cel", Colours::white.withAlpha (0.7f) }, { pl ("po korekcji"), kBlue }, { "EQ", kGreen } });
    else legend (g, plot, { { pl ("filtry"), kGreen.withAlpha (0.45f) }, { pl ("filtry + preamp"), kGreen } });
}

void HeadphoneLabPage::drawFilters (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    const auto* p = proc.headphoneProfile();
    auto a = inner.reduced (14.0f, 8.0f);
    if (p == nullptr) { noData (g, inner, pl ("Brak filtrów."), kGreen); return; }
    const float cols[] = { 0.0f, 0.09f, 0.28f, 0.52f, 0.74f };
    auto row = [&] (const StringArray& t, Colour c)
    {
        auto rr = a.removeFromTop (14.0f);
        for (int i = 0; i < t.size() && i < 5; ++i)
        {
            const float x0 = rr.getX() + rr.getWidth() * cols[i], x1 = i < 4 ? rr.getX() + rr.getWidth() * cols[i + 1] : rr.getRight();
            render::drawGlowText (g, t[i], Rectangle<float> (x0, rr.getY(), x1 - x0, rr.getHeight()), mfont (9.5f, true), c, Justification::centredLeft, 0.3f);
        }
    };
    row ({ "NR", "TYP", pl ("CZĘSTOTLIWOŚĆ"), pl ("WZMOCNIENIE"), "Q" }, kGreen.withAlpha (0.8f));
    row ({ "", "PREAMP", "", n2 (p->preampDb, 1) + " dB", "" }, kAmber);
    int i = 1;
    for (const auto& b : p->bands)
    {
        if (a.getHeight() < 14.0f) break;
        row ({ String (i++), b.type == 0 ? "PK" : (b.type == 1 ? "LSC" : "HSC"), hzText (b.hz), sgn (b.gainDb, 1) + " dB", n2 (b.q, 2) }, kGreen);
    }
}

void HeadphoneLabPage::drawRoom (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    const auto* set = proc.virtualRoomSet();
    render::drawGlowText (g, pl ("POMIESZCZENIE Z GÓRY: głośniki, słuchacz, odbicia 1. rzędu"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kAmber, Justification::topLeft, 0.6f);
    if (set == nullptr) { noData (g, inner, pl ("Włącz WIRTUALNĄ REŻYSERKĘ."), kAmber); return; }
    const double dist = shownDist;
    const auto& room = shownModel;
    const auto o = proc.phoneOptions();
    auto area = inner.reduced (16.0f, 24.0f).withTrimmedTop (6.0f);
    if (room.anechoic)
    {
        // head and speakers only
        const float cx = area.getCentreX(), cy = area.getBottom() - 30.0f, scale = std::min (area.getHeight() - 50.0f, area.getWidth() * 0.4f) / static_cast<float> (dist);
        g.setColour (Colours::white.withAlpha (0.8f));
        g.drawEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f, 1.5f);
        for (const auto& n : proc.chain().headphoneStage().busSpeakers())
        {
            const auto v = sp::standardSpeaker (n, dist, o.angleDeg);
            const float a = static_cast<float> (v.azDeg * MathConstants<double>::pi / 180.0);
            const float x = cx - std::sin (a) * static_cast<float> (dist) * scale, y = cy - std::cos (a) * static_cast<float> (dist) * scale;
            g.setColour (kAmber);
            g.fillRect (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
            g.setFont (mfont (9.0f, true));
            g.drawText (n, Rectangle<float> (x - 15.0f, y - 22.0f, 30.0f, 12.0f), Justification::centred);
            g.setColour (kAmber.withAlpha (0.35f));
            g.drawLine (x, y, cx, cy, 1.0f);
        }
        return;
    }
    // room to scale: front wall at the top, x = length (front-back), y = width (left-right)
    const float scale = std::min (area.getWidth() / static_cast<float> (room.widthM), area.getHeight() / static_cast<float> (room.lengthM));
    const float w = static_cast<float> (room.widthM) * scale, h = static_cast<float> (room.lengthM) * scale;
    const Rectangle<float> box (area.getCentreX() - w * 0.5f, area.getY(), w, h);
    auto toScreen = [&] (double xFromFront, double yFromLeft) { return Point<float> (box.getX() + static_cast<float> (yFromLeft) * scale, box.getY() + static_cast<float> (xFromFront) * scale); };
    g.setColour (kAmber.withAlpha (0.08f));
    g.fillRect (box);
    g.setColour (kAmber.withAlpha (0.8f));
    g.drawRect (box, 1.5f);
    g.setFont (mfont (9.0f, true));
    g.drawText (n2 (room.widthM, 1) + " m", Rectangle<float> (box.getX(), box.getBottom() + 2.0f, w, 12.0f), Justification::centred);
    g.drawText (n2 (room.lengthM, 1) + " m", Rectangle<float> (box.getRight() + 3.0f, box.getCentreY() - 6.0f, 40.0f, 12.0f), Justification::centredLeft);
    // the listener and the speakers, as in the room model (x = distance from the front wall, y from the left wall)
    const double lx = room.listenerFromFrontM, ly = room.widthM * 0.5;
    const auto lis = toScreen (lx, ly);
    for (const auto& n : proc.chain().headphoneStage().busSpeakers())
    {
        const auto v = sp::standardSpeaker (n, dist, o.angleDeg);
        const double a = v.azDeg * MathConstants<double>::pi / 180.0;
        const double sx = std::clamp (lx - dist * std::cos (a), 0.25, room.lengthM - 0.25), sy = std::clamp (ly - dist * std::sin (a), 0.25, room.widthM - 0.25);
        const auto s = toScreen (sx, sy);
        // first-order image sources: the source mirrored in each wall
        const std::pair<double, double> images[4] = { { -sx, sy }, { 2.0 * room.lengthM - sx, sy }, { sx, -sy }, { sx, 2.0 * room.widthM - sy } };
        for (const auto& im : images)
        {
            const auto ip = toScreen (im.first, im.second);
            // where the ray hits the wall
            const double t = im.first < 0.0 ? (0.0 - im.first) / (lx - im.first) : (im.first > room.lengthM ? (im.first - room.lengthM) / (im.first - lx) : (im.second < 0.0 ? (0.0 - im.second) / (ly - im.second) : (im.second - room.widthM) / (im.second - ly)));
            const auto hit = Point<float> (ip.x + (lis.x - ip.x) * static_cast<float> (t), ip.y + (lis.y - ip.y) * static_cast<float> (t));
            g.setColour (kAmber.withAlpha (0.25f));
            g.drawLine (s.x, s.y, hit.x, hit.y, 1.0f);
            g.drawLine (hit.x, hit.y, lis.x, lis.y, 1.0f);
            if (area.expanded (40.0f).contains (ip))
            {
                g.setColour (kAmber.withAlpha (0.35f));
                g.drawEllipse (ip.x - 3.0f, ip.y - 3.0f, 6.0f, 6.0f, 1.0f);
            }
        }
        g.setColour (kAmber);
        g.fillRect (s.x - 6.0f, s.y - 6.0f, 12.0f, 12.0f);
        g.setColour (Colours::white);
        g.drawText (n, Rectangle<float> (s.x - 15.0f, s.y + 7.0f, 30.0f, 12.0f), Justification::centred);
    }
    g.setColour (Colours::white.withAlpha (0.9f));
    g.drawEllipse (lis.x - 8.0f, lis.y - 8.0f, 16.0f, 16.0f, 1.5f);
    g.fillEllipse (lis.x - 2.0f, lis.y - 11.0f, 4.0f, 4.0f);
}

void HeadphoneLabPage::drawBrir (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    render::drawGlowText (g, pl ("ODPOWIEDŹ GŁOŚNIKA L W USZACH (energia w czasie)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kAmber, Justification::topLeft, 0.6f);
    const auto* set = proc.virtualRoomSet();
    if (set == nullptr || etcL.empty()) { noData (g, inner, pl ("Brak wirtualnej reżyserki."), kAmber); return; }
    auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (8.0f).withTrimmedRight (-22.0f);
    const float y0 = -60.0f;
    g.setFont (mfont (9.0f, true));
    for (float v = y0; v <= 0.01f; v += 20.0f)
    {
        const float y = plot.getBottom() - plot.getHeight() * (v - y0) / -y0;
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 0) + " dB", Rectangle<float> (plot.getX() - 40.0f, y - 6.0f, 37.0f, 12.0f), Justification::centredRight);
    }
    for (int ms = 0; ms <= 250; ms += 50)
    {
        const float x = plot.getX() + plot.getWidth() * ms / 250.0f;
        g.setColour (th.screenGrid);
        g.drawVerticalLine (roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (String (ms) + " ms", Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 11.0f), Justification::centred);
    }
    if (set->tailStartMs > 0.0)
    {
        const float x = plot.getX() + plot.getWidth() * static_cast<float> (set->tailStartMs / 250.0);
        g.setColour (kPink.withAlpha (0.6f));
        g.drawVerticalLine (roundToInt (x), plot.getY(), plot.getBottom());
        g.drawText (pl ("ogon"), Rectangle<float> (x + 3.0f, plot.getY() + 2.0f, 40.0f, 11.0f), Justification::centredLeft);
    }
    auto draw = [&] (const std::vector<float>& e, Colour c)
    {
        Path p;
        for (size_t i = 0; i < e.size(); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * static_cast<float> (i) / 250.0f;
            const float y = plot.getBottom() - plot.getHeight() * (jlimit (y0, 0.0f, e[i]) - y0) / -y0;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (1.3f));
    };
    draw (etcR, kPink.withAlpha (0.8f));
    draw (etcL, kBlue);
    legend (g, plot, { { pl ("ucho lewe"), kBlue }, { pl ("ucho prawe"), kPink.withAlpha (0.8f) } });
}

void HeadphoneLabPage::paint (Graphics& g)
{
    plate (g, col1, th, pl ("SŁUCHAWKI"), proc.monitorState.headphones.load() ? kGreen : kGrey, 71);
    plate (g, col2, th, pl ("PROFIL SŁUCHAWEK"), proc.headphoneProfile() != nullptr ? kGreen : kGrey, 72);
    plate (g, col3, th, pl ("WIRTUALNA REŻYSERKA"), proc.chain().headphoneStage().roomRunning() ? kAmber : kGrey, 73);
    if (! outLabel.isEmpty()) label (g, outLabel, th, pl ("WYJŚCIE"));
    label (g, roomLabel, th, pl ("POMIESZCZENIE"));
    label (g, hrirLabel, th, "HRTF");
    label (g, angleLabel, th, pl ("KĄT GŁOŚNIKÓW"));
    drawStatus (g, statusArea.toFloat());
    drawEq (g, eqArea.toFloat());
    drawFilters (g, filterArea.toFloat());
    drawRoom (g, roomArea.toFloat());
    drawBrir (g, brirArea.toFloat());
    // read-outs of the virtual room
    auto inner = render::drawDisplayWindow (g, settingsText.toFloat(), th, kAmber);
    StringArray ls;
    std::vector<Colour> cs;
    if (const auto* set = proc.virtualRoomSet())
    {
        ls.add (proc.virtualRoomStatus()); cs.push_back (proc.virtualRoomFallback() ? kAmber : Colours::white.withAlpha (0.85f));
        if (set->roomName != "bez pomieszczenia")
        {
            ls.add (pl ("odbicia: ") + String (set->reflections) + pl (" (do 3. rzędu), ogon od ") + n2 (set->tailStartMs, 0) + pl (" ms, odległość krytyczna ") + n2 (set->criticalDistanceM, 2)
                    + pl (" m, bezpośredni / pogłos ") + sgn (set->directToReverbDb, 1) + " dB");
            cs.push_back (Colours::white.withAlpha (0.8f));
        }
        const int lat = proc.chain().headphoneStage().roomLatency();
        ls.add (pl ("opóźnienie ") + String (lat) + pl (" próbek (") + n2 (1000.0 * lat / jmax (1.0, set->fs), 1) + pl (" ms) zgłoszone do DAW; głośność wyrównana (") + sgn (set->gainDb, 1) + " dB)");
        cs.push_back (Colours::white.withAlpha (0.8f));
        if (proc.phoneOptions().hrir == 0 || proc.virtualRoomFallback())
        {
            ls.add (pl ("Model głowy nie ma małżowiny: przód i tył różnią się tylko cieniem głowy. Plik SOFA daje pełny obraz."));
            cs.push_back (kAmber.withAlpha (0.85f));
        }
    }
    else { ls.add (pl ("Wirtualna reżyserka nie jest zbudowana.")); cs.push_back (Colours::white.withAlpha (0.7f)); }
    auto a = inner.reduced (10.0f, 6.0f);
    for (int i = 0; i < ls.size(); ++i)
    {
        g.setColour (cs[static_cast<size_t> (i)]);
        g.setFont (mfont (9.5f, true));
        g.drawFittedText (ls[i], a.removeFromTop (i == 0 || i == 3 ? 26.0f : 14.0f).toNearestInt(), Justification::topLeft, 2, 0.85f);
    }
}

//==============================================================================
AnalyzerLabPage::AnalyzerLabPage (MateoProcessor& p) : proc (p)
{
    sourceBox.addItem (pl ("MIKS (to, co idzie do eksportu)"), 1);
    sourceBox.addItem (pl ("WYJŚCIE (to, co słyszysz)"), 2);
    sourceBox.setSelectedId (1, dontSendNotification);
    modeBox.addItem ("FFT", 1);
    modeBox.addItem ("RTA 1/3 okt.", 2);
    modeBox.addItem ("RTA 1/6 okt.", 3);
    modeBox.addItem ("RTA 1/12 okt.", 4);
    modeBox.setSelectedId (1, dontSendNotification);
    for (int n : { 4096, 8192, 16384, 32768, 65536 }) sizeBox.addItem ("FFT " + String (n), n);
    sizeBox.setSelectedId (16384, dontSendNotification);
    windowBox.addItem ("Blackman-Harris", 2);
    windowBox.addItem ("Hann", 1);
    windowBox.addItem ("flat-top", 3);
    windowBox.setSelectedId (2, dontSendNotification);
    avgBox.addItem (pl ("bez uśredniania"), 1);
    avgBox.addItem (pl ("uśr. 0,3 s"), 2);
    avgBox.addItem (pl ("uśr. 1 s"), 3);
    avgBox.addItem (pl ("uśr. 3 s"), 4);
    avgBox.addItem (pl ("uśr. 10 s"), 5);
    avgBox.setSelectedId (3, dontSendNotification);
    tiltBox.addItem (pl ("nachylenie 0 dB/okt."), 1);
    tiltBox.addItem (pl ("nachylenie +3 dB/okt."), 2);
    tiltBox.addItem (pl ("nachylenie +4,5 dB/okt."), 3);
    tiltBox.setSelectedId (1, dontSendNotification);
    // the project remembers the analyzer settings
    const char* keys[] = { "anSource", "anMode", "anSize", "anWindow", "anAvg", "anTilt" };
    ComboBox* boxes[] = { &sourceBox, &modeBox, &sizeBox, &windowBox, &avgBox, &tiltBox };
    for (int i = 0; i < 6; ++i)
    {
        const int id = static_cast<int> (proc.uiState.getProperty (keys[i], boxes[i]->getSelectedId()));
        if (boxes[i]->indexOfItemId (id) >= 0) boxes[i]->setSelectedId (id, dontSendNotification);
        addAndMakeVisible (*boxes[i]);
    }
    auto remember = [this]
    {
        const char* k[] = { "anSource", "anMode", "anSize", "anWindow", "anAvg", "anTilt" };
        ComboBox* b[] = { &sourceBox, &modeBox, &sizeBox, &windowBox, &avgBox, &tiltBox };
        for (int i = 0; i < 6; ++i) proc.uiState.setProperty (k[i], b[i]->getSelectedId(), nullptr);
    };
    sizeBox.onChange = windowBox.onChange = sourceBox.onChange = [this, remember] { remember(); configure(); };
    avgBox.onChange = [this, remember]
    {
        remember();
        const double v[] = { 0.0, 0.0, 0.3, 1.0, 3.0, 10.0 };
        spectrum.setAveraging (v[jlimit (1, 5, avgBox.getSelectedId())]);
    };
    modeBox.onChange = tiltBox.onChange = [this, remember] { remember(); repaint(); };
    holdBtn.onClick = [this] { repaint(); };
    addAndMakeVisible (holdBtn);
    resetBtn.onClick = [this] { spectrum.reset(); stereo.reset(); dynamics.reset(); };
    addAndMakeVisible (resetBtn);
}

AnalyzerLabPage::~AnalyzerLabPage() = default;

void AnalyzerLabPage::configure()
{
    const double fs = jmax (8000.0, proc.currentSampleRate());
    analysedRate = fs;
    const auto w = static_cast<an::Window> (jlimit (0, 2, windowBox.getSelectedId() - 1));
    spectrum.prepare (fs, jmax (4096, sizeBox.getSelectedId()), w);
    const double v[] = { 0.0, 0.0, 0.3, 1.0, 3.0, 10.0 };
    spectrum.setAveraging (v[jlimit (1, 5, avgBox.getSelectedId())]);
    sgram.prepare (120, 240);
    stereo.prepare (fs);
    dynamics.prepare (fs);
    bufL.assign (static_cast<size_t> (fs), 0.0f);
    bufR.assign (static_cast<size_t> (fs), 0.0f);
    sgImage = Image (Image::RGB, sgram.columns(), sgram.rows(), true);
    // what waited in the rings belongs to the old settings
    for (int pt = 0; pt < 2; ++pt)
    {
        auto& ring = proc.analyzerRing (pt);
        while (ring.pop (bufL.data(), bufR.data(), static_cast<int> (bufL.size())) > 0) {}
        lostBase[pt] = ring.dropped();
    }
    lost = 0;
}

void AnalyzerLabPage::visibilityChanged()
{
    if (isShowing()) configure();
}

void AnalyzerLabPage::themeChanged()
{
    holdBtn.setColour (ToggleButton::tickColourId, kAmber);
    holdBtn.setColour (ToggleButton::textColourId, th.text);
    repaint();
}

namespace
{
    Colour heat (float db)
    {
        // -110 .. -10 dBFS: black, blue, magenta, orange, white
        const float t = jlimit (0.0f, 1.0f, (db + 110.0f) / 100.0f);
        const Colour stops[] = { Colour (0xff000000), Colour (0xff1a1050), Colour (0xff7a1e8c), Colour (0xffe8503a), Colour (0xfffcd06a), Colour (0xffffffff) };
        const float x = t * 5.0f;
        const int i = jmin (4, static_cast<int> (x));
        return stops[i].interpolatedWith (stops[i + 1], x - i);
    }
}

void AnalyzerLabPage::refresh (engine::AnalogEngine&)
{
    if (std::abs (proc.currentSampleRate() - analysedRate) > 0.5 || bufL.empty()) configure();
    const int src = sourceBox.getSelectedId() == 2 ? 1 : 0;
    auto& ring = proc.analyzerRing (src);
    {
        // the other point is not shown: drop what it collected
        auto& other = proc.analyzerRing (1 - src);
        while (other.available() > 0 && other.pop (bufL.data(), bufR.data(), static_cast<int> (bufL.size())) > 0) {}
        lostBase[1 - src] = other.dropped();
    }
    // a backlog (the page was hidden): keep the last 100 ms
    while (ring.available() > static_cast<int> (analysedRate * 0.5))
        ring.pop (bufL.data(), bufR.data(), jmin (static_cast<int> (bufL.size()), ring.available() - static_cast<int> (analysedRate * 0.1)));
    const int n = ring.pop (bufL.data(), bufR.data(), static_cast<int> (bufL.size()));
    lost = ring.dropped() - lostBase[src];
    if (n > 0)
    {
        std::vector<float> mid (512);
        for (int off = 0; off < n; off += 512)
        {
            const int m = jmin (512, n - off);
            for (int i = 0; i < m; ++i) mid[static_cast<size_t> (i)] = 0.5f * (bufL[static_cast<size_t> (off + i)] + bufR[static_cast<size_t> (off + i)]);
            const int before = spectrum.frames();
            spectrum.push (mid.data(), m);
            if (spectrum.frames() != before) sgram.add (spectrum);
        }
        stereo.push (bufL.data(), bufR.data(), n);
        dynamics.push (bufL.data(), bufR.data(), n);
        for (int c = 0; c < sgram.columns(); ++c)
            for (int r = 0; r < sgram.rows(); ++r)
                sgImage.setPixelAt (c, sgram.rows() - 1 - r, heat (sgram.at (c, r)));
    }
    repaint();
}

void AnalyzerLabPage::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    controls = r.removeFromTop (30);
    {
        auto c = controls;
        const int w = c.getWidth();
        sourceBox.setBounds (c.removeFromLeft (roundToInt (w * 0.20f)).reduced (2));
        modeBox.setBounds (c.removeFromLeft (roundToInt (w * 0.11f)).reduced (2));
        sizeBox.setBounds (c.removeFromLeft (roundToInt (w * 0.10f)).reduced (2));
        windowBox.setBounds (c.removeFromLeft (roundToInt (w * 0.12f)).reduced (2));
        avgBox.setBounds (c.removeFromLeft (roundToInt (w * 0.11f)).reduced (2));
        tiltBox.setBounds (c.removeFromLeft (roundToInt (w * 0.15f)).reduced (2));
        holdBtn.setBounds (c.removeFromLeft (roundToInt (w * 0.10f)).reduced (6, 2));
        resetBtn.setBounds (c.removeFromLeft (roundToInt (w * 0.08f)).reduced (2));
    }
    r.removeFromTop (6);
    auto right = r.removeFromRight (roundToInt (r.getWidth() * 0.33f));
    r.removeFromRight (8);
    specArea = r.removeFromTop (roundToInt (r.getHeight() * 0.58f));
    r.removeFromTop (6);
    sgArea = r;
    stereoArea = right.removeFromTop (roundToInt (right.getHeight() * 0.47f));
    right.removeFromTop (6);
    dynArea = right;
}

void AnalyzerLabPage::drawSpectrum (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kBlue);
    const int mode = modeBox.getSelectedId();
    const double tilt = tiltBox.getSelectedId() == 2 ? 3.0 : (tiltBox.getSelectedId() == 3 ? 4.5 : 0.0);
    const bool fft = mode <= 1;
    const String title = (fft ? pl ("WIDMO FFT ") + String (spectrum.fftSize()) + pl (" (sinus = jego poziom szczytowy, dBFS)") : pl ("RTA: poziom pasm (AES17, dBFS)"))
                         + (tilt > 0.0 ? pl ("  nachylenie +") + n2 (tilt, 1) + pl (" dB/okt. od 1 kHz") : String());
    render::drawGlowText (g, title, inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kBlue, Justification::topLeft, 0.6f);
    const double y0 = fft ? -120.0 : -100.0, y1 = 0.0;
    auto plot = frame (g, inner, th, 20.0, 20000.0, y0, y1, fft ? 20.0 : 10.0, "");
    if (spectrum.frames() == 0) { noData (g, plot, pl ("Brak sygnału w tym punkcie."), kBlue); return; }
    auto X = [&] (double f) { return plot.getX() + plot.getWidth() * static_cast<float> (std::log (f / 20.0) / std::log (1000.0)); };
    auto Y = [&] (double v) { return plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (y0, y1, v) - y0) / (y1 - y0)); };
    auto tiltOf = [tilt] (double f) { return tilt * std::log2 (f / 1000.0); };
    if (fft)
    {
        auto drawBins = [&] (const std::vector<double>& db, Colour c, float width, bool fill)
        {
            // one point per pixel column: the highest bin that falls into it
            const int px = static_cast<int> (plot.getWidth());
            std::vector<double> top (static_cast<size_t> (px + 1), -1e9);
            std::vector<double> fx (static_cast<size_t> (px + 1), 0.0);
            for (size_t k = 1; k < db.size(); ++k)
            {
                const double f = spectrum.binHz (static_cast<int> (k));
                if (f < 20.0 || f > 20000.0) continue;
                const int i = jlimit (0, px, static_cast<int> (X (f) - plot.getX()));
                if (db[k] + tiltOf (f) > top[static_cast<size_t> (i)]) { top[static_cast<size_t> (i)] = db[k] + tiltOf (f); fx[static_cast<size_t> (i)] = f; }
            }
            Path p;
            bool started = false;
            for (int i = 0; i <= px; ++i)
            {
                if (top[static_cast<size_t> (i)] < -1e8) continue;
                const float x = plot.getX() + static_cast<float> (i), y = Y (top[static_cast<size_t> (i)]);
                if (! started) { p.startNewSubPath (x, plot.getBottom()); p.lineTo (x, y); started = true; } else p.lineTo (x, y);
            }
            if (! started) return;
            if (fill)
            {
                Path f = p;
                f.lineTo (plot.getRight(), plot.getBottom());
                f.closeSubPath();
                g.setColour (c.withAlpha (0.12f));
                g.fillPath (f);
            }
            g.setColour (c);
            g.strokePath (p, PathStrokeType (width));
        };
        if (holdBtn.getToggleState()) drawBins (spectrum.sineDb (true), kAmber.withAlpha (0.8f), 1.0f, false);
        drawBins (spectrum.sineDb(), kBlue, 1.4f, true);
    }
    else
    {
        const double fr = mode == 2 ? 3.0 : (mode == 3 ? 6.0 : 12.0);
        const auto centres = an::octaveCentres (20.0, 20000.0, fr);
        const auto db = spectrum.bandDb (centres, fr);
        const auto pk = holdBtn.getToggleState() ? spectrum.bandDb (centres, fr, true) : std::vector<double> {};
        const double half = std::pow (2.0, 0.5 / fr);
        for (size_t i = 0; i < centres.size(); ++i)
        {
            const float x0 = X (std::max (20.0, centres[i] / half)) + 1.0f, x1 = X (std::min (20000.0, centres[i] * half)) - 1.0f;
            const float y = Y (db[i] + tiltOf (centres[i]));
            g.setColour (kBlue.withAlpha (0.55f));
            g.fillRect (Rectangle<float> (x0, y, std::max (1.0f, x1 - x0), plot.getBottom() - y));
            g.setColour (kBlue);
            g.drawHorizontalLine (roundToInt (y), x0, x1);
            if (! pk.empty())
            {
                g.setColour (kAmber);
                g.drawHorizontalLine (roundToInt (Y (pk[i] + tiltOf (centres[i]))), x0, x1);
            }
        }
    }
    if (lost > 0)
    {
        g.setColour (kAmber.withAlpha (0.7f));
        g.setFont (mfont (9.0f, true));
        g.drawText (pl ("pominięte próbki (interfejs nie nadążał): ") + String (lost), plot.withTrimmedTop (plot.getHeight() - 14.0f), Justification::centredRight);
    }
}

void AnalyzerLabPage::drawSpectrogram (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kPink);
    render::drawGlowText (g, pl ("SPEKTROGRAM (") + String (roundToInt (sgram.columns() * spectrum.fftSize() / 4.0 / jmax (1.0, analysedRate))) + pl (" s, ostatnie po prawej)"),
                          inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kPink, Justification::topLeft, 0.6f);
    auto plot = inner.reduced (40.0f, 22.0f).withTrimmedTop (6.0f).withTrimmedRight (-22.0f);
    g.drawImage (sgImage, plot, RectanglePlacement::stretchToFit);
    g.setFont (mfont (9.0f, true));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float y = plot.getBottom() - plot.getHeight() * static_cast<float> (std::log (f / 20.0) / std::log (1000.0));
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawText (f >= 1000.0 ? n2 (f / 1000.0, 0) + "k" : n2 (f, 0), Rectangle<float> (plot.getX() - 38.0f, y - 6.0f, 34.0f, 12.0f), Justification::centredRight);
    }
}

void AnalyzerLabPage::drawStereo (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kGreen);
    render::drawGlowText (g, pl ("STEREO: GONIOMETR I KORELACJA FAZ"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kGreen, Justification::topLeft, 0.6f);
    auto a = inner.reduced (12.0f, 8.0f).withTrimmedTop (16.0f);
    const float side = std::min (a.getHeight(), a.getWidth() * 0.5f);
    auto gon = a.removeFromLeft (side).withHeight (side);
    a.removeFromLeft (12.0f);
    // goniometer: mid up, side across (L to the left)
    const float cx = gon.getCentreX(), cy = gon.getCentreY(), rad = side * 0.46f;
    g.setColour (th.screenGrid);
    g.drawEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, 1.0f);
    g.drawLine (cx - rad, cy, cx + rad, cy, 1.0f);
    g.drawLine (cx, cy - rad, cx, cy + rad, 1.0f);
    g.drawLine (cx - rad * 0.707f, cy - rad * 0.707f, cx + rad * 0.707f, cy + rad * 0.707f, 0.6f);
    g.drawLine (cx + rad * 0.707f, cy - rad * 0.707f, cx - rad * 0.707f, cy + rad * 0.707f, 0.6f);
    g.setColour (Colours::white.withAlpha (0.5f));
    g.setFont (mfont (9.0f, true));
    g.drawText ("M", Rectangle<float> (cx - 8.0f, cy - rad - 12.0f, 16.0f, 11.0f), Justification::centred);
    g.drawText ("L", Rectangle<float> (cx - rad * 0.75f - 10.0f, cy - rad * 0.75f - 8.0f, 12.0f, 11.0f), Justification::centred);
    g.drawText ("P", Rectangle<float> (cx + rad * 0.75f, cy - rad * 0.75f - 8.0f, 12.0f, 11.0f), Justification::centred);
    float peak = 1e-6f;
    for (const auto& pt : stereo.scope()) peak = std::max ({ peak, std::abs (pt[0]), std::abs (pt[1]) });
    const float k = rad / std::max (0.05f, peak);
    g.setColour (kGreen.withAlpha (0.55f));
    for (const auto& pt : stereo.scope()) g.fillRect (cx - pt[1] * k, cy - pt[0] * k, 1.6f, 1.6f);
    // correlation bars
    const String names[] = { pl ("CAŁE PASMO"), pl ("< 250 Hz"), pl ("250 Hz - 4 kHz"), pl ("> 4 kHz") };
    for (int i = 0; i < 4; ++i)
    {
        const double v = i == 0 ? stereo.correlation() : stereo.bandCorrelation (i - 1);
        auto row = a.removeFromTop (30.0f);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (mfont (9.0f, true));
        g.drawText (names[i] + "  " + sgn (v, 2), row.removeFromTop (12.0f), Justification::centredLeft);
        auto bar = row.removeFromTop (10.0f);
        g.setColour (th.screenGrid);
        g.fillRect (bar);
        const float mid = bar.getCentreX(), x = mid + bar.getWidth() * 0.5f * static_cast<float> (v);
        g.setColour (v < 0.0 ? kRed : (v < 0.3 ? kAmber : kGreen));
        g.fillRect (Rectangle<float> (std::min (mid, x), bar.getY(), std::abs (x - mid), bar.getHeight()));
        g.setColour (Colours::white.withAlpha (0.6f));
        g.drawVerticalLine (roundToInt (mid), bar.getY() - 2.0f, bar.getBottom() + 2.0f);
    }
    a.removeFromTop (4.0f);
    lines (g, a, { pl ("balans L/P ") + sgn (stereo.balanceDb(), 1) + " dB",
                   pl ("szerokość S/M ") + (stereo.widthDb() < -60.0 ? String ("mono") : sgn (stereo.widthDb(), 1) + " dB"),
                   pl ("suma mono ") + (stereo.monoDb() < -60.0 ? pl ("znosi się") : sgn (stereo.monoDb(), 1) + " dB") },
           { Colours::white.withAlpha (0.85f) }, 9.5f);
}

void AnalyzerLabPage::drawDynamics (Graphics& g, Rectangle<float> r)
{
    auto inner = render::drawDisplayWindow (g, r, th, kAmber);
    render::drawGlowText (g, pl ("DYNAMIKA I GŁOŚNOŚĆ (od resetu)"), inner.reduced (10.0f, 6.0f).withHeight (14.0f), mfont (10.0f, true), kAmber, Justification::topLeft, 0.6f);
    auto a = inner.reduced (12.0f, 8.0f).withTrimmedTop (16.0f);
    auto db = [] (double v, const char* unit) { return v <= -69.9 || v < -190.0 ? String ("- - -") : n2 (v, 1) + " " + unit; };
    const std::pair<String, String> items[] = {
        { "PEAK", db (dynamics.samplePeakDb(), "dBFS") }, { "TRUE PEAK", db (dynamics.truePeakDb(), "dBTP") },
        { "RMS (AES17)", db (dynamics.rmsDb(), "dBFS") }, { "CREST", dynamics.rmsDb() < -190.0 ? String ("- - -") : n2 (dynamics.crestDb(), 1) + " dB" },
        { "LUFS-I", db (dynamics.integratedLufs(), "LUFS") }, { "LUFS-S", db (dynamics.shortTermLufs(), "LUFS") },
        { "PLR", n2 (dynamics.plrDb(), 1) + " dB" }, { "PSR", n2 (dynamics.psrDb(), 1) + " dB" }, { "LRA", n2 (dynamics.lraLu(), 1) + " LU" } };
    auto grid = a.removeFromTop (3 * 30.0f);
    const float cw = grid.getWidth() / 3.0f;
    for (int i = 0; i < 9; ++i)
    {
        Rectangle<float> cell (grid.getX() + cw * (i % 3), grid.getY() + 30.0f * (i / 3), cw, 30.0f);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.setFont (mfont (8.5f, true));
        g.drawText (items[i].first, cell.removeFromTop (11.0f), Justification::centredLeft);
        render::drawGlowText (g, items[i].second, cell.removeFromTop (16.0f), mfont (12.0f, true), kAmber, Justification::centredLeft, 0.4f);
    }
    a.removeFromTop (6.0f);
    // short-term loudness of the last two minutes
    const auto& h = dynamics.history();
    auto plot = a.reduced (30.0f, 6.0f).withTrimmedLeft (4.0f);
    g.setFont (mfont (8.5f, true));
    for (double v : { -40.0, -30.0, -20.0, -10.0, 0.0 })
    {
        const float y = plot.getBottom() - plot.getHeight() * static_cast<float> ((v + 45.0) / 45.0);
        g.setColour (th.screenGrid);
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (n2 (v, 0), Rectangle<float> (plot.getX() - 30.0f, y - 6.0f, 26.0f, 12.0f), Justification::centredRight);
    }
    g.setColour (Colours::white.withAlpha (0.5f));
    g.drawText (pl ("LUFS-S, ostatnie 2 min"), plot.withHeight (12.0f), Justification::centredRight);
    if (h.size() > 1)
    {
        const size_t n = std::min<size_t> (h.size(), 1200);
        Path p;
        bool started = false;
        for (size_t i = 0; i < n; ++i)
        {
            const double v = h[h.size() - n + i];
            if (v <= -69.9) { started = false; continue; }          // nothing measured yet, or silence
            const float x = plot.getRight() - plot.getWidth() * static_cast<float> (n - 1 - i) / 1199.0f;
            const float y = plot.getBottom() - plot.getHeight() * static_cast<float> ((jlimit (-45.0, 0.0, v) + 45.0) / 45.0);
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        g.setColour (kAmber);
        g.strokePath (p, PathStrokeType (1.4f));
    }
}

void AnalyzerLabPage::paint (Graphics& g)
{
    render::drawFaceplate (g, getLocalBounds().toFloat(), th, 81, true, 6.0f);
    const int src = sourceBox.getSelectedId() == 2 ? 1 : 0;
    g.setColour (th.text.withAlpha (0.8f));
    drawSpectrum (g, specArea.toFloat());
    drawSpectrogram (g, sgArea.toFloat());
    drawStereo (g, stereoArea.toFloat());
    drawDynamics (g, dynArea.toFloat());
    ignoreUnused (src);
}

} // namespace mateo::gui
