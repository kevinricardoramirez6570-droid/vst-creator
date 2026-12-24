#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <complex>

namespace littlekievv {

constexpr float kPi = 3.14159265358979323846f;

inline float dbToLin(float db) { return std::pow(10.0f, db / 20.0f); }
inline float linToDb(float x)  { return x <= 1e-6f ? -60.0f : (std::max)(-60.0f, 20.0f * std::log10(x)); }

// Lightweight radix-2 FFT (no extra JUCE DSP module dependencies)
inline void radix2FFT(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * kPi / static_cast<float>(len);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                auto u = a[i + j];
                auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

struct KeyResult {
    int root = 0;
    bool isMinor = true;
    int confidence = 0;
    std::array<float, 12> chroma {};
};

inline const char* noteName(int idx) {
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((idx % 12) + 12) % 12];
}

inline KeyResult detectKeyFromChroma(const std::array<float, 12>& input) {
    static constexpr float majProf[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static constexpr float minProf[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

    float maxV = 1e-6f;
    for (float v : input) maxV = (std::max)(maxV, v);
    std::array<float, 12> c {};
    for (int i = 0; i < 12; ++i) c[i] = input[i] / maxV;

    auto corr = [&](int root, const float* prof) {
        float meanA = 0.0f, meanB = 0.0f;
        for (int i = 0; i < 12; ++i) {
            meanA += c[(i + root) % 12];
            meanB += prof[i];
        }
        meanA /= 12.0f; meanB /= 12.0f;
        float num = 0.0f, da = 0.0f, db = 0.0f;
        for (int i = 0; i < 12; ++i) {
            float x = c[(i + root) % 12] - meanA;
            float y = prof[i] - meanB;
            num += x * y; da += x * x; db += y * y;
        }
        float den = std::sqrt(da * db);
        return den > 1e-6f ? num / den : 0.0f;
    };

    float best = -2.0f, second = -2.0f;
    int bestRoot = 0;
    bool bestMin = true;
    for (int r = 0; r < 12; ++r) {
        float m1 = corr(r, majProf);
        if (m1 > best) { second = best; best = m1; bestRoot = r; bestMin = false; }
        else if (m1 > second) second = m1;
        float m2 = corr(r, minProf);
        if (m2 > best) { second = best; best = m2; bestRoot = r; bestMin = true; }
        else if (m2 > second) second = m2;
    }

    KeyResult res;
    res.root = bestRoot;
    res.isMinor = bestMin;
    res.chroma = c;
    float conf = (best + 0.25f) / 1.1f + (best - second) * 0.45f;
    res.confidence = static_cast<int>(std::clamp(conf, 0.0f, 1.0f) * 100.0f);
    return res;
}

// 1-pole / cascade Linkwitz-Riley-style crossover for ultra-low CPU
struct CrossoverFilter {
    float coeff = 0.05f;
    float s1L = 0.0f, s1R = 0.0f, s2L = 0.0f, s2R = 0.0f;

    void setFreq(double sr, float freq) {
        float f = std::clamp(freq, 20.0f, static_cast<float>(sr) * 0.42f);
        coeff = 1.0f - std::exp(-2.0f * kPi * f / static_cast<float>(sr));
    }

    inline void process(float inL, float inR, float& loL, float& loR, float& hiL, float& hiR) {
        s1L += coeff * (inL - s1L);
        s1R += coeff * (inR - s1R);
        s2L += coeff * (s1L - s2L);
        s2R += coeff * (s1R - s2R);
        loL = s2L; loR = s2R;
        hiL = inL - s2L; hiR = inR - s2R;
    }
};

// Simple K-weighting high-pass approximation for LUFS metering
struct KWeightHP {
    float a = 0.995f, pxL = 0.0f, pyL = 0.0f, pxR = 0.0f, pyR = 0.0f;
    void prepare(double sr) {
        a = std::exp(-2.0f * kPi * 38.0f / static_cast<float>(sr));
    }
    inline float processMono(float l, float r) {
        float yL = a * (pyL + l - pxL); pxL = l; pyL = yL;
        float yR = a * (pyR + r - pxR); pxR = r; pyR = yR;
        return 0.5f * (yL * yL + yR * yR);
    }
};

struct ClipperStage {
    static inline float processSample(float x, float driveLin, float ceilLin, float softness, float warmth, int mode) {
        float s = x * driveLin;
        if (warmth > 0.001f) {
            s += warmth * 0.12f * s * std::abs(s) * 0.4f;
        }
        float c = (std::max)(0.05f, ceilLin);
        float n = s / c;
        float shaped = n;

        if (mode == 0) { // Hard / Soft Knee
            float knee = softness * 0.6f;
            float a = std::abs(n);
            if (knee < 0.06f) shaped = std::clamp(n, -1.0f, 1.0f);
            else if (a <= 1.0f - knee) shaped = n;
            else if (a >= 1.0f + knee) shaped = (n >= 0.0f ? 1.0f : -1.0f);
            else {
                float t = (a - (1.0f - knee)) / (2.0f * knee);
                shaped = (n >= 0.0f ? 1.0f : -1.0f) * (std::min)(1.0f, (1.0f - knee) + t * knee * (2.0f - t));
            }
        } else if (mode == 1) { // Soft Tanh
            float k = 1.0f + (1.0f - softness) * 3.8f;
            shaped = std::tanh(n * k) / std::tanh(k);
        } else if (mode == 2) { // Cubic
            float a = std::abs(n);
            float k = 0.25f + softness * 0.75f;
            shaped = (a >= 1.5f) ? (n >= 0.0f ? 1.0f : -1.0f) : std::clamp(n - (k * n * n * n) / 6.75f, -1.0f, 1.0f);
        } else { // Tape asymmetric saturation
            float drive = 1.15f + (1.0f - softness) * 1.4f;
            float asym = n >= 0.0f ? 1.0f : 0.94f;
            shaped = (std::atan(n * drive * asym) / std::atan(drive)) * 0.99f;
        }
        return std::clamp(shaped * c, -1.0f, 1.0f);
    }
};

struct LookaheadLimiter {
    std::vector<float> bufL, bufR;
    int writeIdx = 0;
    int maxDelay = 512;
    int activeDelay = 96;
    float env = 1.0f;
    float attackC = 0.001f;
    float releaseC = 0.0001f;
    float currentGrDb = 0.0f;

    void prepare(double sr) {
        maxDelay = (std::max)(64, static_cast<int>(sr * 0.012)); // up to 12ms
        bufL.assign(maxDelay, 0.0f);
        bufR.assign(maxDelay, 0.0f);
        writeIdx = 0;
        env = 1.0f;
    }

    void update(double sr, float lookaheadMs, float attackMs, float releaseMs, int style) {
        float atkScale = 1.0f, relScale = 1.0f;
        if (style == 0)      { atkScale = 1.35f; relScale = 1.35f; } // Transparent
        else if (style == 1) { atkScale = 0.75f; relScale = 0.75f; } // Punchy
        else if (style == 2) { atkScale = 1.25f; relScale = 1.15f; } // Dynamic
        else if (style == 3) { atkScale = 0.45f; relScale = 0.55f; } // Aggressive

        activeDelay = std::clamp(static_cast<int>(sr * (lookaheadMs / 1000.0f)), 1, maxDelay - 1);
        attackC = std::exp(-1.0f / (std::max)(1.0f, static_cast<float>(sr) * (attackMs * atkScale / 1000.0f)));
        releaseC = std::exp(-1.0f / (std::max)(1.0f, static_cast<float>(sr) * (releaseMs * relScale / 1000.0f)));
    }

    inline void process(float& L, float& R, float ceilLin, float linkPct) {
        float absL = std::abs(L), absR = std::abs(R);
        float maxP = (std::max)(absL, absR);
        float avgP = 0.5f * (absL + absR);
        float peak = avgP * (1.0f - linkPct) + maxP * linkPct;

        float target = (peak > ceilLin && ceilLin > 0.001f) ? (peak / ceilLin) : 1.0f;
        if (target > env) env = attackC * env + (1.0f - attackC) * target;
        else env = releaseC * env + (1.0f - releaseC) * (std::max)(1.0f, target);

        int readIdx = writeIdx - activeDelay;
        if (readIdx < 0) readIdx += maxDelay;
        float dL = bufL[readIdx];
        float dR = bufR[readIdx];
        bufL[writeIdx] = L;
        bufR[writeIdx] = R;
        writeIdx = (writeIdx + 1) % maxDelay;

        float g = env > 1.0f ? (1.0f / env) : 1.0f;
        currentGrDb = 20.0f * std::log10((std::max)(env, 1.0f));
        L = std::clamp(dL * g, -ceilLin, ceilLin);
        R = std::clamp(dR * g, -ceilLin, ceilLin);
    }
};

} // namespace littlekievv
