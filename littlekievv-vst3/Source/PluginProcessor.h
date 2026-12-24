#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DspEngine.h"
#include <atomic>

class LittlekievvAudioProcessor : public juce::AudioProcessor {
public:
    LittlekievvAudioProcessor();
    ~LittlekievvAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "littlekievv"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> meterPeakDb { -60.0f };
    std::atomic<float> meterRmsDb  { -60.0f };
    std::atomic<float> meterGrDb   { 0.0f };
    std::atomic<bool>  warningClip { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParams();
    littlekievv::CrossoverLR2 xoLow, xoHigh;
    littlekievv::LookaheadLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LittlekievvAudioProcessor)
};
