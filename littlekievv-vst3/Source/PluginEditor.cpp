#include "PluginEditor.h"

LittlekievvAudioProcessorEditor::LittlekievvAudioProcessorEditor(LittlekievvAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p) {
    setSize(960, 520);
    auto setup = [this](juce::Slider& s) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
        s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xff38bdf8));
        addAndMakeVisible(s);
    };
    setup(inKnob); setup(ceilKnob); setup(relKnob); setup(driveKnob);
    setup(lowWKnob); setup(midWKnob); setup(highWKnob); setup(outKnob);

    aIn = std::make_unique<Attachment>(proc.apvts, "inputGain", inKnob);
    aCeil = std::make_unique<Attachment>(proc.apvts, "ceiling", ceilKnob);
    aRel = std::make_unique<Attachment>(proc.apvts, "release", relKnob);
    aDrive = std::make_unique<Attachment>(proc.apvts, "clipDrive", driveKnob);
    aLowW = std::make_unique<Attachment>(proc.apvts, "lowWidth", lowWKnob);
    aMidW = std::make_unique<Attachment>(proc.apvts, "midWidth", midWKnob);
    aHighW = std::make_unique<Attachment>(proc.apvts, "highWidth", highWKnob);
    aOut = std::make_unique<Attachment>(proc.apvts, "output", outKnob);
    startTimerHz(30);
}

void LittlekievvAudioProcessorEditor::timerCallback() { repaint(); }

void LittlekievvAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff0b0d12));
    g.setColour(juce::Colour(0xff141820));
    g.fillRect(0, 0, getWidth(), 54);
    g.setColour(juce::Colour(0xffe2e8f0));
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("littlekievv", 24, 10, 260, 34, juce::Justification::left);

    if (proc.warningClip.load()) {
        g.setColour(juce::Colour(0xdce11d48));
        g.fillRoundedRectangle(24.f, 70.f, 150.f, 34.f, 4.f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText("WARNING dB", 24, 70, 150, 34, juce::Justification::centred);
    }

    g.setColour(juce::Colour(0xff94a3b8));
    g.setFont(juce::FontOptions(13.0f));
    juce::String stats = "Peak: " + juce::String(proc.meterPeakDb.load(), 1)
        + " dB   RMS: " + juce::String(proc.meterRmsDb.load(), 1)
        + " dB   GR: -" + juce::String(proc.meterGrDb.load(), 1) + " dB";
    g.drawText(stats, getWidth() - 390, 16, 366, 24, juce::Justification::right);
}

void LittlekievvAudioProcessorEditor::resized() {
    const int y = 340, w = 104, h = 112, gap = 12;
    inKnob.setBounds(24 + (w+gap)*0, y, w, h);
    driveKnob.setBounds(24 + (w+gap)*1, y, w, h);
    ceilKnob.setBounds(24 + (w+gap)*2, y, w, h);
    relKnob.setBounds(24 + (w+gap)*3, y, w, h);
    lowWKnob.setBounds(24 + (w+gap)*4, y, w, h);
    midWKnob.setBounds(24 + (w+gap)*5, y, w, h);
    highWKnob.setBounds(24 + (w+gap)*6, y, w, h);
    outKnob.setBounds(24 + (w+gap)*7, y, w, h);
}
