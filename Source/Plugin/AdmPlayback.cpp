// M∞ Mateo Infinity Pro - etap M11: an ADM BWF programme as the scene of SPATIAL LAB
// The file is parsed and its tracks streamed on background threads; the plans of gains (Ambisonics 3rd
// order, and straight to the speakers of the system) are built off the audio thread and handed over
// through atomic pointers; the audio thread only copies, interpolates and adds.
#include <algorithm>   // GCC 15: no longer included indirectly
#include "PluginProcessor.h"
#include "Lang.h"

#include <chrono>

using namespace mateo;

namespace
{
    juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
    juce::String sekundy (double s) { return juce::String (s, 1).replaceCharacter ('.', ',') + " s"; }
}

// the audio thread may hold the old pointers until its block ends: wait for that (at most 0.5 s)
void MateoProcessor::waitAdmAudio()
{
    const auto seen = admBlocks.load();
    const auto t0 = juce::Time::getMillisecondCounter();
    while (admBusyAudio.load() && admBlocks.load() == seen && juce::Time::getMillisecondCounter() - t0 < 500)
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
}

void MateoProcessor::loadAdmFile (const juce::File& f, int programme)
{
    if (admWorker != nullptr && admWorker->joinable()) admWorker->join();
    admLoading = true;
    admPath = f;
    {
        std::lock_guard<std::mutex> lk (admLock);
        admStatusText = pl ("Wczytywanie ADM: ") + f.getFileName();
    }
    const double fs = sampleRate;
    admWorker = std::make_unique<std::thread> ([this, f, fs, programme]
    {
        juce::String status;
        auto data = std::make_unique<AdmFileData>();
        data->file = f;
        const auto path = f.getFullPathName().toStdString();
        mateo::bw64::Reader r;
        if (! r.open (path, data->info)) status = pl ("Nie można odczytać pliku: ") + u8 (data->info.error);
        else if (data->info.axml.empty()) status = f.getFileName() + pl (": brak bloku axml - to nie jest plik ADM BWF.");
        else
        {
            r.close();
            data->doc = mateo::adm::parse (data->info.axml, data->info.chna, data->info.channels, data->info.seconds(), programme);
            if (! data->doc.ok) status = f.getFileName() + ": " + u8 (data->doc.error);
            else
            {
                data->ambi = mateo::obj::buildPlan (data->doc, {}, fs);
                if (data->ambi.tracks.empty()) status = f.getFileName() + pl (": żadna ścieżka programu nie da się odtworzyć.");
                else if (static_cast<int> (data->ambi.tracks.size()) > kAdmMaxTracks) status = f.getFileName() + pl (": więcej niż 128 ścieżek.");
                else if (static_cast<int> (data->ambi.items.size()) > kAdmMaxItems) status = f.getFileName() + pl (": więcej niż 512 kanałów w programie.");
                else
                {
                    data->stream = std::make_unique<mateo::obj::TrackStreamer>();
                    std::string err;
                    if (! data->stream->open (path, data->ambi.tracks, fs, err)) status = f.getFileName() + ": " + u8 (err);
                    else
                    {
                        data->numFlags = static_cast<int> (data->doc.channels.size());
                        data->flags.reset (new std::atomic<uint8_t>[static_cast<size_t> (std::max (1, data->numFlags))]);
                        for (int k = 0; k < data->numFlags; ++k) data->flags[static_cast<size_t> (k)] = 0;
                        const auto& d = data->doc;
                        status = f.getFileName() + "  |  " + (d.programmes.empty() ? pl ("bez audioProgramme") : pl ("program „") + u8 (d.programmes[static_cast<size_t> (d.programme)].name) + pl ("”"))
                                 + "  |  " + juce::String (d.objectsCount) + pl (" obiekt.  ") + juce::String (d.speakersCount) + pl (" kan.  ") + juce::String (d.hoaCount) + " HOA"
                                 + (d.unsupportedCount > 0 ? pl ("  ") + juce::String (d.unsupportedCount) + pl (" nieobsł.") : juce::String())
                                 + "  |  " + sekundy (data->info.seconds()) + ", " + juce::String (juce::roundToInt (data->info.fs)) + " Hz, " + data->info.container
                                 + (std::abs (data->info.fs - fs) > 0.5 ? pl (" (przepróbkowanie w locie)") : juce::String());
                    }
                }
            }
        }
        {
            std::lock_guard<std::mutex> lk (admLock);
            if (data->stream != nullptr && data->stream->isOpen()) admPendingFile = std::move (data);
            admStatusText = status;
        }
        admLoading = false;
        triggerAsyncUpdate();
    });
}

void MateoProcessor::installPendingAdm()
{
    std::unique_ptr<AdmFileData> f;
    std::unique_ptr<AdmPlanData> p;
    {
        std::lock_guard<std::mutex> lk (admLock);
        f = std::move (admPendingFile);
        p = std::move (admPendingPlan);
    }
    if (f != nullptr)
    {
        f->stream->setLoop (spatialOpts.admLoop);
        auto* oldPlan = admPlanNow.exchange (nullptr);
        auto* oldFile = admFileNow.exchange (f.get());
        admReset = true;
        waitAdmAudio();
        if (admBusyAudio.load() && (oldFile != nullptr || oldPlan != nullptr)) { admFileOwned.release(); admPlanOwned.release(); }      // never free what may be in use
        (void) oldFile;
        (void) oldPlan;
        admFileOwned = std::move (f);
        admPlanOwned.reset();
        admAnySolo = false;
        admPlanKey.clear();
        rebuildAdmPlans();
        return;
    }
    if (p != nullptr && admFileOwned != nullptr)
    {
        auto* np = p.get();
        admPlanNow.exchange (np);
        admReset = true;
        waitAdmAudio();
        if (admBusyAudio.load()) admPlanOwned.release();
        admPlanOwned = std::move (p);
    }
}

void MateoProcessor::waitForAdmFile()
{
    if (admWorker != nullptr && admWorker->joinable()) admWorker->join();
    installPendingAdm();
    if (admPlanWorker != nullptr && admPlanWorker->joinable()) admPlanWorker->join();
    installPendingAdm();
}

void MateoProcessor::clearAdmFile()
{
    if (admWorker != nullptr && admWorker->joinable()) admWorker->join();
    if (admPlanWorker != nullptr && admPlanWorker->joinable()) admPlanWorker->join();
    {
        std::lock_guard<std::mutex> lk (admLock);
        admPendingFile.reset();
        admPendingPlan.reset();
        admStatusText.clear();
    }
    admPlanNow.exchange (nullptr);
    admFileNow.exchange (nullptr);
    waitAdmAudio();
    if (admBusyAudio.load()) { admFileOwned.release(); admPlanOwned.release(); }
    admFileOwned.reset();
    admPlanOwned.reset();
    admPath = juce::File();
    admPlanKey.clear();
    admDirectNow = false;
}

// straight to the speakers: only Standalone through the whole system (the layout of the system decoder)
void MateoProcessor::rebuildAdmPlans()
{
    if (admFileOwned == nullptr) return;
    const bool want = immersiveOn && spatialOpts.admDirect && ambiBusOrder == 0;
    const auto* lay = want ? immersivePlayLayout() : nullptr;
    juce::String key = want && lay != nullptr ? juce::String (lay->id) + "|" + u8 (lay->name) + "|" + juce::String (lay->channels()) : juce::String ("-");
    if (lay != nullptr)
        for (const auto& s : lay->speakers) key << "|" << u8 (s.name) << juce::String (s.az, 3) << juce::String (s.el, 3);
    if (key == admPlanKey) return;
    admPlanKey = key;
    if (admPlanWorker != nullptr && admPlanWorker->joinable()) admPlanWorker->join();
    if (! want || lay == nullptr)
    {
        auto* old = admPlanNow.exchange (nullptr);
        if (old != nullptr) { admReset = true; waitAdmAudio(); if (admBusyAudio.load()) admPlanOwned.release(); admPlanOwned.reset(); }
        return;
    }
    const auto layout = *lay;
    const auto* file = admFileOwned.get();
    const double fs = sampleRate;
    admPlanWorker = std::make_unique<std::thread> ([this, layout, file, fs]
    {
        auto p = std::make_unique<AdmPlanData>();
        p->layoutId = layout.id;
        p->layoutName = layout.name;
        mateo::obj::LayoutPanner panner;
        std::string err;
        if (panner.build (layout, err))
        {
            p->speakers = mateo::obj::buildPlan (file->doc, { &panner, &layout }, fs);
            p->note = u8 (p->speakers.note);
        }
        else p->note = u8 (err);
        {
            std::lock_guard<std::mutex> lk (admLock);
            if (p->speakers.outputs > 0) admPendingPlan = std::move (p);
            else admStatusText = admStatusText.upToFirstOccurrenceOf ("  ||", false, false) + "  ||  " + u8 (err);
        }
        triggerAsyncUpdate();
    });
}

const mateo::adm::Document* MateoProcessor::admDocument() const noexcept { return admFileOwned != nullptr ? &admFileOwned->doc : nullptr; }
const mateo::bw64::Info* MateoProcessor::admInfo() const noexcept { return admFileOwned != nullptr ? &admFileOwned->info : nullptr; }

double MateoProcessor::admPositionSeconds() const noexcept
{
    return admFileOwned != nullptr && admFileOwned->stream != nullptr && sampleRate > 0.0 ? static_cast<double> (admFileOwned->stream->position()) / sampleRate : 0.0;
}

double MateoProcessor::admLengthSeconds() const noexcept
{
    return admFileOwned != nullptr && admFileOwned->stream != nullptr && sampleRate > 0.0 ? static_cast<double> (admFileOwned->stream->length()) / sampleRate : 0.0;
}

bool MateoProcessor::admFinished() const noexcept { return admFileOwned != nullptr && admFileOwned->stream != nullptr && admFileOwned->stream->finished(); }
int MateoProcessor::admUnderruns() const noexcept { return admFileOwned != nullptr && admFileOwned->stream != nullptr ? admFileOwned->stream->underruns() : 0; }

void MateoProcessor::admSeek (double seconds)
{
    if (admFileOwned != nullptr && admFileOwned->stream != nullptr) admFileOwned->stream->seek (static_cast<int64_t> (std::llround (std::max (0.0, seconds) * sampleRate)));
}

void MateoProcessor::setAdmFlags (int channel, uint8_t flags)
{
    if (admFileOwned == nullptr || channel < 0 || channel >= admFileOwned->numFlags) return;
    admFileOwned->flags[static_cast<size_t> (channel)] = flags;
    bool solo = false;
    for (int k = 0; k < admFileOwned->numFlags; ++k) solo = solo || (admFileOwned->flags[static_cast<size_t> (k)].load() & mateo::obj::Renderer::kSolo) != 0;
    admAnySolo = solo;
}

uint8_t MateoProcessor::admFlags (int channel) const
{
    if (admFileOwned == nullptr || channel < 0 || channel >= admFileOwned->numFlags) return 0;
    return admFileOwned->flags[static_cast<size_t> (channel)].load();
}

juce::String MateoProcessor::admStatus() const
{
    std::lock_guard<std::mutex> lk (admLock);
    return admStatusText;
}

juce::String MateoProcessor::admRenderInfo() const
{
    if (admFileOwned == nullptr) return {};
    if (ambiBusOrder > 0) return pl ("szyna Ambisonics: obiekty zakodowane w 3. rzędzie");
    if (monitorState.headphones.load()) return pl ("przez Ambisonics 3. rzędu na słuchawki (binauralnie)");
    if (immersiveOn && admPlanOwned != nullptr && admPlanNow.load() != nullptr)
        return pl ("bezpośrednio na głośniki: ") + u8 (admPlanOwned->layoutName) + pl (" (VBAP, rozciągłość, channelLock)")
               + (admPlanOwned->note.isNotEmpty() ? "  |  " + admPlanOwned->note : juce::String());
    if (immersiveOn && ! spatialOpts.admDirect) return pl ("przez Ambisonics 3. rzędu i dekoder systemu (bezpośrednio: wyłączone)");
    if (immersiveOn) return pl ("przez Ambisonics 3. rzędu i dekoder systemu");
    return pl ("przez Ambisonics 3. rzędu (słuchawki binauralnie / para stereo)");
}

bool MateoProcessor::writeAdmTestScene (const juce::File& f, juce::String& error)
{
    std::vector<mateo::adm::WriteItem> items;
    std::vector<std::vector<float>> audio;
    mateo::adm::makeTestScene (48000.0, items, audio);
    std::vector<mateo::bw64::ChnaEntry> chna;
    const auto xml = mateo::adm::writeXml ("Scena testowa Mateo", items, 16.0, chna);
    std::string err;
    if (! mateo::bw64::write (f.getFullPathName().toStdString(), 48000.0, audio, xml, chna, {}, err)) { error = u8 (err); return false; }
    return true;
}

//==============================================================================
void MateoProcessor::renderAdm (double* const* ch, int numCh, int n, bool direct) noexcept
{
    admBusyAudio.store (true);
    auto* f = admFileNow.load (std::memory_order_acquire);
    auto* p = admPlanNow.load (std::memory_order_acquire);
    if (admReset.exchange (false)) { admRenderer.reset(); admRendererSpk.reset(); }
    admDirectBlock = false;
    n = juce::jmin (n, admAmbiOut.empty() ? 0 : static_cast<int> (admAmbiOut[0].size()));
    const int slots = f != nullptr ? static_cast<int> (f->ambi.tracks.size()) : 0;
    const bool useDirect = direct && p != nullptr && p->speakers.outputs > 0 && p->speakers.tracks.size() == f->ambi.tracks.size();
    int done = 0;
    if (f != nullptr && f->stream != nullptr && admPlayOn.load() && slots <= static_cast<int> (admSlots.size()))
    {
        const bool solo = admAnySolo.load();
        while (done < n)
        {
            for (int k = 0; k < slots; ++k) admSlotPtr[static_cast<size_t> (k)] = admSlots[static_cast<size_t> (k)].data() + done;
            int got = 0;
            const auto pos = f->stream->pull (admSlotPtr.data(), slots, n - done, got);
            if (pos < 0 || got <= 0) break;
            for (int c = 0; c < mateo::ambi::kMaxChannels; ++c) admAmbiPtr[static_cast<size_t> (c)] = admAmbiOut[static_cast<size_t> (c)].data() + done;
            const auto* in = const_cast<const float* const*> (admSlotPtr.data());
            admRenderer.render (f->ambi, in, pos, got, admAmbiPtr.data(), mateo::ambi::kMaxChannels, f->flags.get(), solo);
            if (useDirect)
            {
                const int outs = juce::jmin (p->speakers.outputs, static_cast<int> (admSpkOut.size()));
                for (int c = 0; c < outs; ++c) admSpkPtr[static_cast<size_t> (c)] = admSpkOut[static_cast<size_t> (c)].data() + done;
                admRendererSpk.render (p->speakers, in, pos, got, admSpkPtr.data(), outs, f->flags.get(), solo);
            }
            done += got;
        }
    }
    for (int c = 0; c < mateo::ambi::kMaxChannels; ++c) std::fill (admAmbiOut[static_cast<size_t> (c)].begin() + done, admAmbiOut[static_cast<size_t> (c)].begin() + n, 0.0f);
    if (useDirect)
        for (auto& o : admSpkOut) std::fill (o.begin() + done, o.begin() + n, 0.0f);
    for (int c = 0; c < numCh; ++c)
    {
        if (c < mateo::ambi::kMaxChannels)
            for (int i = 0; i < n; ++i) ch[c][i] = admAmbiOut[static_cast<size_t> (c)][static_cast<size_t> (i)];
        else std::fill (ch[c], ch[c] + n, 0.0);
    }
    admDirectBlock = useDirect;
    admDirectNow.store (useDirect, std::memory_order_relaxed);
    admBlocks.fetch_add (1);
    admBusyAudio.store (false);
}
