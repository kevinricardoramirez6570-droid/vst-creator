#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace littlekievv;

LittlekievvAudioProcessor::LittlekievvAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createParams()) {
    histWave.fill(-48.0f);
    histPeak.fill(-48.0f);
    histGr.fill(0.0f);
    histLufs.fill(-48.0f);
    histRms.fill(-48.0f);
    histClipIn.fill(0.0f);
    histClipOut.fill(0.0f);
    scopeL.fill(0.0f);
    scopeR.fill(0.0f);
    fftRing.fill(0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout LittlekievvAudioProcessor::createParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    // Limiter
    p.push_back(std::make_unique<juce::AudioParameterBool>("limiterOn", "Limiter On", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("inputGain", "Gain", -12.f, 24.f, 4.50f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("ceiling", "Ceiling", -12.f, 0.5f, -0.30f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("lookahead", "Lookahead", 0.1f, 10.f, 2.20f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("attack", "Attack", 0.5f, 100.f, 12.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("release", "Release", 10.f, 1000.f, 140.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("link", "Link", 0.f, 100.f, 68.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("output", "Output", -24.f, 6.f, 0.00f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("limStyle", "Limiter Style", juce::StringArray{"Transparent","Punchy","Dynamic","Aggressive","Allround"}, 1));

    // Clipper
    p.push_back(std::make_unique<juce::AudioParameterBool>("clipperOn", "Clipper On", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipDrive", "Drive", 0.f, 18.f, 3.00f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipCeil", "Clip Ceil", -12.f, 0.f, -0.80f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipSoft", "Softness", 0.f, 100.f, 32.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipWarmth", "Warmth", 0.f, 100.f, 18.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("clipMix", "Mix", 0.f, 100.f, 100.0f));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("clipMode", "Clip Mode", juce::StringArray{"Hard","Soft Tanh","Cubic","Tape"}, 1));
    p.push_back(std::make_unique<juce::AudioParameterBool>("clipAutoGain", "Auto Gain", false));

    // Order & Bypass
    p.push_back(std::make_unique<juce::AudioParameterChoice>("signalOrder", "Signal Order", juce::StringArray{"Clip -> Limit", "Limit -> Clip"}, 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>("bypass", "Bypass", false));

    // Multiband Stereo Imager
    p.push_back(std::make_unique<juce::AudioParameterBool>("imagerOn", "Imager On", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("xoLow", "Low/Mid Freq", 60.f, 600.f, 180.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("xoHigh", "Mid/High Freq", 1000.f, 10000.f, 3200.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("lowWidth", "Low Width", 0.f, 200.f, 45.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("midWidth", "Mid Width", 0.f, 200.f, 108.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("highWidth", "High Width", 0.f, 200.f, 142.0f));
    p.push_back(std::make_unique<juce::AudioParameterBool>("lowSolo", "Low Solo", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>("midSolo", "Mid Solo", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>("highSolo", "High Solo", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>("lowMute", "Low Mute", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>("midMute", "Mid Mute", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>("highMute", "High Mute", false));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("monoBelow", "Mono Below", 0.f, 250.f, 110.0f));

    return { p.begin(), p.end() };
}

void LittlekievvAudioProcessor::prepareToPlay(double sr, int) {
    currentSampleRate = sr;
    xoLow.setFreq(sr, apvts.getRawParameterValue("xoLow")->load());
    xoHigh.setFreq(sr, apvts.getRawParameterValue("xoHigh")->load());
    sideMonoFilter.setFreq(sr, (std::max)(20.0f, apvts.getRawParameterValue("monoBelow")->load()));
    limiter.prepare(sr);
    kWeight.prepare(sr);
    resetMeters();
}

bool LittlekievvAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void LittlekievvAudioProcessor::resetMeters() {
    meterPeakHold.store(-60.0f);
    meterGrPeakDb.store(0.0f);
    warningClip.store(false);
    warningPeakDb.store(-60.0f);
    intEnergySum = 0.0;
    intEnergyCount = 0;
    momBuf.fill(0.0f); momIdx = 0;
    shortBuf.fill(0.0f); shortIdx = 0;
    histWave.fill(-48.0f);
    histPeak.fill(-48.0f);
    histGr.fill(0.0f);
    histLufs.fill(-48.0f);
    histRms.fill(-48.0f);
    histClipIn.fill(0.0f);
    histClipOut.fill(0.0f);
}

void LittlekievvAudioProcessor::clearClipWarning() {
    warningClip.store(false);
    warningPeakDb.store(-60.0f);
}

void LittlekievvAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || numSamples == 0) return;

    const double sr = currentSampleRate;
    const bool bypass = apvts.getRawParameterValue("bypass")->load() > 0.5f;
    const bool limOn  = apvts.getRawParameterValue("limiterOn")->load() > 0.5f;
    const bool clipOn = apvts.getRawParameterValue("clipperOn")->load() > 0.5f;
    const bool imgOn  = apvts.getRawParameterValue("imagerOn")->load() > 0.5f;
    const bool clipAuto = apvts.getRawParameterValue("clipAutoGain")->load() > 0.5f;
    const int order = static_cast<int>(apvts.getRawParameterValue("signalOrder")->load());

    const float inG = dbToLin(apvts.getRawParameterValue("inputGain")->load());
    const float outG = dbToLin(apvts.getRawParameterValue("output")->load());
    const float ceilL = dbToLin(apvts.getRawParameterValue("ceiling")->load());
    const float lookMs = apvts.getRawParameterValue("lookahead")->load();
    const float atk = apvts.getRawParameterValue("attack")->load();
    const float rel = apvts.getRawParameterValue("release")->load();
    const float linkPct = apvts.getRawParameterValue("link")->load() * 0.01f;
    const int style = static_cast<int>(apvts.getRawParameterValue("limStyle")->load());

    const float cDriveDb = apvts.getRawParameterValue("clipDrive")->load();
    const float cDrive = dbToLin(cDriveDb);
    const float cCeil = dbToLin(apvts.getRawParameterValue("clipCeil")->load());
    const float cSoft = apvts.getRawParameterValue("clipSoft")->load() * 0.01f;
    const float cWarm = apvts.getRawParameterValue("clipWarmth")->load() * 0.01f;
    const float cMix = apvts.getRawParameterValue("clipMix")->load() * 0.01f;
    const int cMode = static_cast<int>(apvts.getRawParameterValue("clipMode")->load());
    const float autoComp = clipAuto ? (1.0f / (std::max)(0.5f, dbToLin(cDriveDb * 0.65f))) : 1.0f;

    const float fLow = apvts.getRawParameterValue("xoLow")->load();
    const float fHigh = apvts.getRawParameterValue("xoHigh")->load();
    const float monoHz = apvts.getRawParameterValue("monoBelow")->load();
    const float lowW = apvts.getRawParameterValue("lowWidth")->load() * 0.01f;
    const float midW = apvts.getRawParameterValue("midWidth")->load() * 0.01f;
    const float highW = apvts.getRawParameterValue("highWidth")->load() * 0.01f;
    const bool sL = apvts.getRawParameterValue("lowSolo")->load() > 0.5f;
    const bool sM = apvts.getRawParameterValue("midSolo")->load() > 0.5f;
    const bool sH = apvts.getRawParameterValue("highSolo")->load() > 0.5f;
    const bool mL = apvts.getRawParameterValue("lowMute")->load() > 0.5f;
    const bool mM = apvts.getRawParameterValue("midMute")->load() > 0.5f;
    const bool mH = apvts.getRawParameterValue("highMute")->load() > 0.5f;
    const bool anySolo = sL || sM || sH;
    const float gLow = (anySolo ? sL : !mL) ? 1.0f : 0.0f;
    const float gMid = (anySolo ? sM : !mM) ? 1.0f : 0.0f;
    const float gHigh = (anySolo ? sH : !mH) ? 1.0f : 0.0f;

    xoLow.setFreq(sr, fLow);
    xoHigh.setFreq(sr, fHigh);
    sideMonoFilter.setFreq(sr, (std::max)(20.0f, monoHz));
    limiter.update(sr, lookMs, atk, rel, style);

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getWritePointer(1);
    const int pushInterval = (std::max)(512, static_cast<int>(sr * 0.04)); // ~25 Hz history updates
    int fw = fftWrite.load(std::memory_order_relaxed);
    float maxClipShave = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        float dryL = L[i], dryR = R[i];
        float l = dryL * inG;
        float r = dryR * inG;
        blockInL = (std::max)(blockInL, std::abs(l));
        blockInR = (std::max)(blockInR, std::abs(r));

        auto runClipper = [&]() {
            if (!clipOn || cMix <= 0.001f) return;
            float preP = (std::max)(std::abs(l), std::abs(r)) * cDrive;
            blockClipIn = (std::max)(blockClipIn, preP);
            float clL = ClipperStage::processSample(l, cDrive, cCeil, cSoft, cWarm, cMode) * autoComp;
            float clR = ClipperStage::processSample(r, cDrive, cCeil, cSoft, cWarm, cMode) * autoComp;
            l = l * (1.0f - cMix) + clL * cMix;
            r = r * (1.0f - cMix) + clR * cMix;
            float postP = (std::max)(std::abs(l), std::abs(r));
            blockClipOut = (std::max)(blockClipOut, postP);
            if (preP > cCeil) {
                maxClipShave = (std::max)(maxClipShave, linToDb(preP) - linToDb(cCeil));
            }
        };

        auto runImager = [&]() {
            if (!imgOn) return;
            float lowL, lowR, remL, remR, midL, midR, hiL, hiR;
            xoLow.process(l, r, lowL, lowR, remL, remR);
            xoHigh.process(remL, remR, midL, midR, hiL, hiR);
            auto ms = [](float& a, float& b, float w, float g) {
                float m = 0.5f * (a + b);
                float s = 0.5f * (a - b) * w;
                a = (m + s) * g;
                b = (m - s) * g;
            };
            ms(lowL, lowR, lowW, gLow);
            ms(midL, midR, midW, gMid);
            ms(hiL, hiR, highW, gHigh);
            l = lowL + midL + hiL;
            r = lowR + midR + hiR;
            if (monoHz > 5.0f) {
                float m = 0.5f * (l + r);
                float s = 0.5f * (l - r);
                float loS, loS2, hiS, hiS2;
                sideMonoFilter.process(s, 0.0f, loS, loS2, hiS, hiS2);
                l = m + hiS;
                r = m - hiS;
            }
        };

        auto runLimiter = [&]() {
            if (!limOn) { limiter.currentGrDb = 0.0f; return; }
            limiter.process(l, r, ceilL, linkPct);
            blockGrMax = (std::max)(blockGrMax, limiter.currentGrDb);
        };

        if (!bypass) {
            if (order == 0) { runClipper(); runImager(); runLimiter(); }
            else            { runLimiter(); runImager(); runClipper(); }
            l *= outG;
            r *= outG;
        } else {
            l = dryL;
            r = dryR;
            limiter.currentGrDb = 0.0f;
        }

        L[i] = l;
        R[i] = r;

        // Scope & FFT feeds
        scopeL[scopeIdx] = l;
        scopeR[scopeIdx] = r;
        scopeIdx = (scopeIdx + 1) & (kScopeSize - 1);

        fftRing[fw] = 0.5f * (l + r);
        fw = (fw + 1) & (kFftSize - 1);

        // Block metering accumulation
        blockPeakL = (std::max)(blockPeakL, std::abs(l));
        blockPeakR = (std::max)(blockPeakR, std::abs(r));
        blockRmsLSq += l * l;
        blockRmsRSq += r * r;
        blockRmsSq += 0.5f * (l * l + r * r);
        blockKWeight += kWeight.processMono(l, r);
        blockDot += l * r;
        blockLL += l * l;
        blockRR += r * r;
        blockSampleAcc++;

        if (blockSampleAcc >= pushInterval) {
            float nInv = 1.0f / static_cast<float>(blockSampleAcc);
            float pL = linToDb(blockPeakL);
            float pR = linToDb(blockPeakR);
            float tp = (std::max)(pL, pR);
            float rms = linToDb(std::sqrt(blockRmsSq * nInv));
            float meanK = blockKWeight * nInv;

            meterInL.store(linToDb(blockInL));
            meterInR.store(linToDb(blockInR));
            meterPeakL.store(pL);
            meterPeakR.store(pR);
            if (tp > meterPeakHold.load()) meterPeakHold.store(tp);
            meterRmsL.store(linToDb(std::sqrt(blockRmsLSq * nInv)));
            meterRmsR.store(linToDb(std::sqrt(blockRmsRSq * nInv)));
            meterRmsDb.store(rms);
            meterGrDb.store(blockGrMax);
            if (blockGrMax > meterGrPeakDb.load()) meterGrPeakDb.store(blockGrMax);
            meterClipGrDb.store(maxClipShave);
            lastClipInDb.store(linToDb((std::max)(blockClipIn, 1e-5f)));
            lastClipOutDb.store(tp);

            float corrDen = std::sqrt(blockLL * blockRR);
            meterCorr.store(corrDen > 1e-7f ? std::clamp(blockDot / corrDen, -1.0f, 1.0f) : 1.0f);

            if (tp >= -0.15f) {
                warningClip.store(true);
                if (tp > warningPeakDb.load()) warningPeakDb.store(tp);
            }

            // Momentary / Short-term / Integrated LUFS
            momBuf[momIdx] = meanK; momIdx = (momIdx + 1) % static_cast<int>(momBuf.size());
            shortBuf[shortIdx] = meanK; shortIdx = (shortIdx + 1) % static_cast<int>(shortBuf.size());
            float mSum = 0.0f, sSum = 0.0f;
            for (float v : momBuf) mSum += v;
            for (float v : shortBuf) sSum += v;
            float mAvg = mSum / momBuf.size();
            float sAvg = sSum / shortBuf.size();
            float lufsM = mAvg > 1e-10f ? (std::max)(-60.0f, -0.691f + 10.0f * std::log10(mAvg)) : -60.0f;
            float lufsS = sAvg > 1e-10f ? (std::max)(-60.0f, -0.691f + 10.0f * std::log10(sAvg)) : -60.0f;
            meterLufsMom.store(lufsM);
            meterLufsShort.store(lufsS);

            if (meanK > 1e-7f) {
                intEnergySum += meanK;
                intEnergyCount++;
                double iAvg = intEnergySum / static_cast<double>(intEnergyCount);
                meterLufsInt.store((std::max)(-60.0f, static_cast<float>(-0.691 + 10.0 * std::log10(iAvg))));
            }

            // Push scrolling graph histories
            int hIdx = histHead.load(std::memory_order_relaxed);
            histWave[hIdx] = rms;
            histPeak[hIdx] = tp;
            histGr[hIdx] = blockGrMax + (std::min)(10.0f, maxClipShave * 0.4f);
            histLufs[hIdx] = lufsS;
            histRms[hIdx] = rms;
            histClipIn[hIdx] = (std::min)(1.3f, blockClipIn);
            histClipOut[hIdx] = (std::min)(1.1f, blockClipOut > 0.0001f ? blockClipOut : (std::max)(blockPeakL, blockPeakR));
            histHead.store((hIdx + 1) % kHistSize, std::memory_order_release);

            // Reset block accumulators
            blockSampleAcc = 0;
            blockPeakL = blockPeakR = blockInL = blockInR = 0.0f;
            blockRmsSq = blockRmsLSq = blockRmsRSq = blockKWeight = 0.0f;
            blockGrMax = blockClipIn = blockClipOut = 0.0f;
            blockDot = blockLL = blockRR = 0.0f;
            maxClipShave = 0.0f;
        }
    }
    fftWrite.store(fw, std::memory_order_release);
}

bool LittlekievvAudioProcessor::loadReferenceFile(const juce::File& file) {
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
    if (!reader) return false;

    const int maxFrames = static_cast<int>((std::min)(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 90)));
    if (maxFrames < 1024) return false;

    juce::AudioBuffer<float> buf(static_cast<int>((std::min)(reader->numChannels, 2u)), maxFrames);
    reader->read(&buf, 0, maxFrames, 0, true, true);

    const float* l = buf.getReadPointer(0);
    const float* r = buf.getNumChannels() > 1 ? buf.getReadPointer(1) : l;
    float peak = 0.0f;
    double sumSq = 0.0;
    KWeightHP kw; kw.prepare(reader->sampleRate);
    double kSum = 0.0;

    for (int i = 0; i < maxFrames; ++i) {
        peak = (std::max)(peak, (std::max)(std::abs(l[i]), std::abs(r[i])));
        sumSq += 0.5 * (l[i] * l[i] + r[i] * r[i]);
        kSum += kw.processMono(l[i], r[i]);
    }
    float rmsDb = linToDb(std::sqrt(static_cast<float>(sumSq / maxFrames)));
    float peakDb = linToDb(peak);
    double kMean = kSum / maxFrames;
    float lufs = kMean > 1e-10 ? (std::max)(-60.0f, static_cast<float>(-0.691 + 10.0 * std::log10(kMean))) : -60.0f;

    // Fast chromagram for key detection
    std::array<float, 12> chroma {};
    const int step = (std::max)(1024, maxFrames / 16);
    std::vector<std::complex<float>> fftBuf(1024);
    for (int pos = 0; pos + 1024 <= maxFrames; pos += step) {
        for (int n = 0; n < 1024; ++n) {
            float win = 0.5f * (1.0f - std::cos(2.0f * kPi * n / 1023.0f));
            fftBuf[n] = std::complex<float>(0.5f * (l[pos + n] + r[pos + n]) * win, 0.0f);
        }
        radix2FFT(fftBuf);
        double binHz = reader->sampleRate / 1024.0;
        for (int b = 2; b < 400; ++b) {
            double f = b * binHz;
            if (f < 55.0 || f > 1760.0) continue;
            float mag = std::abs(fftBuf[b]);
            if (mag < 0.05f) continue;
            int midi = static_cast<int>(std::round(69.0 + 12.0 * std::log2(f / 440.0)));
            chroma[((midi % 12) + 12) % 12] += mag;
        }
    }

    juce::SpinLock::ScopedLockType sl(refLock);
    refStats.loaded = true;
    refStats.name = file.getFileName();
    refStats.integratedLufs = lufs;
    refStats.rmsDb = rmsDb;
    refStats.peakDb = peakDb;
    refStats.crestDb = (std::max)(0.0f, peakDb - rmsDb);
    refStats.key = detectKeyFromChroma(chroma);
    return true;
}

void LittlekievvAudioProcessor::applyReferenceMatch() {
    float targetLufs = -10.0f, targetPeak = -0.3f;
    {
        juce::SpinLock::ScopedLockType sl(refLock);
        if (!refStats.loaded) return;
        targetLufs = refStats.integratedLufs;
        targetPeak = refStats.peakDb;
    }
    float curLufs = meterLufsInt.load();
    if (curLufs < -50.0f) curLufs = -16.0f;
    float delta = targetLufs - curLufs;
    if (auto* gParam = apvts.getParameter("inputGain")) {
        float cur = apvts.getRawParameterValue("inputGain")->load();
        float next = std::clamp(cur + delta * 0.8f, -12.0f, 24.0f);
        gParam->setValueNotifyingHost(gParam->convertTo0to1(next));
    }
    if (auto* cParam = apvts.getParameter("ceiling")) {
        float next = std::clamp((std::min)(-0.1f, targetPeak), -6.0f, 0.5f);
        cParam->setValueNotifyingHost(cParam->convertTo0to1(next));
    }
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
