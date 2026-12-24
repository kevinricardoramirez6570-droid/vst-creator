#include "PluginEditor.h"

using namespace littlekievv;

static float freqToNorm(float f) {
    float c = std::clamp(f, 20.0f, 20000.0f);
    return std::log10(c / 20.0f) / std::log10(1000.0f);
}
static float normToFreq(float n) {
    return 20.0f * std::pow(1000.0f, std::clamp(n, 0.0f, 1.0f));
}

void MetallicKnobLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h,
                                               float pos, float startAngle, float endAngle, juce::Slider&) {
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                         static_cast<float>(w), static_cast<float>(h)).reduced(4.0f);
    float r = (std::min)(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    auto cx = bounds.getCentreX();
    auto cy = bounds.getCentreY();
    float angle = startAngle + pos * (endAngle - startAngle);

    // Outer track arc
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, r - 2.0f, r - 2.0f, 0.0f, startAngle, endAngle, true);
    g.setColour(juce::Colour(0xff1e2531));
    g.strokePath(bgArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active glowing value arc
    if (pos > 0.005f) {
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, r - 2.0f, r - 2.0f, 0.0f, startAngle, angle, true);
        g.setColour(accentColour.withAlpha(0.32f));
        g.strokePath(valArc, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accentColour);
        g.strokePath(valArc, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Metallic brushed knob cap
    float capR = r - 8.5f;
    juce::ColourGradient capGrad(juce::Colour(0xff3a4250), cx - capR * 0.4f, cy - capR * 0.5f,
                                 juce::Colour(0xff0f1218), cx + capR * 0.6f, cy + capR * 0.7f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawEllipse(cx - capR + 4.0f, cy - capR + 4.0f, (capR - 4.0f) * 2.0f, (capR - 4.0f) * 2.0f, 1.0f);

    // Radial needle indicator
    float x1 = cx + std::sin(angle) * (capR * 0.35f);
    float y1 = cy - std::cos(angle) * (capR * 0.35f);
    float x2 = cx + std::sin(angle) * (capR - 3.0f);
    float y2 = cy - std::cos(angle) * (capR - 3.0f);
    g.setColour(accentColour);
    g.drawLine(x1, y1, x2, y2, 2.4f);
}

LittlekievvAudioProcessorEditor::LittlekievvAudioProcessorEditor(LittlekievvAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p) {
    setSize(1020, 620);
    setResizable(true, true);
    setResizeLimits(880, 540, 1480, 920);

    lnfCyan.accentColour    = juce::Colour(0xff38bdf8);
    lnfAmber.accentColour   = juce::Colour(0xfff59e0b);
    lnfViolet.accentColour  = juce::Colour(0xffa78bfa);
    lnfCrimson.accentColour = juce::Colour(0xfff43f5e);
    lnfSilver.accentColour  = juce::Colour(0xffcbd5e1);

    fftMagDb.fill(-85.0f);
    liveChroma.fill(0.05f);

    const char* tabNames[6] = { "LIMITER", "CLIPPER", "IMAGER", "dB METER", "GRAPHIC", "REFERENCE" };
    for (int i = 0; i < 6; ++i) {
        tabButtons[i].setButtonText(tabNames[i]);
        tabButtons[i].setColour(juce::TextButton::buttonColourId, juce::Colour(0xff141923));
        tabButtons[i].setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff1e293b));
        tabButtons[i].setColour(juce::TextButton::textColourOffId, juce::Colour(0xff94a3b8));
        tabButtons[i].setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        tabButtons[i].onClick = [this, i]() { setPage(static_cast<Page>(i)); };
        addAndMakeVisible(tabButtons[i]);
    }

    auto styleBtn = [this](juce::TextButton& b, juce::Colour bg) {
        b.setColour(juce::TextButton::buttonColourId, bg);
        b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe2e8f0));
        b.setClickingTogglesState(false);
        addAndMakeVisible(b);
    };
    styleBtn(bypassBtn, juce::Colour(0xff1f2937));
    bypassBtn.setClickingTogglesState(true);
    bypassBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffbe123c));
    aBypass = std::make_unique<BA>(proc.apvts, "bypass", bypassBtn);

    styleBtn(orderBtn, juce::Colour(0xff182130));
    orderBtn.onClick = [this]() {
        if (auto* param = proc.apvts.getParameter("signalOrder")) {
            bool isFirst = proc.apvts.getRawParameterValue("signalOrder")->load() < 0.5f;
            param->setValueNotifyingHost(isFirst ? 1.0f : 0.0f);
            orderBtn.setButtonText(isFirst ? "Limit -> Clip" : "Clip -> Limit");
        }
    };

    auto makeToggleBtn = [this](juce::TextButton& b, const char* id, juce::Colour onCol) {
        b.setClickingTogglesState(true);
        b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff141923));
        b.setColour(juce::TextButton::buttonOnColourId, onCol);
        b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff94a3b8));
        b.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible(b);
        return std::make_unique<BA>(proc.apvts, id, b);
    };
    aLimOn = makeToggleBtn(limOnBtn, "limiterOn", juce::Colour(0xff0284c7));
    aClipOn = makeToggleBtn(clipOnBtn, "clipperOn", juce::Colour(0xffd97706));
    aImgOn = makeToggleBtn(imgOnBtn, "imagerOn", juce::Colour(0xff7c3aed));

    styleBtn(resetMetersBtn, juce::Colour(0xff1e293b));
    resetMetersBtn.onClick = [this]() { proc.resetMeters(); };

    styleBtn(loadRefBtn, juce::Colour(0xff0284c7));
    loadRefBtn.onClick = [this]() {
        fileChooser = std::make_unique<juce::FileChooser>("Select Reference Track", juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc) {
                auto f = fc.getResult();
                if (f.existsAsFile()) proc.loadReferenceFile(f);
            });
    };

    styleBtn(matchRefBtn, juce::Colour(0xffd97706));
    matchRefBtn.onClick = [this]() { proc.applyReferenceMatch(); };

    styleBox.addItemList({"Transparent","Punchy","Dynamic","Aggressive","Allround"}, 1);
    styleBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff111620));
    styleBox.setColour(juce::ComboBox::textColourId, juce::Colours::white);
    addAndMakeVisible(styleBox);
    aStyle = std::make_unique<CA>(proc.apvts, "limStyle", styleBox);

    clipModeBox.addItemList({"Hard","Soft Tanh","Cubic","Tape"}, 1);
    clipModeBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff111620));
    clipModeBox.setColour(juce::ComboBox::textColourId, juce::Colours::white);
    addAndMakeVisible(clipModeBox);
    aClipMode = std::make_unique<CA>(proc.apvts, "clipMode", clipModeBox);

    auto setupSM = [this](juce::ToggleButton& b) {
        b.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcbd5e1));
        addAndMakeVisible(b);
    };
    setupSM(lowSoloBtn); setupSM(midSoloBtn); setupSM(highSoloBtn);
    setupSM(lowMuteBtn); setupSM(midMuteBtn); setupSM(highMuteBtn);
    aLS = std::make_unique<BA>(proc.apvts, "lowSolo", lowSoloBtn);
    aMS = std::make_unique<BA>(proc.apvts, "midSolo", midSoloBtn);
    aHS = std::make_unique<BA>(proc.apvts, "highSolo", highSoloBtn);
    aLM = std::make_unique<BA>(proc.apvts, "lowMute", lowMuteBtn);
    aMM = std::make_unique<BA>(proc.apvts, "midMute", midMuteBtn);
    aHM = std::make_unique<BA>(proc.apvts, "highMute", highMuteBtn);

    // Configure all knobs
    configureKnob(gainKnob, lnfCyan, " dB");
    configureKnob(lookKnob, lnfSilver, " ms");
    configureKnob(atkKnob, lnfCyan, " ms");
    configureKnob(relKnob, lnfCyan, " ms");
    configureKnob(linkKnob, lnfViolet, "%");
    configureKnob(ceilKnob, lnfCrimson, " dB");
    configureKnob(outKnob, lnfSilver, " dB");

    configureKnob(driveKnob, lnfAmber, " dB");
    configureKnob(cCeilKnob, lnfCrimson, " dB");
    configureKnob(softKnob, lnfAmber, "%");
    configureKnob(warmKnob, lnfViolet, "%");
    configureKnob(mixKnob, lnfSilver, "%");

    configureKnob(lowWKnob, lnfAmber, "%");
    configureKnob(midWKnob, lnfViolet, "%");
    configureKnob(highWKnob, lnfCyan, "%");
    configureKnob(monoKnob, lnfSilver, " Hz");

    aGain = std::make_unique<SA>(proc.apvts, "inputGain", gainKnob);
    aLook = std::make_unique<SA>(proc.apvts, "lookahead", lookKnob);
    aAtk  = std::make_unique<SA>(proc.apvts, "attack", atkKnob);
    aRel  = std::make_unique<SA>(proc.apvts, "release", relKnob);
    aLink = std::make_unique<SA>(proc.apvts, "link", linkKnob);
    aCeil = std::make_unique<SA>(proc.apvts, "ceiling", ceilKnob);
    aOut  = std::make_unique<SA>(proc.apvts, "output", outKnob);

    aDrive = std::make_unique<SA>(proc.apvts, "clipDrive", driveKnob);
    aCCeil = std::make_unique<SA>(proc.apvts, "clipCeil", cCeilKnob);
    aSoft  = std::make_unique<SA>(proc.apvts, "clipSoft", softKnob);
    aWarm  = std::make_unique<SA>(proc.apvts, "clipWarmth", warmKnob);
    aMix   = std::make_unique<SA>(proc.apvts, "clipMix", mixKnob);

    aLowW  = std::make_unique<SA>(proc.apvts, "lowWidth", lowWKnob);
    aMidW  = std::make_unique<SA>(proc.apvts, "midWidth", midWKnob);
    aHighW = std::make_unique<SA>(proc.apvts, "highWidth", highWKnob);
    aMono  = std::make_unique<SA>(proc.apvts, "monoBelow", monoKnob);

    setPage(LimiterPage);
    startTimerHz(25);
}

LittlekievvAudioProcessorEditor::~LittlekievvAudioProcessorEditor() {
    juce::Slider* all[] = {
        &gainKnob, &lookKnob, &atkKnob, &relKnob, &linkKnob, &ceilKnob, &outKnob,
        &driveKnob, &cCeilKnob, &softKnob, &warmKnob, &mixKnob,
        &lowWKnob, &midWKnob, &highWKnob, &monoKnob
    };
    for (auto* s : all) s->setLookAndFeel(nullptr);
}

void LittlekievvAudioProcessorEditor::configureKnob(juce::Slider& s, MetallicKnobLookAndFeel& lnf, const juce::String& suffix) {
    s.setLookAndFeel(&lnf);
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 18);
    s.setTextValueSuffix(suffix);
    s.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe2e8f0));
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff0b0e14));
    s.setNumDecimalPlacesToDisplay(suffix == " ms" || suffix == " dB" ? 1 : 0);
    addAndMakeVisible(s);
}

void LittlekievvAudioProcessorEditor::setPage(Page p) {
    activePage = p;
    for (int i = 0; i < 6; ++i) tabButtons[i].setToggleState(i == p, juce::dontSendNotification);

    bool isLim = (p == LimiterPage);
    bool isClip = (p == ClipperPage);
    bool isImg = (p == ImagerPage);
    bool isMet = (p == MeterPage);
    bool isRef = (p == ReferencePage);

    limOnBtn.setVisible(isLim); styleBox.setVisible(isLim); orderBtn.setVisible(isLim);
    gainKnob.setVisible(isLim); lookKnob.setVisible(isLim); atkKnob.setVisible(isLim);
    relKnob.setVisible(isLim); linkKnob.setVisible(isLim); ceilKnob.setVisible(isLim); outKnob.setVisible(isLim);

    clipOnBtn.setVisible(isClip); clipModeBox.setVisible(isClip);
    driveKnob.setVisible(isClip); cCeilKnob.setVisible(isClip); softKnob.setVisible(isClip);
    warmKnob.setVisible(isClip); mixKnob.setVisible(isClip);

    imgOnBtn.setVisible(isImg);
    lowWKnob.setVisible(isImg); midWKnob.setVisible(isImg); highWKnob.setVisible(isImg); monoKnob.setVisible(isImg);
    lowSoloBtn.setVisible(isImg); midSoloBtn.setVisible(isImg); highSoloBtn.setVisible(isImg);
    lowMuteBtn.setVisible(isImg); midMuteBtn.setVisible(isImg); highMuteBtn.setVisible(isImg);

    resetMetersBtn.setVisible(isMet);
    loadRefBtn.setVisible(isRef); matchRefBtn.setVisible(isRef);

    layoutKnobs();
    repaint();
}

void LittlekievvAudioProcessorEditor::resized() {
    const int w = getWidth();
    const int h = getHeight();

    // Top nav tabs centered
    int tabW = 84, tabH = 28, tabGap = 6;
    int totalTabsW = tabW * 6 + tabGap * 5;
    int tx = (w - totalTabsW) / 2;
    for (int i = 0; i < 6; ++i) tabButtons[i].setBounds(tx + i * (tabW + tabGap), 13, tabW, tabH);
    bypassBtn.setBounds(w - 94, 13, 74, 28);

    mainStageBounds = juce::Rectangle<float>(52.0f, 94.0f, static_cast<float>(w - 104), static_cast<float>(h - 246));

    // Sub-toolbar controls
    limOnBtn.setBounds(58, 60, 88, 24);
    styleBox.setBounds(154, 60, 120, 24);
    orderBtn.setBounds(w - 166, 60, 108, 24);

    clipOnBtn.setBounds(58, 60, 88, 24);
    clipModeBox.setBounds(154, 60, 120, 24);

    imgOnBtn.setBounds(58, 60, 88, 24);
    resetMetersBtn.setBounds(w - 162, 60, 104, 24);

    loadRefBtn.setBounds(74, static_cast<int>(mainStageBounds.getY() + 84), 210, 34);
    matchRefBtn.setBounds(298, static_cast<int>(mainStageBounds.getY() + 84), 160, 34);

    layoutKnobs();
}

void LittlekievvAudioProcessorEditor::layoutKnobs() {
    const int w = getWidth();
    const int h = getHeight();
    int deckY = h - 134;

    if (activePage == LimiterPage) {
        juce::Slider* row[7] = { &gainKnob, &lookKnob, &atkKnob, &relKnob, &linkKnob, &ceilKnob, &outKnob };
        int kw = 86, kh = 92;
        int avail = w - 120;
        int step = avail / 7;
        for (int i = 0; i < 7; ++i) {
            int cx = 60 + step * i + (step - kw) / 2;
            row[i]->setBounds(cx, deckY + 14, kw, kh);
        }
    } else if (activePage == ClipperPage) {
        juce::Slider* row[5] = { &driveKnob, &cCeilKnob, &softKnob, &warmKnob, &mixKnob };
        int kw = 94, kh = 96;
        int avail = w - 200;
        int step = avail / 5;
        for (int i = 0; i < 5; ++i) {
            int cx = 100 + step * i + (step - kw) / 2;
            row[i]->setBounds(cx, deckY + 12, kw, kh);
        }
    } else if (activePage == ImagerPage) {
        int kw = 82, kh = 86;
        int avail = w - 120;
        int step = avail / 4;
        juce::Slider* row[4] = { &lowWKnob, &midWKnob, &highWKnob, &monoKnob };
        juce::ToggleButton* sArr[3] = { &lowSoloBtn, &midSoloBtn, &highSoloBtn };
        juce::ToggleButton* mArr[3] = { &lowMuteBtn, &midMuteBtn, &highMuteBtn };
        for (int i = 0; i < 4; ++i) {
            int cx = 60 + step * i + (step - kw) / 2;
            row[i]->setBounds(cx + 18, deckY + 16, kw, kh);
            if (i < 3) {
                sArr[i]->setBounds(cx - 26, deckY + 34, 42, 22);
                mArr[i]->setBounds(cx - 26, deckY + 58, 42, 22);
            }
        }
    }
}

void LittlekievvAudioProcessorEditor::computeFFTAndKey() {
    std::vector<std::complex<float>> buf(LittlekievvAudioProcessor::kFftSize);
    int head = proc.fftWrite.load(std::memory_order_acquire);
    for (int i = 0; i < LittlekievvAudioProcessor::kFftSize; ++i) {
        float win = 0.5f * (1.0f - std::cos(2.0f * kPi * i / (LittlekievvAudioProcessor::kFftSize - 1)));
        float s = proc.fftRing[(head + i) & (LittlekievvAudioProcessor::kFftSize - 1)];
        buf[i] = std::complex<float>(s * win, 0.0f);
    }
    radix2FFT(buf);

    for (float& c : liveChroma) c *= 0.94f;
    double binHz = proc.currentSampleRate / static_cast<double>(LittlekievvAudioProcessor::kFftSize);

    for (int b = 0; b < 512; ++b) {
        float mag = std::abs(buf[b]) / 128.0f;
        float db = linToDb(mag);
        fftMagDb[b] = fftMagDb[b] * 0.72f + db * 0.28f;
        double f = b * binHz;
        if (f >= 55.0 && f <= 1760.0 && db > -52.0f) {
            int midi = static_cast<int>(std::round(69.0 + 12.0 * std::log2(f / 440.0)));
            liveChroma[((midi % 12) + 12) % 12] += std::pow(10.0f, (db + 52.0f) / 26.0f);
        }
    }
    liveKey = detectKeyFromChroma(liveChroma);
}

void LittlekievvAudioProcessorEditor::timerCallback() {
    computeFFTAndKey();
    bool isFirst = proc.apvts.getRawParameterValue("signalOrder")->load() < 0.5f;
    orderBtn.setButtonText(isFirst ? "Clip -> Limit" : "Limit -> Clip");
    bypassBtn.setButtonText(proc.apvts.getRawParameterValue("bypass")->load() > 0.5f ? "Bypassed" : "Active");
    repaint();
}

void LittlekievvAudioProcessorEditor::mouseDown(const juce::MouseEvent& e) {
    auto pt = e.position;
    if (proc.warningClip.load() && warningRect.contains(pt)) {
        proc.clearClipWarning();
        return;
    }

    if (activePage == ImagerPage && imagerCanvasBounds.contains(pt)) {
        float xLo = imagerCanvasBounds.getX() + freqToNorm(proc.apvts.getRawParameterValue("xoLow")->load()) * imagerCanvasBounds.getWidth();
        float xHi = imagerCanvasBounds.getX() + freqToNorm(proc.apvts.getRawParameterValue("xoHigh")->load()) * imagerCanvasBounds.getWidth();
        if (std::abs(pt.x - xLo) < 12.0f) dragMode = XoLow;
        else if (std::abs(pt.x - xHi) < 12.0f) dragMode = XoHigh;
        else if (pt.x < xLo) dragMode = BandLow;
        else if (pt.x < xHi) dragMode = BandMid;
        else dragMode = BandHigh;
        mouseDrag(e);
    }
}

void LittlekievvAudioProcessorEditor::mouseDrag(const juce::MouseEvent& e) {
    if (dragMode == None || imagerCanvasBounds.isEmpty()) return;
    float nx = std::clamp((e.position.x - imagerCanvasBounds.getX()) / imagerCanvasBounds.getWidth(), 0.0f, 1.0f);
    float ny = std::clamp((e.position.y - imagerCanvasBounds.getY()) / imagerCanvasBounds.getHeight(), 0.0f, 1.0f);
    float widthPct = (1.0f - ny) * 200.0f;

    auto setP = [this](const char* id, float val) {
        if (auto* p = proc.apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(val));
    };
    if (dragMode == XoLow)       setP("xoLow", std::clamp(normToFreq(nx), 60.0f, 600.0f));
    else if (dragMode == XoHigh) setP("xoHigh", std::clamp(normToFreq(nx), 1000.0f, 10000.0f));
    else if (dragMode == BandLow)  setP("lowWidth", widthPct);
    else if (dragMode == BandMid)  setP("midWidth", widthPct);
    else if (dragMode == BandHigh) setP("highWidth", widthPct);
}

void LittlekievvAudioProcessorEditor::mouseUp(const juce::MouseEvent&) { dragMode = None; }

bool LittlekievvAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".aiff"))
            return true;
    }
    return false;
}

void LittlekievvAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int) {
    if (files.size() > 0) {
        proc.loadReferenceFile(juce::File(files[0]));
        setPage(ReferencePage);
    }
}

void LittlekievvAudioProcessorEditor::paint(juce::Graphics& g) {
    drawChassis(g);
    drawMeterRail(g, juce::Rectangle<float>(6.0f, 58.0f, 40.0f, static_cast<float>(getHeight() - 74)), false);
    drawMeterRail(g, juce::Rectangle<float>(static_cast<float>(getWidth() - 46), 58.0f, 40.0f, static_cast<float>(getHeight() - 74)), true);

    if (activePage == LimiterPage)        drawLimiterPage(g, mainStageBounds);
    else if (activePage == ClipperPage)   drawClipperPage(g, mainStageBounds);
    else if (activePage == ImagerPage)    drawImagerPage(g, mainStageBounds);
    else if (activePage == MeterPage)     drawMeterPage(g, mainStageBounds);
    else if (activePage == GraphicPage)   drawGraphicPage(g, mainStageBounds);
    else if (activePage == ReferencePage) drawReferencePage(g, mainStageBounds);

    drawKnobLabels(g);

    // Persistent Top-Left Red Clipping Alert ("WARNING dB")
    if (proc.warningClip.load()) {
        warningRect = juce::Rectangle<float>(58.0f, 98.0f, 168.0f, 28.0f);
        g.setColour(juce::Colour(0xeeE11D48));
        g.fillRoundedRectangle(warningRect, 4.0f);
        g.setColour(juce::Colour(0xffffccd5).withAlpha(0.7f));
        g.drawRoundedRectangle(warningRect, 4.0f, 1.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        juce::String wTxt = "WARNING dB  " + juce::String(proc.warningPeakDb.load(), 1);
        g.drawText(wTxt, warningRect, juce::Justification::centred);
    }
}

void LittlekievvAudioProcessorEditor::drawChassis(juce::Graphics& g) {
    auto w = static_cast<float>(getWidth());
    auto h = static_cast<float>(getHeight());
    juce::ColourGradient bg(juce::Colour(0xff161b23), 0, 0, juce::Colour(0xff090c11), 0, h, false);
    g.setGradientFill(bg);
    g.fillAll();

    // Brushed metallic horizontal micro-lines
    g.setColour(juce::Colours::white.withAlpha(0.014f));
    for (int y = 0; y < getHeight(); y += 3) g.drawHorizontalLine(y, 0.0f, w);

    // Top bar
    juce::ColourGradient topBar(juce::Colour(0xff1e242e), 0, 0, juce::Colour(0xff0e1218), 0, 52.0f, false);
    g.setGradientFill(topBar);
    g.fillRect(0.0f, 0.0f, w, 52.0f);
    g.setColour(juce::Colours::white.withAlpha(0.09f));
    g.drawHorizontalLine(52, 0.0f, w);

    // Silver engraved wordmark "littlekievv"
    juce::ColourGradient silver(juce::Colour(0xfff8fafc), 0, 12.0f, juce::Colour(0xff8e99aa), 0, 38.0f, false);
    g.setGradientFill(silver);
    g.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    g.drawText("littlekievv", 22, 10, 190, 32, juce::Justification::left);

    // Sub-toolbar strip
    g.setColour(juce::Colour(0xff0d1017));
    g.fillRect(46.0f, 52.0f, w - 92.0f, 40.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawHorizontalLine(92, 46.0f, w - 46.0f);

    // Bottom knob deck
    g.setColour(juce::Colour(0xff10141c));
    g.fillRect(46.0f, h - 148.0f, w - 92.0f, 148.0f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawHorizontalLine(static_cast<int>(h - 148.0f), 46.0f, w - 46.0f);

    // Detected Key mini badge in footer bottom-right
    g.setColour(juce::Colour(0xfffbbf24));
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    juce::String keyTxt = juce::String("Key: ") + noteName(liveKey.root) + (liveKey.isMinor ? "m" : "")
        + "  (" + juce::String(liveKey.confidence) + "%)";
    g.drawText(keyTxt, static_cast<int>(w - 200), static_cast<int>(h - 24), 140, 18, juce::Justification::right);

    // Active tab underline glow
    auto activeB = tabButtons[activePage].getBounds();
    g.setColour(juce::Colour(0xff38bdf8));
    g.fillRect(activeB.getX() + 6, 49, activeB.getWidth() - 12, 3);
}

void LittlekievvAudioProcessorEditor::drawMeterRail(juce::Graphics& g, juce::Rectangle<float> r, bool isOutput) {
    g.setColour(juce::Colour(0xff07090e));
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawRoundedRectangle(r, 3.0f, 1.0f);

    g.setColour(juce::Colour(0xff64748b));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(isOutput ? "OUT" : "IN", r.removeFromTop(18.0f), juce::Justification::centred);

    auto readout = r.removeFromBottom(28.0f);
    r.reduce(6.0f, 4.0f);

    float lDb = isOutput ? proc.meterPeakL.load() : proc.meterInL.load();
    float rDb = isOutput ? proc.meterPeakR.load() : proc.meterInR.load();
    float grDb = isOutput ? proc.meterGrDb.load() : 0.0f;

    const int segs = 26;
    float segH = (r.getHeight() - (segs - 1) * 2.0f) / segs;
    auto drawBar = [&](float bx, float bw, float valNorm, bool hanging) {
        int lit = static_cast<int>(std::clamp(valNorm, 0.0f, 1.0f) * segs);
        for (int i = 0; i < segs; ++i) {
            int idx = hanging ? i : (segs - 1 - i);
            float sy = r.getY() + idx * (segH + 2.0f);
            bool on = i < lit;
            juce::Colour c(0xff131823);
            if (on) {
                if (hanging) c = juce::Colour(0xfff43f5e);
                else if (i > segs * 0.88f) c = juce::Colour(0xfff43f5e);
                else if (i > segs * 0.72f) c = juce::Colour(0xfffbbf24);
                else c = isOutput ? juce::Colour(0xff22d3ee) : juce::Colour(0xff38bdf8);
            }
            g.setColour(c);
            g.fillRect(bx, sy, bw, segH);
        }
    };

    float bw = isOutput ? 7.0f : 11.0f;
    drawBar(r.getX(), bw, (lDb + 48.0f) / 51.0f, false);
    drawBar(r.getX() + bw + 3.0f, bw, (rDb + 48.0f) / 51.0f, false);
    if (isOutput) drawBar(r.getX() + (bw + 3.0f) * 2.0f, 6.0f, grDb / 18.0f, true);

    g.setColour(juce::Colour(0xffcbd5e1));
    g.setFont(juce::FontOptions(9.5f));
    g.drawText(juce::String((std::max)(lDb, rDb), 1), readout.removeFromTop(14.0f), juce::Justification::centred);
    if (isOutput && grDb > 0.2f) {
        g.setColour(juce::Colour(0xfffb7185));
        g.drawText("-" + juce::String(grDb, 1), readout, juce::Justification::centred);
    }
}

void LittlekievvAudioProcessorEditor::drawLimiterPage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10));
    g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawRect(s, 1.0f);

    float padT = 16.0f, padB = 16.0f;
    float plotH = s.getHeight() - padT - padB;
    auto dbToY = [&](float db) { return s.getY() + padT + std::clamp(-db / 42.0f, 0.0f, 1.0f) * plotH; };

    // dB Grid
    g.setFont(juce::FontOptions(10.0f));
    for (int db : { 0, -3, -6, -12, -18, -24, -36 }) {
        float y = dbToY(static_cast<float>(db));
        g.setColour(db == 0 ? juce::Colours::white.withAlpha(0.22f) : juce::Colours::white.withAlpha(0.07f));
        g.drawHorizontalLine(static_cast<int>(y), s.getX(), s.getRight());
        g.setColour(juce::Colour(0xff64748b));
        g.drawText(db == 0 ? "0 dB" : juce::String(db), static_cast<int>(s.getX() + 6), static_cast<int>(y - 12), 40, 12, juce::Justification::left);
    }

    int N = LittlekievvAudioProcessor::kHistSize;
    int head = proc.histHead.load(std::memory_order_acquire);
    float stepX = s.getWidth() / static_cast<float>(N - 1);

    // Waveform body (Pro-L blue/cyan)
    juce::Path waveP, peakP, grP, grLineP;
    waveP.startNewSubPath(s.getX(), s.getBottom());
    grP.startNewSubPath(s.getX(), s.getY() + padT);
    for (int i = 0; i < N; ++i) {
        int idx = (head + i) % N;
        float x = s.getX() + i * stepX;
        waveP.lineTo(x, dbToY(proc.histWave[idx]));
        float py = dbToY(proc.histPeak[idx]);
        if (i == 0) peakP.startNewSubPath(x, py); else peakP.lineTo(x, py);
        float gy = s.getY() + padT + std::clamp(proc.histGr[idx] / 18.0f, 0.0f, 1.0f) * plotH * 0.72f;
        grP.lineTo(x, gy);
        if (i == 0) grLineP.startNewSubPath(x, gy); else grLineP.lineTo(x, gy);
    }
    waveP.lineTo(s.getRight(), s.getBottom()); waveP.closeSubPath();
    juce::ColourGradient wGrad(juce::Colour(0x7038bdf8), 0, s.getY(), juce::Colour(0x181e3a8a), 0, s.getBottom(), false);
    g.setGradientFill(wGrad);
    g.fillPath(waveP);

    // White peak envelope trace
    g.setColour(juce::Colour(0xdcf1f5f9));
    g.strokePath(peakP, juce::PathStrokeType(1.3f));

    // Inverted crimson Gain Reduction curtain
    grP.lineTo(s.getRight(), s.getY() + padT); grP.closeSubPath();
    juce::ColourGradient grGrad(juce::Colour(0xc8f43f5e), 0, s.getY() + padT, juce::Colour(0x289f1239), 0, s.getY() + padT + plotH * 0.65f, false);
    g.setGradientFill(grGrad);
    g.fillPath(grP);
    g.setColour(juce::Colour(0xfffb7185));
    g.strokePath(grLineP, juce::PathStrokeType(1.5f));

    // Ceiling dashed line
    float ceilDb = proc.apvts.getRawParameterValue("ceiling")->load();
    float cy = dbToY(ceilDb);
    float dashes[] = { 6.0f, 4.0f };
    g.setColour(juce::Colour(0xb0f43f5e));
    g.drawDashedLine(juce::Line<float>(s.getX(), cy, s.getRight(), cy), dashes, 2, 1.3f);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText("CEILING " + juce::String(ceilDb, 1) + " dB", static_cast<int>(s.getX() + 56), static_cast<int>(cy - 15), 140, 14, juce::Justification::left);

    // Live LUFS / RMS / GR HUD in top-right
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.setColour(juce::Colour(0xffe2e8f0));
    g.drawText("LUFS-S: " + juce::String(proc.meterLufsShort.load(), 1)
        + "   RMS: " + juce::String(proc.meterRmsDb.load(), 1)
        + "   GR MAX: -" + juce::String(proc.meterGrPeakDb.load(), 1) + " dB",
        static_cast<int>(s.getRight() - 320), static_cast<int>(s.getY() + 8), 308, 18, juce::Justification::right);
}

void LittlekievvAudioProcessorEditor::drawClipperPage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10));
    g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawRect(s, 1.0f);

    float split = s.getWidth() * 0.42f;
    auto leftR = s.withWidth(split).reduced(18.0f);
    auto rightR = s.withLeft(s.getX() + split).reduced(18.0f);

    // Transfer Curve box
    float side = (std::min)(leftR.getWidth(), leftR.getHeight()) - 20.0f;
    juce::Rectangle<float> box(leftR.getCentreX() - side * 0.5f, leftR.getCentreY() - side * 0.5f, side, side);
    g.setColour(juce::Colour(0xff0c1018)); g.fillRect(box);
    g.setColour(juce::Colours::white.withAlpha(0.14f)); g.drawRect(box, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.22f));
    g.drawLine(box.getX(), box.getBottom(), box.getRight(), box.getY(), 1.0f);

    float driveLin = dbToLin(proc.apvts.getRawParameterValue("clipDrive")->load());
    float ceilLin = dbToLin(proc.apvts.getRawParameterValue("clipCeil")->load());
    float soft = proc.apvts.getRawParameterValue("clipSoft")->load() * 0.01f;
    float warm = proc.apvts.getRawParameterValue("clipWarmth")->load() * 0.01f;
    int mode = static_cast<int>(proc.apvts.getRawParameterValue("clipMode")->load());

    juce::Path curve;
    for (int i = 0; i <= 100; ++i) {
        float x = i / 100.0f;
        float y = ClipperStage::processSample(x, driveLin, ceilLin, soft, warm, mode);
        float px = box.getX() + x * side;
        float py = box.getBottom() - y * side;
        if (i == 0) curve.startNewSubPath(px, py); else curve.lineTo(px, py);
    }
    g.setColour(juce::Colour(0xfff59e0b));
    g.strokePath(curve, juce::PathStrokeType(2.5f));

    // Live input dot
    float inL = std::clamp(dbToLin(proc.lastClipInDb.load()), 0.0f, 1.0f);
    float outL = ClipperStage::processSample(inL, driveLin, ceilLin, soft, warm, mode);
    g.setColour(juce::Colour(0xfffde68a));
    g.fillEllipse(box.getX() + inL * side - 5.0f, box.getBottom() - outL * side - 5.0f, 10.0f, 10.0f);

    g.setColour(juce::Colour(0xff94a3b8));
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("TRANSFER CURVE  (SHAVED -" + juce::String(proc.meterClipGrDb.load(), 1) + " dB)", leftR.removeFromTop(18.0f), juce::Justification::centred);

    // Pre vs Post transient shaver waveform
    g.setColour(juce::Colour(0xff0c1018)); g.fillRect(rightR);
    g.setColour(juce::Colours::white.withAlpha(0.1f)); g.drawRect(rightR, 1.0f);
    float midY = rightR.getCentreY();
    float maxA = rightR.getHeight() * 0.44f;
    int N = LittlekievvAudioProcessor::kHistSize;
    int head = proc.histHead.load(std::memory_order_acquire);
    float sx = rightR.getWidth() / static_cast<float>(N - 1);

    juce::Path inEnv, outEnv;
    for (int i = 0; i < N; ++i) {
        int idx = (head + i) % N;
        float x = rightR.getX() + i * sx;
        float aIn = std::clamp(proc.histClipIn[idx], 0.0f, 1.15f) * maxA;
        if (i == 0) inEnv.startNewSubPath(x, midY - aIn); else inEnv.lineTo(x, midY - aIn);
    }
    for (int i = N - 1; i >= 0; --i) {
        int idx = (head + i) % N;
        inEnv.lineTo(rightR.getX() + i * sx, midY + std::clamp(proc.histClipIn[idx], 0.0f, 1.15f) * maxA);
    }
    inEnv.closeSubPath();
    g.setColour(juce::Colour(0x40f43f5e)); g.fillPath(inEnv);

    for (int i = 0; i < N; ++i) {
        int idx = (head + i) % N;
        float x = rightR.getX() + i * sx;
        float aOut = std::clamp(proc.histClipOut[idx], 0.0f, ceilLin) * maxA;
        if (i == 0) outEnv.startNewSubPath(x, midY - aOut); else outEnv.lineTo(x, midY - aOut);
    }
    for (int i = N - 1; i >= 0; --i) {
        int idx = (head + i) % N;
        outEnv.lineTo(rightR.getX() + i * sx, midY + std::clamp(proc.histClipOut[idx], 0.0f, ceilLin) * maxA);
    }
    outEnv.closeSubPath();
    g.setColour(juce::Colour(0x90f59e0b)); g.fillPath(outEnv);

    g.setColour(juce::Colour(0xfffb7185));
    float cOff = ceilLin * maxA;
    g.drawHorizontalLine(static_cast<int>(midY - cOff), rightR.getX(), rightR.getRight());
    g.drawHorizontalLine(static_cast<int>(midY + cOff), rightR.getX(), rightR.getRight());
}

void LittlekievvAudioProcessorEditor::drawImagerPage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10)); g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f)); g.drawRect(s, 1.0f);

    float gonioW = 220.0f;
    imagerCanvasBounds = s.withTrimmedRight(gonioW);
    auto gBox = s.withLeft(s.getRight() - gonioW).reduced(12.0f);

    float fLo = proc.apvts.getRawParameterValue("xoLow")->load();
    float fHi = proc.apvts.getRawParameterValue("xoHigh")->load();
    float wLo = proc.apvts.getRawParameterValue("lowWidth")->load();
    float wMid = proc.apvts.getRawParameterValue("midWidth")->load();
    float wHi = proc.apvts.getRawParameterValue("highWidth")->load();

    float xLo = imagerCanvasBounds.getX() + freqToNorm(fLo) * imagerCanvasBounds.getWidth();
    float xHi = imagerCanvasBounds.getX() + freqToNorm(fHi) * imagerCanvasBounds.getWidth();
    auto wToY = [&](float pct) { return imagerCanvasBounds.getY() + (1.0f - std::clamp(pct / 200.0f, 0.0f, 1.0f)) * imagerCanvasBounds.getHeight(); };
    float yLo = wToY(wLo), yMid = wToY(wMid), yHi = wToY(wHi);

    // Band translucent fills
    g.setColour(juce::Colour(0x2cf59e0b)); g.fillRect(imagerCanvasBounds.getX(), yLo, xLo - imagerCanvasBounds.getX(), imagerCanvasBounds.getBottom() - yLo);
    g.setColour(juce::Colour(0x2c8b5cf6)); g.fillRect(xLo, yMid, xHi - xLo, imagerCanvasBounds.getBottom() - yMid);
    g.setColour(juce::Colour(0x2c06b6d4)); g.fillRect(xHi, yHi, imagerCanvasBounds.getRight() - xHi, imagerCanvasBounds.getBottom() - yHi);

    // Live FFT spectrum behind bands
    juce::Path sp;
    sp.startNewSubPath(imagerCanvasBounds.getX(), imagerCanvasBounds.getBottom());
    for (float px = 0; px < imagerCanvasBounds.getWidth(); px += 3.0f) {
        float freq = normToFreq(px / imagerCanvasBounds.getWidth());
        int bin = std::clamp(static_cast<int>(freq / (proc.currentSampleRate / 2.0) * 511.0), 1, 511);
        float normDb = std::clamp((fftMagDb[bin] + 82.0f) / 76.0f, 0.0f, 1.0f);
        sp.lineTo(imagerCanvasBounds.getX() + px, imagerCanvasBounds.getBottom() - normDb * imagerCanvasBounds.getHeight() * 0.8f);
    }
    sp.lineTo(imagerCanvasBounds.getRight(), imagerCanvasBounds.getBottom()); sp.closeSubPath();
    juce::ColourGradient spG(juce::Colour(0x45f59e0b), imagerCanvasBounds.getX(), 0, juce::Colour(0x4522d3ee), imagerCanvasBounds.getRight(), 0, false);
    g.setGradientFill(spG); g.fillPath(sp);

    // Band width cap lines
    g.setColour(juce::Colour(0xfffbbf24)); g.drawLine(imagerCanvasBounds.getX(), yLo, xLo, yLo, 2.4f);
    g.setColour(juce::Colour(0xffa78bfa)); g.drawLine(xLo, yMid, xHi, yMid, 2.4f);
    g.setColour(juce::Colour(0xff22d3ee)); g.drawLine(xHi, yHi, imagerCanvasBounds.getRight(), yHi, 2.4f);

    // Draggable crossover lines
    g.setColour(juce::Colour(0xc8fbbf24)); g.drawVerticalLine(static_cast<int>(xLo), imagerCanvasBounds.getY(), imagerCanvasBounds.getBottom());
    g.setColour(juce::Colour(0xc822d3ee)); g.drawVerticalLine(static_cast<int>(xHi), imagerCanvasBounds.getY(), imagerCanvasBounds.getBottom());

    // Draggable glowing band nodes
    auto drawNode = [&](float nx, float ny, juce::Colour c, juce::String txt) {
        g.setColour(c.withAlpha(0.32f)); g.fillEllipse(nx - 14.0f, ny - 14.0f, 28.0f, 28.0f);
        g.setColour(juce::Colour(0xff0b0f17)); g.fillEllipse(nx - 9.0f, ny - 9.0f, 18.0f, 18.0f);
        g.setColour(c); g.drawEllipse(nx - 9.0f, ny - 9.0f, 18.0f, 18.0f, 2.2f);
        g.setColour(juce::Colours::white); g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(txt, static_cast<int>(nx - 48), static_cast<int>(ny > imagerCanvasBounds.getY() + 26 ? ny - 26 : ny + 14), 96, 14, juce::Justification::centred);
    };
    drawNode((imagerCanvasBounds.getX() + xLo) * 0.5f, yLo, juce::Colour(0xfffbbf24), "LOW " + juce::String(static_cast<int>(wLo)) + "%");
    drawNode((xLo + xHi) * 0.5f, yMid, juce::Colour(0xffa78bfa), "MID " + juce::String(static_cast<int>(wMid)) + "%");
    drawNode((xHi + imagerCanvasBounds.getRight()) * 0.5f, yHi, juce::Colour(0xff22d3ee), "HIGH " + juce::String(static_cast<int>(wHi)) + "%");

    // 100% Stereo reference line
    float y100 = wToY(100.0f);
    g.setColour(juce::Colours::white.withAlpha(0.2f));
    g.drawHorizontalLine(static_cast<int>(y100), imagerCanvasBounds.getX(), imagerCanvasBounds.getRight());
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("XO1 " + juce::String(static_cast<int>(fLo)) + " Hz  |  XO2 " + juce::String(static_cast<int>(fHi)) + " Hz",
               static_cast<int>(imagerCanvasBounds.getX() + 8), static_cast<int>(imagerCanvasBounds.getBottom() - 18), 260, 14, juce::Justification::left);

    // Goniometer vectorscope on the right
    g.setColour(juce::Colour(0xff090c13)); g.fillRect(gBox);
    g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawRect(gBox, 1.0f);
    float cx = gBox.getCentreX(), cy = gBox.getCentreY() - 12.0f;
    float r = (std::min)(gBox.getWidth(), gBox.getHeight()) * 0.36f;
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
    g.drawLine(cx, cy - r, cx, cy + r, 1.0f);
    g.drawLine(cx - r, cy, cx + r, cy, 1.0f);

    juce::Path gp;
    for (int i = 0; i < LittlekievvAudioProcessor::kScopeSize; i += 2) {
        float l = proc.scopeL[i], rr = proc.scopeR[i];
        float m = (l + rr) * 0.707f, ss = (rr - l) * 0.707f;
        float gx = cx + std::clamp(ss * 1.4f, -1.0f, 1.0f) * r;
        float gy = cy - std::clamp(m * 1.4f, -1.0f, 1.0f) * r;
        if (i == 0) gp.startNewSubPath(gx, gy); else gp.lineTo(gx, gy);
    }
    g.setColour(juce::Colour(0xc022d3ee)); g.strokePath(gp, juce::PathStrokeType(1.3f));

    // Correlation bar
    float corr = proc.meterCorr.load();
    auto cb = juce::Rectangle<float>(gBox.getX() + 14.0f, gBox.getBottom() - 28.0f, gBox.getWidth() - 28.0f, 10.0f);
    g.setColour(juce::Colour(0xff141923)); g.fillRect(cb);
    float half = cb.getWidth() * 0.5f;
    g.setColour(corr < 0 ? juce::Colour(0xfff43f5e) : juce::Colour(0xff22d3ee));
    if (corr >= 0) g.fillRect(cb.getX() + half, cb.getY(), half * corr, cb.getHeight());
    else g.fillRect(cb.getX() + half * (1.0f + corr), cb.getY(), half * (-corr), cb.getHeight());
    g.setColour(juce::Colours::white.withAlpha(0.75f));
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("CORR " + juce::String(corr, 2), static_cast<int>(cb.getX()), static_cast<int>(cb.getY() - 16), static_cast<int>(cb.getWidth()), 14, juce::Justification::centred);
}

void LittlekievvAudioProcessorEditor::drawMeterPage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10)); g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f)); g.drawRect(s, 1.0f);

    // 4 big numeric telemetry cards across top
    auto top = s.removeFromTop(102.0f);
    float cw = top.getWidth() * 0.25f;
    struct Card { juce::String lbl, val, sub; juce::Colour col; };
    Card cards[4] = {
        { "LUFS INTEGRATED", juce::String(proc.meterLufsInt.load(), 1), "ITU-R BS.1770 approx", juce::Colour(0xff22d3ee) },
        { "LUFS SHORT-TERM", juce::String(proc.meterLufsShort.load(), 1), "Mom: " + juce::String(proc.meterLufsMom.load(), 1) + " LUFS", juce::Colour(0xff38bdf8) },
        { "RMS COMBINED", juce::String(proc.meterRmsDb.load(), 1), "L " + juce::String(proc.meterRmsL.load(), 1) + " / R " + juce::String(proc.meterRmsR.load(), 1), juce::Colour(0xffa78bfa) },
        { "TRUE PEAK", juce::String((std::max)(proc.meterPeakL.load(), proc.meterPeakR.load()), 1), "Hold: " + juce::String(proc.meterPeakHold.load(), 1) + " dB", proc.meterPeakHold.load() >= -0.15f ? juce::Colour(0xfff43f5e) : juce::Colours::white }
    };
    for (int i = 0; i < 4; ++i) {
        auto cr = juce::Rectangle<float>(top.getX() + i * cw, top.getY(), cw, top.getHeight());
        g.setColour(juce::Colours::white.withAlpha(0.06f)); g.drawRect(cr, 1.0f);
        g.setColour(juce::Colour(0xff64748b)); g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(cards[i].lbl, cr.reduced(14, 10).removeFromTop(16), juce::Justification::left);
        g.setColour(cards[i].col); g.setFont(juce::FontOptions(32.0f, juce::Font::bold));
        g.drawText(cards[i].val, cr.reduced(14, 28).removeFromTop(40), juce::Justification::left);
        g.setColour(juce::Colour(0xff94a3b8)); g.setFont(juce::FontOptions(10.5f));
        g.drawText(cards[i].sub, cr.reduced(14, 8).removeFromBottom(16), juce::Justification::left);
    }

    // Scrolling LUFS vs RMS history chart
    auto chart = s.reduced(14.0f);
    g.setColour(juce::Colour(0xff0b0f17)); g.fillRect(chart);
    g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawRect(chart, 1.0f);
    auto yFor = [&](float db) { return chart.getY() + std::clamp(-db / 42.0f, 0.0f, 1.0f) * chart.getHeight(); };
    for (int db : { -6, -12, -18, -24, -36 }) {
        float y = yFor(static_cast<float>(db));
        g.setColour(juce::Colours::white.withAlpha(0.07f));
        g.drawHorizontalLine(static_cast<int>(y), chart.getX(), chart.getRight());
        g.setColour(juce::Colour(0xff64748b)); g.setFont(juce::FontOptions(10.0f));
        g.drawText(juce::String(db) + " dB", static_cast<int>(chart.getX() + 6), static_cast<int>(y - 12), 40, 12, juce::Justification::left);
    }

    int N = LittlekievvAudioProcessor::kHistSize;
    int head = proc.histHead.load(std::memory_order_acquire);
    float sx = chart.getWidth() / static_cast<float>(N - 1);
    juce::Path lufsP, rmsP;
    for (int i = 0; i < N; ++i) {
        int idx = (head + i) % N;
        float x = chart.getX() + i * sx;
        if (i == 0) { lufsP.startNewSubPath(x, yFor(proc.histLufs[idx])); rmsP.startNewSubPath(x, yFor(proc.histRms[idx])); }
        else { lufsP.lineTo(x, yFor(proc.histLufs[idx])); rmsP.lineTo(x, yFor(proc.histRms[idx])); }
    }
    g.setColour(juce::Colour(0xffa78bfa)); g.strokePath(rmsP, juce::PathStrokeType(1.6f));
    g.setColour(juce::Colour(0xff38bdf8)); g.strokePath(lufsP, juce::PathStrokeType(2.2f));
}

void LittlekievvAudioProcessorEditor::drawGraphicPage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10)); g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f)); g.drawRect(s, 1.0f);

    auto specR = s.withTrimmedBottom(84.0f);
    juce::Path sp, spLine;
    sp.startNewSubPath(specR.getX(), specR.getBottom());
    for (float px = 0; px < specR.getWidth(); px += 3.0f) {
        float freq = normToFreq(px / specR.getWidth());
        int bin = std::clamp(static_cast<int>(freq / (proc.currentSampleRate / 2.0) * 511.0), 1, 511);
        float normDb = std::clamp((fftMagDb[bin] + 84.0f) / 78.0f, 0.0f, 1.0f);
        float y = specR.getBottom() - normDb * (specR.getHeight() - 18.0f);
        sp.lineTo(specR.getX() + px, y);
        if (px == 0) spLine.startNewSubPath(specR.getX() + px, y); else spLine.lineTo(specR.getX() + px, y);
    }
    sp.lineTo(specR.getRight(), specR.getBottom()); sp.closeSubPath();

    juce::ColourGradient fillG(juce::Colour(0x55f97316), specR.getX(), 0, juce::Colour(0x5522d3ee), specR.getRight(), 0, false);
    fillG.addColour(0.5, juce::Colour(0x55a78bfa));
    g.setGradientFill(fillG); g.fillPath(sp);

    juce::ColourGradient lineG(juce::Colour(0xfff97316), specR.getX(), 0, juce::Colour(0xff22d3ee), specR.getRight(), 0, false);
    lineG.addColour(0.5, juce::Colour(0xffa78bfa));
    g.setGradientFill(lineG); g.strokePath(spLine, juce::PathStrokeType(2.2f));

    // Bottom 12-pitch chromagram key detector strip
    auto chromaR = s.withTop(s.getBottom() - 84.0f).reduced(18.0f, 10.0f);
    g.setColour(juce::Colour(0xfffbbf24)); g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    juce::String kl = juce::String(noteName(liveKey.root)) + (liveKey.isMinor ? " Minor" : " Major")
        + " (" + juce::String(liveKey.confidence) + "%)";
    g.drawText(kl, chromaR.removeFromLeft(160.0f), juce::Justification::centredLeft);

    float bw = (chromaR.getWidth() - 11 * 6.0f) / 12.0f;
    for (int i = 0; i < 12; ++i) {
        float bx = chromaR.getX() + i * (bw + 6.0f);
        float bh = (chromaR.getHeight() - 16.0f) * std::clamp(liveKey.chroma[i], 0.08f, 1.0f);
        g.setColour(i == liveKey.root ? juce::Colour(0xfff59e0b) : juce::Colour(0xff38bdf8).withAlpha(0.7f));
        g.fillRect(bx, chromaR.getBottom() - 16.0f - bh, bw, bh);
        g.setColour(i == liveKey.root ? juce::Colour(0xfffde68a) : juce::Colour(0xff94a3b8));
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(noteName(i), static_cast<int>(bx), static_cast<int>(chromaR.getBottom() - 14.0f), static_cast<int>(bw), 12, juce::Justification::centred);
    }
}

void LittlekievvAudioProcessorEditor::drawReferencePage(juce::Graphics& g, juce::Rectangle<float> s) {
    g.setColour(juce::Colour(0xff070a10)); g.fillRect(s);
    g.setColour(juce::Colours::white.withAlpha(0.06f)); g.drawRect(s, 1.0f);

    auto inner = s.reduced(22.0f);
    g.setColour(juce::Colours::white); g.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    g.drawText("Reference Audio Reader (Lector de Audio)", inner.removeFromTop(28.0f), juce::Justification::left);
    g.setColour(juce::Colour(0xff94a3b8)); g.setFont(juce::FontOptions(12.0f));
    g.drawText("Drag and drop a WAV / MP3 / FLAC song onto this window or click Load Reference Audio to analyze LUFS, RMS, Peak, Key & auto-match dB.",
               inner.removeFromTop(32.0f), juce::Justification::left);

    ReferenceStats rs;
    { juce::SpinLock::ScopedLockType sl(proc.refLock); rs = proc.refStats; }

    auto box = juce::Rectangle<float>(s.getX() + 22.0f, s.getY() + 138.0f, s.getWidth() - 44.0f, 110.0f);
    g.setColour(juce::Colour(0xff0d121c)); g.fillRoundedRectangle(box, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(0.1f)); g.drawRoundedRectangle(box, 6.0f, 1.0f);

    if (rs.loaded) {
        g.setColour(juce::Colour(0xfffbbf24)); g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText("Loaded: " + rs.name, box.reduced(16, 12).removeFromTop(22), juce::Justification::left);
        g.setColour(juce::Colour(0xffe2e8f0)); g.setFont(juce::FontOptions(13.0f));
        juce::String info = "Ref LUFS: " + juce::String(rs.integratedLufs, 1)
            + "   |   RMS: " + juce::String(rs.rmsDb, 1) + " dB"
            + "   |   Peak: " + juce::String(rs.peakDb, 1) + " dB"
            + "   |   Crest: " + juce::String(rs.crestDb, 1) + " dB"
            + "   |   Key: " + noteName(rs.key.root) + (rs.key.isMinor ? "m" : "");
        g.drawText(info, box.reduced(16, 46), juce::Justification::left);
    } else {
        g.setColour(juce::Colour(0xff64748b)); g.setFont(juce::FontOptions(12.5f));
        g.drawText("No reference song loaded yet.", box, juce::Justification::centred);
    }
}

void LittlekievvAudioProcessorEditor::drawKnobLabels(juce::Graphics& g) {
    g.setColour(juce::Colour(0xff94a3b8));
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    auto lbl = [&](juce::Slider& s, const char* text) {
        if (!s.isVisible()) return;
        auto b = s.getBounds();
        g.drawText(text, b.getX() - 10, b.getY() - 16, b.getWidth() + 20, 14, juce::Justification::centred);
    };
    lbl(gainKnob, "GAIN"); lbl(lookKnob, "LOOKAHEAD"); lbl(atkKnob, "ATTACK");
    lbl(relKnob, "RELEASE"); lbl(linkKnob, "LINK"); lbl(ceilKnob, "CEILING"); lbl(outKnob, "OUTPUT");
    lbl(driveKnob, "DRIVE"); lbl(cCeilKnob, "CLIP CEIL"); lbl(softKnob, "SOFTNESS");
    lbl(warmKnob, "WARMTH"); lbl(mixKnob, "MIX");
    lbl(lowWKnob, "LOW WIDTH"); lbl(midWKnob, "MID WIDTH"); lbl(highWKnob, "HIGH WIDTH"); lbl(monoKnob, "MONO < HZ");
}
