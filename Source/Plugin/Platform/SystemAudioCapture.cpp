// M∞ Mateo Infinity Pro - the sound of Windows (WASAPI loopback) for the Standalone program, etap M8
#include <cstdint>   // GCC 15: no longer included indirectly
#include "SystemAudioCapture.h"
#include "../../Core/Monitor/AsyncSource.h"
#include "../../Core/Monitor/SampleFormat.h"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <thread>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <mmreg.h>
 #include <objbase.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #include <propidl.h>
 #if defined(_MSC_VER)
  #pragma comment (lib, "ole32.lib")
 #endif
#endif

namespace mateo::platform
{

#if defined(_WIN32)

namespace
{
    template <typename T>
    struct ComPtr
    {
        T* p = nullptr;
        ComPtr() = default;
        ComPtr (const ComPtr&) = delete;
        ComPtr& operator= (const ComPtr&) = delete;
        ~ComPtr() { reset(); }
        void reset() { if (p != nullptr) { p->Release(); p = nullptr; } }
        T** put() { reset(); return &p; }
        void** putVoid() { reset(); return reinterpret_cast<void**> (&p); }
        T* operator->() const { return p; }
        explicit operator bool() const { return p != nullptr; }
    };

    struct ComScope
    {
        HRESULT hr;
        ComScope() : hr (CoInitializeEx (nullptr, COINIT_MULTITHREADED)) {}
        ~ComScope() { if (SUCCEEDED (hr)) CoUninitialize(); }
    };

    // PKEY_Device_FriendlyName and the WAVEFORMATEXTENSIBLE sub formats, without the headers that define them
    const PROPERTYKEY kFriendlyName = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
    const GUID kSubFloat = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
    const GUID kSubPcm   = { 0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
    constexpr WORD kTagPcm = 1, kTagFloat = 3, kTagExtensible = 0xFFFE;

    std::string toUtf8 (const wchar_t* w)
    {
        if (w == nullptr) return {};
        const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        if (n <= 1) return {};
        std::string s (static_cast<size_t> (n - 1), '\0');
        WideCharToMultiByte (CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
        return s;
    }
    std::wstring toWide (const std::string& s)
    {
        const int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
        if (n <= 1) return {};
        std::wstring w (static_cast<size_t> (n - 1), L'\0');
        MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, &w[0], n);
        return w;
    }
    std::string hex (HRESULT hr)
    {
        char b[16];
        std::snprintf (b, sizeof (b), "0x%08lX", static_cast<unsigned long> (hr));
        return b;
    }
    std::string deviceId (IMMDevice* d)
    {
        LPWSTR w = nullptr;
        std::string r;
        if (d != nullptr && SUCCEEDED (d->GetId (&w))) { r = toUtf8 (w); CoTaskMemFree (w); }
        return r;
    }
    std::string friendlyName (IMMDevice* d)
    {
        ComPtr<IPropertyStore> ps;
        if (d == nullptr || FAILED (d->OpenPropertyStore (STGM_READ, ps.put()))) return {};
        PROPVARIANT v;
        PropVariantInit (&v);
        std::string r;
        if (SUCCEEDED (ps->GetValue (kFriendlyName, &v)) && v.vt == VT_LPWSTR) r = toUtf8 (v.pwszVal);
        PropVariantClear (&v);
        return r;
    }
    bool createEnumerator (ComPtr<IMMDeviceEnumerator>& en, std::string& error)
    {
        const HRESULT hr = CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), en.putVoid());
        if (FAILED (hr)) error = "Windows nie udostępnia listy urządzeń audio (" + hex (hr) + ").";
        return SUCCEEDED (hr);
    }
}

struct SystemAudioCapture::Impl
{
    explicit Impl (monitor::AsyncSource& t) : target (t) { wake = CreateEventW (nullptr, FALSE, FALSE, nullptr); }
    ~Impl() { stop(); if (wake != nullptr) CloseHandle (wake); }

    void start (const std::string& id)
    {
        stop();
        wantedId = id;
        stopFlag = false;
        {
            std::lock_guard<std::mutex> g (lock);
            st = Status();
            st.followsDefault = id.empty();
        }
        started = true;
        thread = std::thread ([this] { run(); });
    }
    void stop()
    {
        if (! thread.joinable()) { started = false; return; }
        stopFlag = true;
        SetEvent (wake);
        thread.join();
        started = false;
        std::lock_guard<std::mutex> g (lock);
        st.running = false;
    }
    void setError (const std::string& e)
    {
        std::lock_guard<std::mutex> g (lock);
        st.error = e;
        st.running = false;
    }

    void run()
    {
        ComScope com;
        // the "Pro Audio" class of the multimedia scheduler, when avrt.dll is there
        HMODULE avrt = LoadLibraryW (L"avrt.dll");
        HANDLE mmcss = nullptr;
        if (avrt != nullptr)
        {
            using SetFn = HANDLE (WINAPI*) (LPCWSTR, LPDWORD);
            if (auto fn = reinterpret_cast<SetFn> (reinterpret_cast<void*> (GetProcAddress (avrt, "AvSetMmThreadCharacteristicsW"))))
            {
                DWORD index = 0;
                mmcss = fn (L"Pro Audio", &index);
            }
        }
        if (mmcss == nullptr) SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        LARGE_INTEGER qf;
        QueryPerformanceFrequency (&qf);

        while (! stopFlag.load())
        {
            std::string err;
            const bool clean = session (err, static_cast<double> (qf.QuadPart));
            if (stopFlag.load()) break;
            {
                std::lock_guard<std::mutex> g (lock);
                st.error = err;
                st.running = false;
                ++st.restarts;
            }
            WaitForSingleObject (wake, clean ? 50 : 1000);   // a lost device: try again in a moment
        }
        if (mmcss != nullptr && avrt != nullptr)
        {
            using RevertFn = BOOL (WINAPI*) (HANDLE);
            if (auto fn = reinterpret_cast<RevertFn> (reinterpret_cast<void*> (GetProcAddress (avrt, "AvRevertMmThreadCharacteristics")))) fn (mmcss);
        }
        if (avrt != nullptr) FreeLibrary (avrt);
    }

    // one connection to one output; returns false after an error, true after a stop or a change
    bool session (std::string& err, double qpcFrequency)
    {
        ComPtr<IMMDeviceEnumerator> en;
        if (! createEnumerator (en, err)) return false;
        ComPtr<IMMDevice> dev;
        const bool follow = wantedId.empty();
        HRESULT hr = follow ? en->GetDefaultAudioEndpoint (eRender, eConsole, dev.put())
                            : en->GetDevice (toWide (wantedId).c_str(), dev.put());
        if (FAILED (hr)) { err = follow ? "Windows nie ma domyślnego wyjścia audio." : "Wybranego wyjścia Windows nie ma (odłączone?)."; return false; }
        const std::string id = deviceId (dev.p), name = friendlyName (dev.p);

        ComPtr<IAudioClient> cap;
        hr = dev->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, cap.putVoid());
        if (FAILED (hr)) { err = "Nie mogę otworzyć wyjścia \"" + name + "\" (" + hex (hr) + ")."; return false; }
        WAVEFORMATEX* wf = nullptr;
        hr = cap->GetMixFormat (&wf);
        if (FAILED (hr) || wf == nullptr) { err = "Wyjście \"" + name + "\" nie podaje formatu (" + hex (hr) + ")."; return false; }
        struct FreeFormat { WAVEFORMATEX* f; ~FreeFormat() { CoTaskMemFree (f); } } freeFormat { wf };

        const int channels = wf->nChannels, bits = wf->wBitsPerSample;
        std::uint32_t mask = 0;
        bool isFloat = wf->wFormatTag == kTagFloat, isPcm = wf->wFormatTag == kTagPcm;
        if (wf->wFormatTag == kTagExtensible && wf->cbSize >= 22)
        {
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*> (wf);
            mask = ext->dwChannelMask;
            isFloat = IsEqualGUID (ext->SubFormat, kSubFloat) != 0;
            isPcm = IsEqualGUID (ext->SubFormat, kSubPcm) != 0;
        }
        monitor::SampleType type;
        if (isFloat && bits == 32) type = monitor::SampleType::Float32;
        else if (isPcm && bits == 16) type = monitor::SampleType::Int16;
        else if (isPcm && bits == 24) type = monitor::SampleType::Int24;
        else if (isPcm && bits == 32) type = monitor::SampleType::Int32;
        else { err = "Nieobsługiwany format wyjścia \"" + name + "\" (" + std::to_string (bits) + " bit)."; return false; }
        if (channels < 1 || channels > 32) { err = "Nieobsługiwana liczba kanałów: " + std::to_string (channels) + "."; return false; }

        // event driven when Windows allows it for loopback (Windows 10 1703 and later), polling otherwise
        constexpr REFERENCE_TIME kBuffer = 2000000;          // 200 ms
        HANDLE ev = CreateEventW (nullptr, FALSE, FALSE, nullptr);
        struct CloseEvent { HANDLE h; ~CloseEvent() { if (h != nullptr) CloseHandle (h); } } closeEvent { ev };
        bool eventDriven = false;
        hr = cap->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, kBuffer, 0, wf, nullptr);
        if (SUCCEEDED (hr)) eventDriven = SUCCEEDED (cap->SetEventHandle (ev));
        if (FAILED (hr))
        {
            hr = dev->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, cap.putVoid());
            if (SUCCEEDED (hr)) hr = cap->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, kBuffer, 0, wf, nullptr);
        }
        if (FAILED (hr)) { err = "Windows nie pozwala nagrywać wyjścia \"" + name + "\" (" + hex (hr) + ")."; return false; }
        ComPtr<IAudioCaptureClient> cc;
        hr = cap->GetService (__uuidof (IAudioCaptureClient), cc.putVoid());
        if (FAILED (hr)) { err = "Brak usługi nagrywania dla \"" + name + "\" (" + hex (hr) + ")."; return false; }

        // silence played on the same output keeps the loopback stream running when nothing plays
        ComPtr<IAudioClient> ren;
        ComPtr<IAudioRenderClient> rc;
        UINT32 renFrames = 0;
        bool keepAlive = SUCCEEDED (dev->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, ren.putVoid()))
                         && SUCCEEDED (ren->Initialize (AUDCLNT_SHAREMODE_SHARED, 0, kBuffer, 0, wf, nullptr))
                         && SUCCEEDED (ren->GetBufferSize (&renFrames))
                         && SUCCEEDED (ren->GetService (__uuidof (IAudioRenderClient), rc.putVoid()));
        auto feedSilence = [&]
        {
            UINT32 pad = 0;
            if (FAILED (ren->GetCurrentPadding (&pad)) || pad >= renFrames) return;
            BYTE* b = nullptr;
            const UINT32 n = renFrames - pad;
            if (SUCCEEDED (rc->GetBuffer (n, &b))) rc->ReleaseBuffer (n, AUDCLNT_BUFFERFLAGS_SILENT);
        };
        if (keepAlive)
        {
            feedSilence();
            keepAlive = SUCCEEDED (ren->Start());
        }

        target.setInputRate (static_cast<double> (wf->nSamplesPerSec));
        target.requestReset();
        hr = cap->Start();
        if (FAILED (hr)) { err = "Nagrywanie wyjścia \"" + name + "\" nie startuje (" + hex (hr) + ")."; if (keepAlive) ren->Stop(); return false; }
        {
            std::lock_guard<std::mutex> g (lock);
            st.running = true;
            st.endpointId = id;
            st.endpointName = name;
            st.sampleRate = wf->nSamplesPerSec;
            st.channels = channels;
            st.format = std::to_string (wf->nSamplesPerSec) + " Hz, " + std::to_string (channels) + (channels == 1 ? " kanał" : (channels < 5 ? " kanały" : " kanałów"))
                        + (type == monitor::SampleType::Float32 ? ", float 32 bit" : ", PCM " + std::to_string (bits) + " bit");
            st.eventDriven = eventDriven;
            st.keepAlive = keepAlive;
            st.error.clear();
        }

        // QPC time stamps of WASAPI -> the monotonic clock of AsyncSource
        LARGE_INTEGER qc;
        QueryPerformanceCounter (&qc);
        const double offset = monitor::AsyncSource::monotonicSeconds() - static_cast<double> (qc.QuadPart) / qpcFrequency;
        const auto dm = monitor::stereoDownmix (channels, mask);
        std::vector<float> lr (static_cast<size_t> (wf->nSamplesPerSec) * 2, 0.0f);
        long long packets = 0, silent = 0, glitches = 0, frames = 0;
        ULONGLONG lastCheck = GetTickCount64(), lastStatus = lastCheck;
        bool clean = true, firstPacket = true;
        HANDLE waits[2] = { ev, wake };

        while (! stopFlag.load())
        {
            WaitForMultipleObjects (2, waits, FALSE, eventDriven ? 100 : 10);
            if (stopFlag.load()) break;
            if (keepAlive) feedSilence();
            bool lost = false;
            for (;;)
            {
                UINT32 next = 0;
                hr = cc->GetNextPacketSize (&next);
                if (FAILED (hr)) { lost = true; break; }
                if (next == 0) break;
                BYTE* data = nullptr;
                UINT32 n = 0;
                DWORD flags = 0;
                UINT64 devPos = 0, qpcPos = 0;
                hr = cc->GetBuffer (&data, &n, &flags, &devPos, &qpcPos);
                if (FAILED (hr)) { lost = true; break; }
                const double t = (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) == 0 && qpcPos != 0 ? static_cast<double> (qpcPos) * 1e-7 + offset : -1.0;
                if (n > 0)
                {
                    if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr)
                    {
                        target.pushSilence (static_cast<int> (n), t);
                        ++silent;
                    }
                    else
                    {
                        if (lr.size() < static_cast<size_t> (n) * 2) lr.resize (static_cast<size_t> (n) * 2);
                        monitor::toStereo (data, static_cast<int> (n), channels, type, dm, lr.data());
                        target.pushInterleaved (lr.data(), static_cast<int> (n), t);
                    }
                }
                if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) != 0 && ! firstPacket) ++glitches;
                firstPacket = false;
                cc->ReleaseBuffer (n);
                ++packets;
                frames += n;
            }
            if (lost) { err = "Wyjście \"" + name + "\" zmieniło format albo zostało odłączone - łączę ponownie."; clean = false; break; }
            const ULONGLONG now = GetTickCount64();
            if (follow && now - lastCheck > 1000)
            {
                lastCheck = now;
                ComPtr<IMMDevice> d2;
                if (SUCCEEDED (en->GetDefaultAudioEndpoint (eRender, eConsole, d2.put())) && deviceId (d2.p) != id)
                {
                    err = "Domyślne wyjście Windows się zmieniło - przechodzę na nowe.";
                    break;
                }
            }
            if (now - lastStatus > 200)
            {
                lastStatus = now;
                std::lock_guard<std::mutex> g (lock);
                st.packets = packets;
                st.silentPackets = silent;
                st.glitches = glitches;
                st.frames = frames;
            }
        }
        cap->Stop();
        if (keepAlive) ren->Stop();
        return clean;
    }

    monitor::AsyncSource& target;
    std::thread thread;
    std::atomic<bool> stopFlag { false }, started { false };
    HANDLE wake = nullptr;
    std::string wantedId;
    mutable std::mutex lock;
    Status st;
};

bool SystemAudioCapture::available() noexcept { return true; }

std::vector<RenderEndpoint> SystemAudioCapture::listOutputs (std::string& error)
{
    std::vector<RenderEndpoint> out;
    // a thread of its own: COM in the multithreaded apartment, whatever the message thread uses
    std::thread t ([&]
    {
        ComScope com;
        ComPtr<IMMDeviceEnumerator> en;
        if (! createEnumerator (en, error)) return;
        std::string def;
        {
            ComPtr<IMMDevice> d;
            if (SUCCEEDED (en->GetDefaultAudioEndpoint (eRender, eConsole, d.put()))) def = deviceId (d.p);
        }
        ComPtr<IMMDeviceCollection> col;
        if (FAILED (en->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, col.put()))) { error = "Windows nie podał listy wyjść audio."; return; }
        UINT count = 0;
        col->GetCount (&count);
        for (UINT i = 0; i < count; ++i)
        {
            ComPtr<IMMDevice> d;
            if (FAILED (col->Item (i, d.put()))) continue;
            RenderEndpoint e;
            e.id = deviceId (d.p);
            e.name = friendlyName (d.p);
            e.isDefault = ! def.empty() && e.id == def;
            out.push_back (e);
        }
    });
    t.join();
    return out;
}

#else   // not Windows: the sound of the system is not captured here

struct SystemAudioCapture::Impl
{
    explicit Impl (monitor::AsyncSource& t) : target (t) {}
    monitor::AsyncSource& target;
    Status st;
    void start (const std::string&) { st.error = "Dźwięk systemowy WASAPI działa tylko w Windows."; }
    void stop() {}
    std::atomic<bool> started { false };
    std::mutex lock;
};

bool SystemAudioCapture::available() noexcept { return false; }

std::vector<RenderEndpoint> SystemAudioCapture::listOutputs (std::string& error)
{
    error = "Dźwięk systemowy WASAPI działa tylko w Windows.";
    return {};
}

#endif

SystemAudioCapture::SystemAudioCapture (monitor::AsyncSource& target) : impl (std::make_unique<Impl> (target)) {}
SystemAudioCapture::~SystemAudioCapture() { impl->stop(); }
void SystemAudioCapture::start (const std::string& endpointId) { impl->start (endpointId); }
void SystemAudioCapture::stop() { impl->stop(); }
bool SystemAudioCapture::isStarted() const noexcept { return impl->started.load(); }

SystemAudioCapture::Status SystemAudioCapture::status() const
{
    std::lock_guard<std::mutex> g (impl->lock);
    return impl->st;
}

} // namespace mateo::platform
