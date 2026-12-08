#pragma once
// Ferramentas do microfone acústico (Modo HX / EAD):
//  - MicVoicing: tipo de microfone. Condensador = só limpa o grave.
//    Dinâmico = pré-amplificador digital (+12 dB) e um pouco de brilho/presença,
//    porque o dinâmico tem menos saída e menos agudo que o condensador.
//  - VirtualStereo: transforma 1 microfone (mono) em estéreo.
//    Espalha os médios e agudos para os lados com atrasos curtos diferentes,
//    mantendo o grave no centro. A soma L+R continua igual ao som original (compatível com mono).
#include "Biquad.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace nexus {

enum class MicType : int { Condenser = 0, Dynamic = 1 };

class MicVoicing {
public:
    static constexpr float kDynamicPreampDb = 12.0f;

    void prepare(double sampleRate) { fs = sampleRate; lastType = -1; lastGain = 1e9f; reset(); }
    void reset() { hp.reset(); pres.reset(); air.reset(); }

    void configure(int type, float gainDb) {
        if (type == lastType && gainDb == lastGain) return;
        lastType = type; lastGain = gainDb;
        const bool dyn = type == static_cast<int>(MicType::Dynamic);
        dynamic = dyn;
        hp.setHighpass(fs, dyn ? 55.0 : 40.0, 0.7071);
        pres.setPeaking(fs, 3200.0, 0.9, dyn ? 2.5 : 0.0);
        air.setHighShelf(fs, 6000.0, dyn ? 5.0 : 0.0);
        gain = std::pow(10.0f, (gainDb + (dyn ? kDynamicPreampDb : 0.0f)) / 20.0f);
    }

    float gainLin() const { return gain; }

    inline float process(float x) {
        float y = hp.process(x * gain);
        if (dynamic) y = air.process(pres.process(y));
        return y;
    }

private:
    double fs = 48000.0;
    Biquad hp, pres, air;
    float gain = 1.0f, lastGain = 1e9f;
    int lastType = -1;
    bool dynamic = false;
};

class VirtualStereo {
public:
    void prepare(double sampleRate) {
        fs = sampleRate;
        hpMid.setHighpass(fs, 450.0, 0.7071);
        hpHigh.setHighpass(fs, 3500.0, 0.7071);
        dMid = std::max(1, static_cast<int>(0.0073 * fs));   // 7,3 ms
        dHigh = std::max(1, static_cast<int>(0.0111 * fs));  // 11,1 ms
        size = dHigh + 4;
        bufMid.assign(static_cast<size_t>(size), 0.0f);
        bufHigh.assign(static_cast<size_t>(size), 0.0f);
        pos = 0;
        hpMid.reset(); hpHigh.reset();
    }

    // width: 0 = mono, 1 = estéreo natural, 1,5 = mais aberto
    inline void process(float x, float width, float& L, float& R) {
        const float m = hpMid.process(x), h = hpHigh.process(x);
        bufMid[static_cast<size_t>(pos)] = m;
        bufHigh[static_cast<size_t>(pos)] = h;
        const float dm = bufMid[static_cast<size_t>((pos - dMid + size) % size)];
        const float dh = bufHigh[static_cast<size_t>((pos - dHigh + size) % size)];
        pos = (pos + 1) % size;
        const float side = (0.38f * dm + 0.30f * dh) * std::max(0.0f, width);
        L = x + side;
        R = x - side;
    }

private:
    double fs = 48000.0;
    Biquad hpMid, hpHigh;
    std::vector<float> bufMid, bufHigh;
    int size = 1, pos = 0, dMid = 1, dHigh = 1;
};

} // namespace nexus
