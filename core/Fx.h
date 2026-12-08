#pragma once
#include "Biquad.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace nexus {

// EQ de 3 bandas (grave / médio / agudo), estéreo.
class Eq3 {
public:
    void prepare(double sampleRate) { fs = sampleRate; set(0, 0, 0); for (auto& b : f) b.reset(); }
    void set(float lowDb, float midDb, float highDb) {
        for (int c = 0; c < 2; ++c) {
            f[c * 3 + 0].setLowShelf(fs, 120.0, lowDb);
            f[c * 3 + 1].setPeaking(fs, 1200.0, 0.9, midDb);
            f[c * 3 + 2].setHighShelf(fs, 7000.0, highDb);
        }
    }
    inline void process(float& l, float& r) {
        for (int i = 0; i < 3; ++i) { l = f[i].process(l); r = f[3 + i].process(r); }
    }
private:
    double fs = 48000.0;
    Biquad f[6];
};

// Compressor estéreo (feed-forward) com joelho suave, filtro no detector (o grave não "bombeia")
// e mistura paralela (compressão "New York": o ataque natural fica e o corpo cresce).
class Compressor {
public:
    void prepare(double sampleRate) { fs = sampleRate; env = 0.0f; grDb = 0.0f; sc[0].reset(); sc[1].reset(); setSidechainHz(scHz); }
    void set(float thresholdDb, float ratioIn, float attackMs, float releaseMs, float makeupDb, float mixIn = 1.0f, float kneeDb = 6.0f) {
        thr = thresholdDb; ratio = std::max(1.0f, ratioIn); makeup = std::pow(10.0f, makeupDb / 20.0f);
        att = static_cast<float>(std::exp(-1.0 / (std::max(0.1f, attackMs) * 0.001 * fs)));
        rel = static_cast<float>(std::exp(-1.0 / (std::max(1.0f, releaseMs) * 0.001 * fs)));
        mix = std::min(1.0f, std::max(0.0f, mixIn)); knee = std::max(0.0f, kneeDb);
    }
    void setSidechainHz(float hz) { scHz = hz; sc[0].setHighpass(fs, hz, 0.7071); sc[1].setHighpass(fs, hz, 0.7071); }
    inline void process(float& l, float& r) {
        const float dl = sc[0].process(l), dr = sc[1].process(r);
        const float lvl = std::max(std::fabs(dl), std::fabs(dr));
        const float c = lvl > env ? att : rel;
        env = c * env + (1.0f - c) * lvl;
        const float db = 20.0f * std::log10(std::max(env, 1e-6f));
        const float over = db - thr;
        float g;
        if (knee > 0.0f && 2.0f * std::fabs(over) <= knee) { const float x = over + knee * 0.5f; g = (1.0f - 1.0f / ratio) * x * x / (2.0f * knee); }
        else g = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
        grDb = g;
        const float gl = std::pow(10.0f, -grDb / 20.0f) * makeup;
        l = l * (1.0f - mix) + l * gl * mix; r = r * (1.0f - mix) + r * gl * mix;
    }
    float gainReductionDb() const { return grDb; }
private:
    double fs = 48000.0;
    float thr = -18.0f, ratio = 3.0f, makeup = 1.0f, att = 0.99f, rel = 0.999f, env = 0.0f, grDb = 0.0f, mix = 1.0f, knee = 6.0f, scHz = 70.0f;
    Biquad sc[2];
};

// Realce de ataque e sustentação (transient shaper): compara um envelope rápido com um lento.
// attack/sustain de -1 a +1 (cerca de ±12 dB no golpe / na cauda).
class TransientShaper {
public:
    void prepare(double sampleRate) {
        fs = sampleRate; fast = slow = 0.0f;
        fa = coef(0.3); fr = coef(25.0); sa = coef(15.0); sr = coef(25.0);
    }
    void set(float attack, float sustain) { at = std::min(1.0f, std::max(-1.0f, attack)); su = std::min(1.0f, std::max(-1.0f, sustain)); }
    bool active() const { return at != 0.0f || su != 0.0f; }
    inline void process(float& l, float& r) {
        if (!active()) return;
        const float x = std::max(std::fabs(l), std::fabs(r));
        fast = x > fast ? fa * fast + (1 - fa) * x : fr * fast + (1 - fr) * x;
        slow = x > slow ? sa * slow + (1 - sa) * x : sr * slow + (1 - sr) * x;
        const float eps = 1e-5f;
        const float ratioDb = 20.0f * std::log10((fast + eps) / (slow + eps));   // >0 no golpe, <0 na cauda
        const float t = std::min(1.0f, std::max(0.0f, (ratioDb - 1.0f) / 8.0f));
        const float tail = std::min(1.0f, std::max(0.0f, (-ratioDb - 0.5f) / 5.0f));
        const float gDb = at * 12.0f * t + su * 12.0f * tail;
        const float g = std::pow(10.0f, gDb / 20.0f);
        l *= g; r *= g;
    }
private:
    float coef(double ms) const { return static_cast<float>(std::exp(-1.0 / (ms * 0.001 * fs))); }
    double fs = 48000.0;
    float fast = 0, slow = 0, fa = 0, fr = 0, sa = 0, sr = 0, at = 0, su = 0;
};

// Saturação (fita / válvula): arredonda os picos e soma harmônicos, com mistura.
class Saturator {
public:
    void set(float driveDb, float mixIn) { drive = std::pow(10.0f, std::max(0.0f, driveDb) / 20.0f); mix = std::min(1.0f, std::max(0.0f, mixIn)); on = driveDb > 0.05f && mix > 0.0f; norm = 1.0f / std::tanh(drive); }
    bool active() const { return on; }
    inline float shape(float x) const {
        const float y = std::tanh(drive * (x + 0.08f * x * x));   // um pouco assimétrico = harmônicos pares (mais "quente")
        return y * norm * (1.0f / drive) * std::max(1.0f, drive * 0.7f);
    }
    inline void process(float& l, float& r) {
        if (!on) return;
        l = l * (1.0f - mix) + shape(l) * mix; r = r * (1.0f - mix) + shape(r) * mix;
    }
private:
    float drive = 1.0f, mix = 0.0f, norm = 1.0f; bool on = false;
};

// Limitador de pico com antecipação (lookahead): segura o volume sem distorcer. Atraso = lookahead.
class Limiter {
public:
    void prepare(double sampleRate, float lookaheadMs = 1.0f) {
        fs = sampleRate; la = std::max(1, static_cast<int>(lookaheadMs * 0.001 * fs));
        bufL.assign(static_cast<size_t>(la), 0.0f); bufR.assign(static_cast<size_t>(la), 0.0f); pk.assign(static_cast<size_t>(la), 0.0f);
        pos = 0; gain = 1.0f;
        rel = static_cast<float>(std::exp(-1.0 / (0.08 * fs)));
        att = static_cast<float>(std::exp(-1.0 / (std::max(1, la / 2))));
        set(-0.3f);
    }
    void set(float ceilingDb) { ceil = std::pow(10.0f, ceilingDb / 20.0f); }
    int latency() const { return la; }
    inline void process(float& l, float& r) {
        const float a = std::max(std::fabs(l), std::fabs(r));
        pk[static_cast<size_t>(pos)] = a;
        float m = 0.0f; for (float v : pk) m = std::max(m, v);   // maior pico que ainda vai sair
        const float target = m > ceil ? ceil / m : 1.0f;
        gain = target < gain ? att * gain + (1 - att) * target : rel * gain + (1 - rel) * target;
        if (gain > target && target < 1.0f && m * gain > ceil) gain = std::max(target, gain * att);
        const float ol = bufL[static_cast<size_t>(pos)], orr = bufR[static_cast<size_t>(pos)];
        bufL[static_cast<size_t>(pos)] = l; bufR[static_cast<size_t>(pos)] = r;
        pos = (pos + 1) % la;
        l = ol * gain; r = orr * gain;
        reduction = gain;
    }
    float reductionDb() const { return 20.0f * std::log10(std::max(1e-6f, reduction)); }
private:
    double fs = 48000.0;
    int la = 48, pos = 0;
    float gain = 1.0f, rel = 0.999f, att = 0.9f, ceil = 0.966f, reduction = 1.0f;
    std::vector<float> bufL, bufR, pk;
};

// Reverb de sala: reflexões iniciais (as paredes perto) + cauda difusa (rede de 8 atrasos com
// realimentação Householder e amortecimento dos agudos). Tipos: estúdio, sala, salão, igreja, plate.
class Reverb {
public:
    enum Type { Studio = 0, Room, Hall, Church, Plate, kTypes };
    void prepare(double sampleRate) {
        fs = sampleRate;
        const int maxLen = static_cast<int>(0.2 * fs) + 8;
        for (auto& d : line) { d.buf.assign(static_cast<size_t>(maxLen), 0.0f); d.pos = 0; d.lp = 0.0f; }
        erSize = static_cast<int>(0.25 * fs) + 8;
        erL.assign(static_cast<size_t>(erSize), 0.0f); erR.assign(static_cast<size_t>(erSize), 0.0f); erPos = 0;
        configured = false;
        set(0.5f, 0.5f, 0.0f);
    }
    void setType(int t) { t = std::min(static_cast<int>(kTypes) - 1, std::max(0, t)); if (t != type) { type = t; configured = false; } }
    int getType() const { return type; }
    // room 0..1 = tamanho/tempo, damp 0..1 = quanto os agudos morrem, wet = volume da reverb
    void set(float room, float damp, float wetIn) {
        wet = std::max(0.0f, wetIn);
        if (configured && std::fabs(room - lastRoom) < 1e-4f && std::fabs(damp - lastDamp) < 1e-4f) return;
        lastRoom = room; lastDamp = damp; configured = true;
        static const float baseRt[kTypes] = {0.35f, 0.8f, 1.8f, 3.2f, 1.6f};
        static const float baseSize[kTypes] = {0.45f, 0.75f, 1.1f, 1.45f, 0.6f};
        static const float baseDamp[kTypes] = {0.55f, 0.45f, 0.35f, 0.3f, 0.12f};
        const float rt = baseRt[type] * (0.4f + 1.4f * room);
        const float size = baseSize[type] * (0.75f + 0.5f * room);
        const float dm = std::min(0.9f, std::max(0.02f, baseDamp[type] * (0.4f + 1.2f * damp)));
        static const float ms[8] = {29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f};
        for (int i = 0; i < 8; ++i) {
            auto& d = line[i];
            d.len = std::min(static_cast<int>(d.buf.size()) - 2, std::max(8, static_cast<int>(ms[i] * size * 0.001 * fs)));
            d.g = std::pow(10.0f, -3.0f * static_cast<float>(d.len) / (rt * static_cast<float>(fs)));
            d.damp = dm;
        }
        // reflexões iniciais (tempos em ms e ganhos; o plate não tem paredes)
        static const float erMs[12] = {4.3f, 7.9f, 11.2f, 14.6f, 19.1f, 23.4f, 28.8f, 33.5f, 41.0f, 49.7f, 58.3f, 69.0f};
        const float erScale = type == Plate ? 0.25f : size;
        for (int k = 0; k < 12; ++k) {
            tapL[k] = std::min(erSize - 2, static_cast<int>(erMs[k] * erScale * 0.001 * fs));
            tapR[k] = std::min(erSize - 2, static_cast<int>(erMs[(k + 5) % 12] * erScale * 1.07f * 0.001 * fs));
            tapG[k] = (type == Plate ? 0.25f : 0.8f) * std::pow(0.82f, static_cast<float>(k)) * (k % 2 ? -1.0f : 1.0f);
        }
        erLevel = type == Studio ? 0.9f : (type == Plate ? 0.2f : 0.6f);
        tailLevel = type == Studio ? 0.55f : 1.0f;
    }
    inline void process(float inL, float inR, float& outL, float& outR) {
        outL = outR = 0.0f;
        if (wet <= 0.0001f) return;
        // reflexões iniciais
        erL[static_cast<size_t>(erPos)] = inL; erR[static_cast<size_t>(erPos)] = inR;
        float eL = 0.0f, eR = 0.0f;
        for (int k = 0; k < 12; ++k) {
            eL += tapG[k] * erL[static_cast<size_t>((erPos - tapL[k] + erSize) % erSize)];
            eR += tapG[k] * erR[static_cast<size_t>((erPos - tapR[k] + erSize) % erSize)];
        }
        erPos = (erPos + 1) % erSize;
        // cauda difusa (FDN 8x8 Householder)
        float o[8], sum = 0.0f;
        for (int i = 0; i < 8; ++i) {
            auto& d = line[i];
            const float v = d.buf[static_cast<size_t>((d.pos - d.len + static_cast<int>(d.buf.size())) % static_cast<int>(d.buf.size()))];
            d.lp += (1.0f - d.damp) * (v - d.lp);
            o[i] = d.lp * d.g; sum += o[i];
        }
        const float h = sum * 0.25f;   // 2/N
        const float inMono[2] = {inL + 0.3f * eL, inR + 0.3f * eR};
        for (int i = 0; i < 8; ++i) {
            auto& d = line[i];
            const float fbk = o[i] - h;
            d.buf[static_cast<size_t>(d.pos)] = fbk + 0.35f * inMono[i & 1] * (i & 2 ? -1.0f : 1.0f);
            d.pos = (d.pos + 1) % static_cast<int>(d.buf.size());
        }
        const float tL = o[0] - o[2] + o[4] - o[6] + 0.5f * (o[1] - o[5]);
        const float tR = o[1] - o[3] + o[5] - o[7] + 0.5f * (o[2] - o[6]);
        outL = wet * 1.8f * (erLevel * eL + tailLevel * tL);
        outR = wet * 1.8f * (erLevel * eR + tailLevel * tR);
    }
private:
    struct Line { std::vector<float> buf; int pos = 0, len = 100; float g = 0.5f, damp = 0.3f, lp = 0.0f; };
    Line line[8];
    std::vector<float> erL, erR;
    int erSize = 4, erPos = 0, tapL[12] = {}, tapR[12] = {};
    float tapG[12] = {};
    double fs = 48000.0;
    int type = Room;
    bool configured = false;
    float wet = 0.0f, lastRoom = -1, lastDamp = -1, erLevel = 0.6f, tailLevel = 1.0f;
};

// Limitador suave de saída (protege a P.A.).
// Eco estéreo (delay) com realimentação e filtro de agudos no laço.
class Delay {
public:
    void prepare(double sampleRate) {
        fs = sampleRate;
        size = static_cast<int>(fs * 1.6) + 4;
        bufL.assign(static_cast<size_t>(size), 0.0f); bufR.assign(static_cast<size_t>(size), 0.0f);
        pos = 0; lpL = lpR = 0.0f;
    }
    void set(float timeMs, float feedbackIn, float mixIn) {
        d = std::min(size - 2, std::max(1, static_cast<int>(timeMs * 0.001 * fs)));
        fb = std::min(0.92f, std::max(0.0f, feedbackIn)); mix = std::min(1.0f, std::max(0.0f, mixIn));
    }
    // envio: entra só o que cada canal mandar; devolve o eco (molhado)
    inline void processSend(float inL, float inR, float& wetL, float& wetR) {
        wetL = wetR = 0.0f;
        if (mix <= 0.0001f) return;
        const int rp = (pos - d + size) % size;
        const float dl = bufL[static_cast<size_t>(rp)], dr = bufR[static_cast<size_t>(rp)];
        lpL += 0.45f * (dl - lpL); lpR += 0.45f * (dr - lpR);
        bufL[static_cast<size_t>(pos)] = inL + lpR * fb;
        bufR[static_cast<size_t>(pos)] = inR + lpL * fb;
        pos = (pos + 1) % size;
        wetL = dl * mix; wetR = dr * mix;
    }
    inline void process(float& l, float& r) {
        if (mix <= 0.0001f) return;
        const int rp = (pos - d + size) % size;
        const float dl = bufL[static_cast<size_t>(rp)], dr = bufR[static_cast<size_t>(rp)];
        lpL += 0.45f * (dl - lpL); lpR += 0.45f * (dr - lpR);
        // ping-pong leve: a repetição de um lado alimenta o outro
        bufL[static_cast<size_t>(pos)] = l + lpR * fb;
        bufR[static_cast<size_t>(pos)] = r + lpL * fb;
        pos = (pos + 1) % size;
        l += dl * mix; r += dr * mix;
    }
private:
    double fs = 48000.0;
    int size = 4, pos = 0, d = 1;
    float fb = 0.3f, mix = 0.0f, lpL = 0.0f, lpR = 0.0f;
    std::vector<float> bufL, bufR;
};

inline float softLimit(float x) {
    const float t = 0.85f;
    const float a = std::fabs(x);
    if (a <= t) return x;
    const float s = x < 0 ? -1.0f : 1.0f;
    return s * (t + (1.0f - t) * std::tanh((a - t) / (1.0f - t)));
}

} // namespace nexus
