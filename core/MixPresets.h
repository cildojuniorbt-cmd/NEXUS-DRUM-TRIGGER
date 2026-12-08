#pragma once
// Mixagens prontas: um ponto de partida profissional para quem não quer mixar do zero.
// Cada uma ajusta a mistura acústico/kit, o microfone (EQ, ataque, compressão paralela, saturação),
// os sons do kit, a sala (reverb) e o mix final (EQ, compressão, saturação e limitador).
#include "Engine.h"

namespace nexus {

struct MixPreset {
    const char* name;
    const char* desc;
    float blend;                                 // 0 = só acústico, 1 = só kit (Modo HX)
    float eqLow, eqMid, eqHigh;                  // EQ do microfone
    float cThr, cRatio, cAtt, cRel, cGain, cMix; // compressor do microfone
    float trAtt, trSus, sat;                     // ataque / sustentação / saturação do microfone
    float kitAtt, kitSus;                        // ataque / sustentação do kit
    int revType; float revRoom, revDamp, revWet; // sala
    float dlyMix;                                // eco
    bool mEq; float mLow, mMid, mHigh;           // EQ do mix
    bool mComp; float mThr, mRatio, mAtt, mRel, mGain, mMix;
    float mSat;                                  // saturação do mix
};

inline const MixPreset kMixPresets[] = {
    // nome, descrição, blend,   eq L/M/H,        comp thr/ratio/att/rel/gain/mix,  tr att/sus/sat, kit att/sus, rev tipo/tam/agudo/vol, eco, EQ mix, comp mix, sat mix
    {"Natural", "Pouco processado, som da sala", 0.50f,  0.0f, 0.0f, 1.0f,  -20, 2.0f, 15, 150, 1, 0.5f,  0.00f, 0.00f, 0.0f,  0.00f, 0.0f,  1, 0.35f, 0.50f, 0.12f, 0.00f,  false, 0, 0, 0,  false, -12, 2.0f, 10, 150, 0, 1.0f,  0.0f},
    {"Rock", "Pegada, grave firme e brilho", 0.60f,       2.0f, -2.0f, 3.0f, -24, 4.0f, 10, 120, 3, 0.7f,  0.30f, 0.10f, 3.0f,  0.20f, 0.0f,  1, 0.55f, 0.45f, 0.16f, 0.00f,  true, 1.5f, -1.0f, 2.0f,  true, -14, 2.0f, 10, 150, 1, 0.5f,  1.5f},
    {"Pop", "Limpo, moderno e brilhante", 0.70f,           1.0f, -1.0f, 2.5f, -22, 3.0f, 12, 100, 2, 0.6f,  0.20f, 0.00f, 2.0f,  0.15f, -0.1f, 4, 0.45f, 0.30f, 0.14f, 0.00f,  true, 1.0f, 0.0f, 2.5f,  true, -12, 2.5f, 10, 120, 1, 0.6f,  1.0f},
    {"Gospel / Worship", "Encorpado, sala grande", 0.55f,  1.5f, -1.5f, 2.0f, -22, 3.5f, 15, 160, 2, 0.6f,  0.15f, 0.15f, 2.0f,  0.10f, 0.1f,  2, 0.60f, 0.45f, 0.22f, 0.05f,  true, 1.0f, -0.5f, 1.5f,  true, -14, 2.0f, 15, 180, 1, 0.5f,  1.0f},
    {"Jazz", "Natural, macio e aberto", 0.30f,             0.0f, 0.0f, 1.0f,  -18, 1.8f, 25, 200, 0, 0.4f,  0.00f, 0.20f, 1.5f,  0.00f, 0.1f,  1, 0.40f, 0.55f, 0.15f, 0.00f,  false, 0, 0, 0,  false, -12, 2.0f, 10, 150, 0, 1.0f,  0.5f},
    {"Metal", "Ataque máximo, seco e agressivo", 0.80f,    3.0f, -4.0f, 4.0f, -26, 6.0f, 5, 80, 4, 0.8f,    0.50f, -0.20f, 4.0f, 0.40f, -0.2f, 0, 0.30f, 0.40f, 0.10f, 0.00f,  true, 2.0f, -2.0f, 3.0f,  true, -12, 3.0f, 5, 100, 1, 0.6f,   2.0f},
    {"Estúdio seco", "Pronto para gravar e editar", 0.60f, 1.0f, -1.0f, 1.5f, -20, 3.0f, 10, 120, 2, 0.6f,  0.20f, -0.20f, 1.0f, 0.10f, -0.1f, 0, 0.30f, 0.50f, 0.06f, 0.00f,  false, 0, 0, 0,  true, -12, 2.0f, 10, 150, 0, 0.4f,  0.5f},
    {"Ao vivo (arena)", "Grande, impacto de show", 0.65f,  2.0f, -2.0f, 3.0f, -22, 4.0f, 10, 140, 2, 0.65f, 0.25f, 0.10f, 2.5f,  0.20f, 0.1f,  3, 0.55f, 0.40f, 0.20f, 0.00f,  true, 1.5f, -1.0f, 2.0f,  true, -14, 2.5f, 10, 160, 1, 0.5f,  1.5f},
};
constexpr int kNumMixPresets = static_cast<int>(sizeof(kMixPresets) / sizeof(kMixPresets[0]));

// aplica uma mixagem pronta (no Módulo, a mistura acústico/kit e o microfone não mudam nada)
inline void applyMixPreset(EngineParams& p, int idx) {
    if (idx < 0 || idx >= kNumMixPresets) return;
    const auto& m = kMixPresets[idx];
    p.blend = m.blend;
    p.eqLowDb = m.eqLow; p.eqMidDb = m.eqMid; p.eqHighDb = m.eqHigh;
    p.compOn = true;
    p.compThresholdDb = m.cThr; p.compRatio = m.cRatio; p.compAttackMs = m.cAtt; p.compReleaseMs = m.cRel; p.compMakeupDb = m.cGain; p.compMix = m.cMix;
    p.acTransAttack = m.trAtt; p.acTransSustain = m.trSus; p.acSatDb = m.sat;
    p.kitTransAttack = m.kitAtt; p.kitTransSustain = m.kitSus;
    p.reverbType = m.revType; p.reverbRoom = m.revRoom; p.reverbDamp = m.revDamp; p.reverbWet = m.revWet;
    p.delayMix = m.dlyMix;
    p.mEqOn = m.mEq; p.mEqLowDb = m.mLow; p.mEqMidDb = m.mMid; p.mEqHighDb = m.mHigh;
    p.mCompOn = m.mComp; p.mCompThresholdDb = m.mThr; p.mCompRatio = m.mRatio; p.mCompAttackMs = m.mAtt; p.mCompReleaseMs = m.mRel; p.mCompMakeupDb = m.mGain; p.mCompMix = m.mMix;
    p.masterSatDb = m.mSat;
    p.limiterOn = true; p.limiterCeilDb = -0.3f;
    p.mixPreset = idx;
}

} // namespace nexus
