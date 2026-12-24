#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class MetallicKnobLookAndFeel : public juce::LookAndFeel_V4 {
public:
    juce::Colour accentColour { 0xff38bdf8 };
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider&) override;
};

class LittlekievvAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        public juce::FileDragAndDropTarget,
                                        private juce::Timer {
public:
    explicit LittlekievvAudioProcessorEditor(LittlekievvAudioProcessor&);
    ~LittlekievvAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    enum Page { LimiterPage = 0, ClipperPage, ImagerPage, MeterPage, GraphicPage, ReferencePage };
    enum DragMode { None = 0, XoLow, XoHigh, BandLow, BandMid, BandHigh };

    void timerCallback() override;
    void setPage(Page p);
    void computeFFTAndKey();
    void configureKnob(juce::Slider& s, MetallicKnobLookAndFeel& lnf, const juce::String& suffix);
    void layoutKnobs();

    void drawChassis(juce::Graphics& g);
    void drawMeterRail(juce::Graphics& g, juce::Rectangle<float> r, bool isOutput);
    void drawLimiterPage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawClipperPage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawImagerPage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawMeterPage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawGraphicPage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawReferencePage(juce::Graphics& g, juce::Rectangle<float> stage);
    void drawKnobLabels(juce::Graphics& g);

    LittlekievvAudioProcessor& proc;
    Page activePage = LimiterPage;
    DragMode dragMode = None;
    juce::Rectangle<float> mainStageBounds;
    juce::Rectangle<float> imagerCanvasBounds;
    juce::Rectangle<float> warningRect;

    // Top nav buttons
    juce::TextButton tabButtons[6];
    juce::TextButton bypassBtn { "Active" };
    juce::TextButton orderBtn { "Clip -> Limit" };
    juce::TextButton limOnBtn { "Limiter ON" };
    juce::TextButton clipOnBtn { "Clipper ON" };
    juce::TextButton imgOnBtn { "Imager ON" };
    juce::TextButton resetMetersBtn { "Reset Meters" };
    juce::TextButton loadRefBtn { "Load Reference Audio..." };
    juce::TextButton matchRefBtn { "Auto-Match dB" };

    juce::ComboBox styleBox, clipModeBox;
    juce::ToggleButton lowSoloBtn{"S"}, midSoloBtn{"S"}, highSoloBtn{"S"};
    juce::ToggleButton lowMuteBtn{"M"}, midMuteBtn{"M"}, highMuteBtn{"M"};

    // Metallic look and feels
    MetallicKnobLookAndFeel lnfCyan, lnfAmber, lnfViolet, lnfCrimson, lnfSilver;

    // Sliders
    juce::Slider gainKnob, lookKnob, atkKnob, relKnob, linkKnob, ceilKnob, outKnob;
    juce::Slider driveKnob, cCeilKnob, softKnob, warmKnob, mixKnob;
    juce::Slider lowWKnob, midWKnob, highWKnob, monoKnob;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<SA> aGain, aLook, aAtk, aRel, aLink, aCeil, aOut;
    std::unique_ptr<SA> aDrive, aCCeil, aSoft, aWarm, aMix;
    std::unique_ptr<SA> aLowW, aMidW, aHighW, aMono;
    std::unique_ptr<BA> aBypass, aLimOn, aClipOn, aImgOn;
    std::unique_ptr<BA> aLS, aMS, aHS, aLM, aMM, aHM;
    std::unique_ptr<CA> aStyle, aClipMode;

    // Live FFT & Chromagram state
    std::array<float, 512> fftMagDb {};
    std::array<float, 12> liveChroma {};
    littlekievv::KeyResult liveKey;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LittlekievvAudioProcessorEditor)
};
