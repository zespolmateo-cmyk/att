// M∞ Mateo Infinity Pro - preferences shared by every instance and by the Standalone program
// (%APPDATA%\Mateo\Mateo Infinity Pro.settings). Message thread only.
#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace mateo
{

class GlobalSettings
{
public:
    static GlobalSettings& get();
    static void useFileForTesting (const juce::File& f);   // before the first get()

    // loudness target shown on the meters: 0 = EBU R128 (-23 LUFS), 1 = streaming (-14 LUFS), 2 = own value
    int loudnessTargetMode();
    double loudnessTargetLufs();
    double customTargetLufs();
    void setLoudnessTarget (int mode, double customLufs);

    // true peak ceiling for warnings on the meters
    double truePeakCeiling();
    void setTruePeakCeiling (double dbtp);

    // last loopback test (used to align acoustic measurements in etap M4)
    struct LoopbackRecord
    {
        bool valid = false;
        double latencySamples = 0.0, sampleRate = 0.0, gainDb = 0.0, noiseDbfs = -200.0;
        bool inverted = false;
        juce::String device, when;
        int outChannel = -1, inChannel = -1;
    };
    LoopbackRecord loopback();
    void setLoopback (const LoopbackRecord& r);
    // channels chosen for the test (kept even when no test has been run)
    int loopbackOutChannel();
    int loopbackInChannel();
    double loopbackLevelDb();
    void setLoopbackChoice (int outChannel, int inChannel, double levelDb);

    // etap M8: what the Standalone program plays - 0: a pair of inputs of the audio interface
    // (TotalMix Loopback), 1: the sound of Windows (WASAPI loopback of a Windows output)
    struct ProgramSource
    {
        int kind = 0;
        int inputChannel = 0;              // left input of the pair (device channel, 0 = input 1)
        juce::String endpointId, endpointName;   // Windows output; empty id = the default one
    };
    ProgramSource programSource();
    void setProgramSource (const ProgramSource& s);

    juce::File file();

private:
    GlobalSettings();
    juce::PropertiesFile& props();
    std::unique_ptr<juce::PropertiesFile> pf;
    static juce::File& testFile();
};

} // namespace mateo
