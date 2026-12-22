// M∞ Mateo Infinity Pro - the sound of Windows for the Standalone program (etap M8)
//
// WASAPI loopback: a capture stream on a Windows output (the default one, following its changes, or
// a chosen one) in shared mode, with a silent render stream on the same output to keep it running
// when nothing plays (loopback gives no packets for an output with no stream). Packets carry the QPC
// time of their first frame; they go to an AsyncSource, which takes them to the clock of the audio
// interface. Only Windows: elsewhere available() is false and nothing starts.
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace mateo::monitor { class AsyncSource; }

namespace mateo::platform
{

struct RenderEndpoint
{
    std::string id, name;           // UTF-8
    bool isDefault = false;
};

class SystemAudioCapture
{
public:
    static bool available() noexcept;                                   // compiled for Windows
    static std::vector<RenderEndpoint> listOutputs (std::string& error); // active Windows outputs

    struct Status
    {
        bool running = false, followsDefault = true, eventDriven = false, keepAlive = false;
        std::string endpointId, endpointName, format, error;   // UTF-8, Polish messages
        double sampleRate = 0.0;
        int channels = 0;
        long long packets = 0, silentPackets = 0, glitches = 0, restarts = 0, frames = 0;
    };

    explicit SystemAudioCapture (monitor::AsyncSource& target);
    ~SystemAudioCapture();

    void start (const std::string& endpointId);     // "" = the Windows default output
    void stop();
    bool isStarted() const noexcept;
    Status status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace mateo::platform
