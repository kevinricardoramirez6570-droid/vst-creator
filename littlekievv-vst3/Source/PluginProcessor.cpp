#include "PluginProcessor.h"
#include "PluginEditor.h"

static inline float dbToLin(float db) { return std::pow(10.0f, db / 20.0f); }
static inline float linToDb(float x) { return x <= 1e-6f ? -60.0f : 20.0f * std::log10(x); }

LittlekievvAudioProcessor::LittlekievvAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createParams()) {}

juce::AudioProcessorValueTreeState::ParameterLayout LittlekievvAudioProcessor::createParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>("inputGain", "Input Gain", -12.f, 24.f, 1.10f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("ceiling", "Ceiling", -12.f, 0.5f, -0.30f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("lookahead", "Lookahead ms", 0.1f, 10.f, 2.20f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("attack", "Attack ms", 0.1f, 100.f, 12.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("release", "Release ms", 5.f, 1000.f, 140.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("output", "Output", -24.f, 6.f, 0.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipDrive", "Clip Drive", 0.f, 18.f, 3.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipCeil", "Clip Ceiling", -12.f, 0.f, -0.80f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipSoft", "Clip Softness", 0.f, 100.f, 32.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipMix", "Clip Mix", 0.f, 100.f, 100.0f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("clipMode", "Clip Mode", juce::StringArray{"Hard","Soft Tanh","Cubic","Tape"}, 1));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("xoLow", "Low/Mid Freq", 60.f, 600.f, 180.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("xoHigh", "Mid/High Freq", 1000.f, 10000.f, 3200.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("lowWidth", "Low Width", 0.f, 200.f, 45.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("midWidth", "Mid Width", 0.f, 200.f, 108.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("highWidth", "High Width", 0.f, 200.f, 142.0f));
    return { p.begin(), p.end() };
}

void LittlekievvAudioProcessor::prepareToPlay(double sr, int) {
    xoLow.prepare(sr, apvts.getRawParameterValue("xoLow")->load());
    xoHigh.prepare(sr, apvts.getRawParameterValue("xoHigh")->load());
    limiter.prepare(sr, apvts.getRawParameterValue("lookahead")->load());
}

bool LittlekievvAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void LittlekievvAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const double sr = getSampleRate();

    const float inG = dbToLin(apvts.getRawParameterValue("inputGain")->load());
    const float outG = dbToLin(apvts.getRawParameterValue("output")->load());
    const float ceilL = dbToLin(apvts.getRawParameterValue("ceiling")->load());
    const float atk = apvts.getRawParameterValue("attack")->load();
    const float rel = apvts.getRawParameterValue("release")->load();
    const float cDrive = dbToLin(apvts.getRawParameterValue("clipDrive")->load());
    const float cCeil = dbToLin(apvts.getRawParameterValue("clipCeil")->load());
    const float cSoft = apvts.getRawParameterValue("clipSoft")->load() * 0.01f;
    const float cMix = apvts.getRawParameterValue("clipMix")->load() * 0.01f;
    const int cMode = static_cast<int>(apvts.getRawParameterValue("clipMode")->load());
    const float lowW = apvts.getRawParameterValue("lowWidth")->load() * 0.01f;
    const float midW = apvts.getRawParameterValue("midWidth")->load() * 0.01f;
    const float highW = apvts.getRawParameterValue("highWidth")->load() * 0.01f;

    xoLow.prepare(sr, apvts.getRawParameterValue("xoLow")->load());
    xoHigh.prepare(sr, apvts.getRawParameterValue("xoHigh")->load());
    limiter.setTimes(sr, atk, rel);

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getWritePointer(1);
    float peak = 0.0f, sumSq = 0.0f;

    for (int i = 0; i < buffer.getNumSamples(); ++i) {
        float l = L[i] * inG;
        float r = R[i] * inG;

        // 1. Clipper
        if (cMix > 0.001f) {
            float clL = littlekievv::ClipperStage::processSample(l, cDrive, cCeil, cSoft, cMode);
            float clR = littlekievv::ClipperStage::processSample(r, cDrive, cCeil, cSoft, cMode);
            l = l * (1.f - cMix) + clL * cMix;
            r = r * (1.f - cMix) + clR * cMix;
        }

        // 2. 3-Band M/S Stereo Imager
        float lowL, lowR, remL, remR, midL, midR, hiL, hiR;
        xoLow.process(l, r, lowL, lowR, remL, remR);
        xoHigh.process(remL, remR, midL, midR, hiL, hiR);
        auto widthMS = [](float& a, float& b, float w) {
            float m = 0.5f * (a + b), s = 0.5f * (a - b) * w;
            a = m + s; b = m - s;
        };
        widthMS(lowL, lowR, lowW);
        widthMS(midL, midR, midW);
        widthMS(hiL, hiR, highW);
        l = lowL + midL + hiL;
        r = lowR + midR + hiR;

        // 3. Lookahead Limiter
        limiter.process(l, r, ceilL);
        l *= outG; r *= outG;

        L[i] = l; R[i] = r;
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        sumSq += 0.5f * (l * l + r * r);
    }

    const float pDb = linToDb(peak);
    meterPeakDb.store(pDb);
    meterRmsDb.store(linToDb(std::sqrt(sumSq / std::max(1, buffer.getNumSamples()))));
    meterGrDb.store(limiter.currentGrDb);
    if (pDb >= -0.15f) warningClip.store(true);
}

void LittlekievvAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void LittlekievvAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* LittlekievvAudioProcessor::createEditor() {
    return new LittlekievvAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new LittlekievvAudioProcessor();
}
