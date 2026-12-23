// M∞ Mateo Infinity Pro - shared preferences
#include "Settings.h"

namespace mateo
{

juce::File& GlobalSettings::testFile()
{
    static juce::File f;
    return f;
}

void GlobalSettings::useFileForTesting (const juce::File& f) { testFile() = f; }

GlobalSettings& GlobalSettings::get()
{
    static GlobalSettings s;
    return s;
}

GlobalSettings::GlobalSettings() {}

juce::PropertiesFile& GlobalSettings::props()
{
    if (pf == nullptr)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Mateo Infinity Pro";
        o.filenameSuffix = "settings";
        o.folderName = "Mateo";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 0;
        if (testFile() != juce::File())
            pf = std::make_unique<juce::PropertiesFile> (testFile(), o);
        else
            pf = std::make_unique<juce::PropertiesFile> (o);
    }
    return *pf;
}

juce::File GlobalSettings::file() { return props().getFile(); }

int GlobalSettings::loudnessTargetMode() { return juce::jlimit (0, 2, props().getIntValue ("loudTarget", 1)); }
double GlobalSettings::customTargetLufs() { return juce::jlimit (-36.0, -6.0, props().getDoubleValue ("loudCustom", -16.0)); }

double GlobalSettings::loudnessTargetLufs()
{
    switch (loudnessTargetMode())
    {
        case 0: return -23.0;
        case 1: return -14.0;
        default: return customTargetLufs();
    }
}

void GlobalSettings::setLoudnessTarget (int mode, double customLufs)
{
    props().setValue ("loudTarget", juce::jlimit (0, 2, mode));
    props().setValue ("loudCustom", juce::jlimit (-36.0, -6.0, customLufs));
    props().saveIfNeeded();
}

double GlobalSettings::truePeakCeiling() { return juce::jlimit (-6.0, 0.0, props().getDoubleValue ("tpCeiling", -1.0)); }

void GlobalSettings::setTruePeakCeiling (double dbtp)
{
    props().setValue ("tpCeiling", juce::jlimit (-6.0, 0.0, dbtp));
    props().saveIfNeeded();
}

GlobalSettings::LoopbackRecord GlobalSettings::loopback()
{
    LoopbackRecord r;
    auto& p = props();
    r.valid = p.getBoolValue ("loopValid", false);
    r.latencySamples = p.getDoubleValue ("loopLatency", 0.0);
    r.sampleRate = p.getDoubleValue ("loopRate", 0.0);
    r.gainDb = p.getDoubleValue ("loopGain", 0.0);
    r.noiseDbfs = p.getDoubleValue ("loopNoise", -200.0);
    r.inverted = p.getBoolValue ("loopInverted", false);
    r.device = p.getValue ("loopDevice");
    r.when = p.getValue ("loopWhen");
    r.outChannel = p.getIntValue ("loopOut", -1);
    r.inChannel = p.getIntValue ("loopIn", -1);
    return r;
}

void GlobalSettings::setLoopback (const LoopbackRecord& r)
{
    auto& p = props();
    p.setValue ("loopValid", r.valid);
    p.setValue ("loopLatency", r.latencySamples);
    p.setValue ("loopRate", r.sampleRate);
    p.setValue ("loopGain", r.gainDb);
    p.setValue ("loopNoise", r.noiseDbfs);
    p.setValue ("loopInverted", r.inverted);
    p.setValue ("loopDevice", r.device);
    p.setValue ("loopWhen", r.when);
    p.setValue ("loopOut", r.outChannel);
    p.setValue ("loopIn", r.inChannel);
    p.saveIfNeeded();
}

int GlobalSettings::loopbackOutChannel() { return props().getIntValue ("loopChoiceOut", -1); }
int GlobalSettings::loopbackInChannel() { return props().getIntValue ("loopChoiceIn", -1); }
double GlobalSettings::loopbackLevelDb() { return juce::jlimit (-40.0, -12.0, props().getDoubleValue ("loopChoiceLevel", -30.0)); }

void GlobalSettings::setLoopbackChoice (int outChannel, int inChannel, double levelDb)
{
    props().setValue ("loopChoiceOut", outChannel);
    props().setValue ("loopChoiceIn", inChannel);
    props().setValue ("loopChoiceLevel", juce::jlimit (-40.0, -12.0, levelDb));
    props().saveIfNeeded();
}

GlobalSettings::ProgramSource GlobalSettings::programSource()
{
    ProgramSource s;
    s.kind = juce::jlimit (0, 1, props().getIntValue ("programSource", 0));
    s.inputChannel = juce::jmax (0, props().getIntValue ("programInput", 0));
    s.endpointId = props().getValue ("programEndpoint");
    s.endpointName = props().getValue ("programEndpointName");
    return s;
}

void GlobalSettings::setProgramSource (const ProgramSource& s)
{
    props().setValue ("programSource", juce::jlimit (0, 1, s.kind));
    props().setValue ("programInput", juce::jmax (0, s.inputChannel));
    props().setValue ("programEndpoint", s.endpointId);
    props().setValue ("programEndpointName", s.endpointName);
    props().saveIfNeeded();
}

} // namespace mateo
