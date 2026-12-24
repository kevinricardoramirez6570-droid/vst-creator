#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class LittlekievvAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit LittlekievvAudioProcessorEditor(LittlekievvAudioProcessor&);
    ~LittlekievvAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    LittlekievvAudioProcessor& proc;
    juce::Slider inKnob, ceilKnob, relKnob, driveKnob, lowWKnob, midWKnob, highWKnob, outKnob;
    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<Attachment> aIn, aCeil, aRel, aDrive, aLowW, aMidW, aHighW, aOut;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LittlekievvAudioProcessorEditor)
};
