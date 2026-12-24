#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DspEngine.h"
#include <atomic>
#include <array>

struct ReferenceStats {
    bool loaded = false;
    juce::String name;
    float integratedLufs = -14.0f;
    float rmsDb = -16.0f;
    float peakDb = -0.3f;
    float crestDb = 12.0f;
    littlekievv::KeyResult key;
};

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

    void resetMeters();
    void clearClipWarning();
    bool loadReferenceFile(const juce::File& file);
    void applyReferenceMatch();

    juce::AudioProcessorValueTreeState apvts;

    // Live atomic metering readouts
    std::atomic<float> meterInL { -60.0f }, meterInR { -60.0f };
    std::atomic<float> meterPeakL { -60.0f }, meterPeakR { -60.0f };
    std::atomic<float> meterPeakHold { -60.0f };
    std::atomic<float> meterRmsL { -60.0f }, meterRmsR { -60.0f };
    std::atomic<float> meterRmsDb { -60.0f };
    std::atomic<float> meterLufsMom { -60.0f };
    std::atomic<float> meterLufsShort { -60.0f };
    std::atomic<float> meterLufsInt { -60.0f };
    std::atomic<float> meterGrDb { 0.0f };
    std::atomic<float> meterGrPeakDb { 0.0f };
    std::atomic<float> meterClipGrDb { 0.0f };
    std::atomic<float> meterCorr { 1.0f };
    std::atomic<float> lastClipInDb { -36.0f };
    std::atomic<float> lastClipOutDb { -36.0f };
    std::atomic<bool>  warningClip { false };
    std::atomic<float> warningPeakDb { -60.0f };

    // Ring buffers for oscilloscope / histogram / FFT (lock-free SPSC)
    static constexpr int kHistSize = 200;
    std::array<float, kHistSize> histWave {};
    std::array<float, kHistSize> histPeak {};
    std::array<float, kHistSize> histGr {};
    std::array<float, kHistSize> histLufs {};
    std::array<float, kHistSize> histRms {};
    std::array<float, kHistSize> histClipIn {};
    std::array<float, kHistSize> histClipOut {};
    std::atomic<int> histHead { 0 };

    static constexpr int kScopeSize = 256;
    std::array<float, kScopeSize> scopeL {};
    std::array<float, kScopeSize> scopeR {};

    static constexpr int kFftSize = 1024;
    std::array<float, kFftSize> fftRing {};
    std::atomic<int> fftWrite { 0 };
    double currentSampleRate = 48000.0;

    ReferenceStats refStats;
    juce::SpinLock refLock;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParams();
    littlekievv::CrossoverFilter xoLow, xoHigh, sideMonoFilter;
    littlekievv::LookaheadLimiter limiter;
    littlekievv::KWeightHP kWeight;

    // Metering accumulators
    double intEnergySum = 0.0;
    long long intEnergyCount = 0;
    std::array<float, 10> momBuf {};
    int momIdx = 0;
    std::array<float, 75> shortBuf {};
    int shortIdx = 0;
    int blockSampleAcc = 0;
    float blockPeakL = 0.0f, blockPeakR = 0.0f, blockInL = 0.0f, blockInR = 0.0f;
    float blockRmsSq = 0.0f, blockRmsLSq = 0.0f, blockRmsRSq = 0.0f, blockKWeight = 0.0f;
    float blockGrMax = 0.0f, blockClipIn = 0.0f, blockClipOut = 0.0f;
    float blockDot = 0.0f, blockLL = 0.0f, blockRR = 0.0f;
    int scopeIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LittlekievvAudioProcessor)
};
