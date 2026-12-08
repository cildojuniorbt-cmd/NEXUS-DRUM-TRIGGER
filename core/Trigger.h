#pragma once
#include "Biquad.h"
#include <algorithm>
#include <cmath>

namespace nexus {

inline float dbToLin(float db) { return std::pow(10.0f, db / 20.0f); }
inline float linToDb(float lin) { return 20.0f * std::log10(std::max(lin, 1.0e-9f)); }

struct TriggerEvent {
    bool fired = false;
    float velocity = 0.0f; // 0..1
    float peak = 0.0f;     // pico linear medido na janela de leitura
};

// Detector de batida para um microfone.
//  - filtro passa-banda (HP + LP) para isolar a peça (ex.: grave no bumbo)
//  - janela de leitura ("scan") para medir o pico real e obter a dinâmica
//  - tempo de retrigger (máscara) para não disparar duas vezes na mesma batida
class TriggerDetector {
public:
    struct Settings {
        float inputGainDb = 0.0f;
        float thresholdDb = -36.0f;
        float retriggerMs = 70.0f;
        float scanMs = 2.5f;
        float hpHz = 60.0f;
        float lpHz = 6000.0f;
        float dynamics = 1.0f; // expoente da curva de velocity (<1 = mais sensível a toques leves)
    };

    void prepare(double sampleRate) { fs = sampleRate; envRel = static_cast<float>(std::exp(-1.0 / (0.025 * fs))); applyFilters(); reset(); }
    void reset() { for (auto& f : hp) f.reset(); for (auto& f : lp) f.reset(); scanning = false; scanLeft = 0; holdLeft = 0; peak = 0; recentPeak = 0; recentLeft = 0; dyn = 0; env = 0; for (auto& v : envRing) v = 0; envPos = 0; }

    void configure(const Settings& s) {
        const bool filtersChanged = (s.hpHz != cfg.hpHz) || (s.lpHz != cfg.lpHz);
        cfg = s;
        gain = dbToLin(s.inputGainDb);
        thr = dbToLin(s.thresholdDb);
        scanSamples = std::max(1, static_cast<int>(s.scanMs * 0.001 * fs));
        holdSamples = std::max(scanSamples + 1, static_cast<int>(s.retriggerMs * 0.001 * fs));
        // limiar dinâmico: depois de cada batida o limiar sobe e cai devagar (a "cauda" do golpe não dispara de novo)
        dynDecay = static_cast<float>(std::exp(-1.0 / (std::max(5.0f, s.retriggerMs * 1.2f) * 0.001 * fs)));
        if (filtersChanged) applyFilters();
    }

    // Maior pico filtrado nos últimos 'ms' milissegundos (usado para rejeitar "vazamento" entre microfones).
    void setRecentWindowMs(float ms) { recentSamples = std::max(1, static_cast<int>(ms * 0.001 * fs)); }
    float recentLevel() const { return std::max(recentPeak, scanning ? peak : 0.0f); }
    float lastLevel() const { return level; }

    // Processa 1 amostra. 'rejectBelow' > 0 descarta a batida se o pico ficar abaixo desse valor (anti-bleed).
    inline TriggerEvent process(float x, float rejectBelow = 0.0f) {
        const float y = lp[1].process(lp[0].process(hp[1].process(hp[0].process(x * gain))));
        const float a = std::fabs(y);
        level = a;

        if (a >= recentPeak) { recentPeak = a; recentLeft = recentSamples; }
        else if (recentLeft > 0) { --recentLeft; }
        else { recentPeak *= 0.9995f; }

        TriggerEvent ev;
        dyn *= dynDecay;
        // envelope com memória: um golpe novo tem que SUBIR (a cauda de um prato aberto não dispara de novo)
        env = std::max(a, env * envRel);
        const float envAgo = envRing[static_cast<size_t>((envPos + 1) % kEnvLag)];
        envRing[static_cast<size_t>(envPos)] = env; envPos = (envPos + 1) % kEnvLag;
        if (holdLeft > 0) { --holdLeft; return ev; }

        if (!scanning) {
            if (a > thr && a > dyn && a > 2.0f * envAgo) { scanning = true; scanLeft = scanSamples; peak = a; }
            return ev;
        }
        peak = std::max(peak, a);
        if (--scanLeft <= 0) {
            scanning = false;
            holdLeft = holdSamples;
            if (rejectBelow > 0.0f && peak < rejectBelow) return ev; // era vazamento do outro microfone
            dyn = std::max(dyn, peak * 0.5f);
            const float thrDb = linToDb(thr);
            const float range = std::max(6.0f, -thrDb); // de thr até 0 dBFS
            float v = (linToDb(peak) - thrDb) / range;
            v = std::min(1.0f, std::max(0.0f, v));
            v = std::pow(v, std::max(0.2f, cfg.dynamics));
            ev.fired = true;
            ev.peak = peak;
            ev.velocity = std::max(0.04f, v);
        }
        return ev;
    }

private:
    void applyFilters() { // Butterworth de 4a ordem = 2 biquads em cascata
        hp[0].setHighpass(fs, cfg.hpHz, 0.5412); hp[1].setHighpass(fs, cfg.hpHz, 1.3066);
        lp[0].setLowpass(fs, cfg.lpHz, 0.5412); lp[1].setLowpass(fs, cfg.lpHz, 1.3066);
    }

    double fs = 48000.0;
    Settings cfg;
    Biquad hp[2], lp[2];
    float gain = 1.0f, thr = 0.015f, level = 0.0f;
    int scanSamples = 120, holdSamples = 3360;
    bool scanning = false;
    int scanLeft = 0, holdLeft = 0;
    float peak = 0.0f;
    float dyn = 0.0f, dynDecay = 0.999f;
    static constexpr int kEnvLag = 384;   // ~8 ms a 48 kHz
    float envRing[kEnvLag] = {}; int envPos = 0; float env = 0.0f, envRel = 0.9995f;
    float recentPeak = 0.0f;
    int recentLeft = 0, recentSamples = 480;
};

} // namespace nexus
