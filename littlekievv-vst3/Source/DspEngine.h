#pragma once
#include <cmath>
#include <algorithm>
#include <vector>

namespace littlekievv {

struct CrossoverLR2 {
    float coeff = 0.05f;
    float lpL = 0.f, lpR = 0.f;
    void prepare(double sr, float freq) {
        coeff = 1.0f - std::exp(-2.0f * 3.14159265f * freq / static_cast<float>(sr));
    }
    inline void process(float inL, float inR, float& outLowL, float& outLowR, float& outHighL, float& outHighR) {
        lpL += coeff * (inL - lpL);
        lpR += coeff * (inR - lpR);
        outLowL = lpL; outLowR = lpR;
        outHighL = inL - lpL; outHighR = inR - lpR;
    }
};

struct ClipperStage {
    static inline float processSample(float x, float driveLin, float ceilLin, float softness, int mode) {
        float s = x * driveLin;
        float c = std::max(0.05f, ceilLin);
        float n = s / c;
        float shaped = n;
        if (mode == 0) { // Hard / Soft-knee
            float knee = softness * 0.6f;
            float a = std::abs(n);
            if (knee < 0.05f) shaped = std::clamp(n, -1.0f, 1.0f);
            else if (a <= 1.0f - knee) shaped = n;
            else if (a >= 1.0f + knee) shaped = (n >= 0.f ? 1.f : -1.f);
            else {
                float t = (a - (1.0f - knee)) / (2.0f * knee);
                shaped = (n >= 0.f ? 1.f : -1.f) * std::min(1.0f, (1.0f - knee) + t * knee * (2.0f - t));
            }
        } else if (mode == 1) { // Soft Tanh
            float k = 1.0f + (1.0f - softness) * 3.8f;
            shaped = std::tanh(n * k) / std::tanh(k);
        } else if (mode == 2) { // Cubic
            float a = std::abs(n);
            float k = 0.25f + softness * 0.75f;
            shaped = (a >= 1.5f) ? (n >= 0.f ? 1.f : -1.f) : std::clamp(n - (k * n * n * n) / 6.75f, -1.0f, 1.0f);
        } else { // Tape
            float drive = 1.15f + (1.0f - softness) * 1.4f;
            float asym = n >= 0.f ? 1.0f : 0.94f;
            shaped = (std::atan(n * drive * asym) / std::atan(drive)) * 0.99f;
        }
        return std::clamp(shaped * c, -1.0f, 1.0f);
    }
};

struct LookaheadLimiter {
    std::vector<float> bufL, bufR;
    int writeIdx = 0;
    float env = 1.0f;
    float attackC = 0.001f;
    float releaseC = 0.0001f;
    float currentGrDb = 0.0f;

    void prepare(double sr, float lookaheadMs) {
        int size = std::max(16, static_cast<int>(sr * (lookaheadMs / 1000.0f)));
        bufL.assign(size, 0.0f);
        bufR.assign(size, 0.0f);
        writeIdx = 0;
        env = 1.0f;
    }

    void setTimes(double sr, float attackMs, float releaseMs) {
        attackC = std::exp(-1.0f / std::max(1.0f, static_cast<float>(sr) * (attackMs / 1000.0f)));
        releaseC = std::exp(-1.0f / std::max(1.0f, static_cast<float>(sr) * (releaseMs / 1000.0f)));
    }

    inline void process(float& L, float& R, float ceilLin) {
        float peak = std::max(std::abs(L), std::abs(R));
        float target = (peak > ceilLin && ceilLin > 0.001f) ? (peak / ceilLin) : 1.0f;
        if (target > env) env = attackC * env + (1.0f - attackC) * target;
        else env = releaseC * env + (1.0f - releaseC) * std::max(1.0f, target);

        float dL = bufL[writeIdx];
        float dR = bufR[writeIdx];
        bufL[writeIdx] = L;
        bufR[writeIdx] = R;
        writeIdx = (writeIdx + 1) % static_cast<int>(bufL.size());

        float g = env > 1.0f ? (1.0f / env) : 1.0f;
        currentGrDb = 20.0f * std::log10(std::max(env, 1.0f));
        L = std::clamp(dL * g, -ceilLin, ceilLin);
        R = std::clamp(dR * g, -ceilLin, ceilLin);
    }
};

} // namespace littlekievv
