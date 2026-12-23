#pragma once
#include "Fx.h"
#include "Sounds.h"
#include "Spectral.h"
#include "Aec.h"
#include "MicTools.h"
#include "Trigger.h"
#include <array>
#include <atomic>
#include <cmath>

namespace nexus {

constexpr int kNumPads = 16;   // módulo (bateria eletrônica): até 16 peças, cada uma ligada a uma entrada da interface
constexpr int kNumZones = 6;
constexpr int kChannels = 22;  // canais do mixer interno: 16 peças do módulo + 6 peças do EAD   // EAD: bumbo, caixa, chimbal, tom 1, tom 2, prato (reconhecidos pelo espectro)
constexpr int kMaxInputs = 16;
constexpr int kMaxOutputs = 8;

enum class Mode : int { Module = 0, Hybrid = 1 };

// Parâmetros editáveis em tempo real (a interface escreve, o áudio lê).
struct PadParams {
    std::atomic<int> sound{0};
    std::atomic<int> outRoute{0};            // 0 = mix estéreo; 1..8 = saída independente (1 = só L, 2 = só R, 3..8 = canais extras)
    std::atomic<int> inputChannel{0};        // entrada da interface (0 = entrada 1) - só no módulo virtual
    std::atomic<float> level{1.0f};          // 0..1.5
    std::atomic<float> pitchSemis{0.0f};     // -12..+12
    std::atomic<float> pan{0.0f};            // -1..+1
    std::atomic<float> inputGainDb{0.0f};
    std::atomic<float> thresholdDb{-36.0f};
    std::atomic<float> retriggerMs{70.0f};
    std::atomic<float> holdMs{2.5f};         // tempo de leitura do pico (mede a força da batida; mais tempo = mais preciso, mais atraso)
    std::atomic<float> hpHz{60.0f};
    std::atomic<float> lpHz{6000.0f};
    std::atomic<bool> mute{false}, solo{false};
    // efeitos por canal (como numa mesa de som)
    std::atomic<float> revSend{1.0f};        // envio para o reverb (0..2; 1 = normal)
    std::atomic<float> dlySend{1.0f};        // envio para o eco (0..2; 1 = normal)
    std::atomic<float> chEqLowDb{0.0f}, chEqMidDb{0.0f}, chEqHighDb{0.0f};
    std::atomic<float> dynamics{1.0f};       // curva de velocity
    std::atomic<float> velocitySens{1.0f};   // 0 = volume fixo, 1 = totalmente dinâmico

    void setup(int snd, int ch, float thr, float hp, float lp, float retrig, float pn) {
        sound = snd; inputChannel = ch; thresholdDb = thr; hpHz = hp; lpHz = lp; retriggerMs = retrig; pan = pn;
    }
};

struct EngineParams {
    PadParams pad[kNumPads];     // módulo virtual
    PadParams zone[kNumZones];   // EAD (par estéreo -> zonas por frequência)
    std::atomic<int> activePads{2};
    std::atomic<int> mode{static_cast<int>(Mode::Module)};
    std::atomic<float> bleedReject{0.3f};    // 0..1 (rejeição de vazamento entre microfones / faixas)
    std::atomic<float> master{0.9f};

    // Reverb (vale para os dois modos)
    std::atomic<float> reverbRoom{0.5f}, reverbDamp{0.5f}, reverbWet{0.0f};

    // EAD: acústico + eletrônico
    std::atomic<float> acRevSend{1.0f}, acDlySend{1.0f}; // envios dos microfones acústicos (EAD)
    std::atomic<float> acousticLevel{0.8f};   // nível do par estéreo de microfones (Mic 1 = E, Mic 2 = D)
    std::atomic<float> stereoWidth{1.0f};     // 0 = mono, 1 = estéreo natural, 1.5 = mais aberto
    std::atomic<float> electronicLevel{1.0f};
    std::atomic<float> eqLowDb{0.0f}, eqMidDb{0.0f}, eqHighDb{0.0f};
    std::atomic<float> compThresholdDb{-18.0f}, compRatio{3.0f}, compAttackMs{8.0f}, compReleaseMs{120.0f}, compMakeupDb{0.0f};
    std::atomic<bool> compOn{true};

    // Efeitos do barramento principal (valem para tudo que sai no mix estéreo)
    std::atomic<float> mEqLowDb{0.0f}, mEqMidDb{0.0f}, mEqHighDb{0.0f};
    std::atomic<float> mCompThresholdDb{-12.0f}, mCompRatio{2.0f}, mCompAttackMs{10.0f}, mCompReleaseMs{150.0f}, mCompMakeupDb{0.0f};
    std::atomic<bool> mCompOn{false}, mEqOn{false};
    std::atomic<float> delayMs{320.0f}, delayFeedback{0.35f}, delayMix{0.0f};

    // MIDI: nota de cada pad / peça do EAD (padrão General MIDI) e saída MIDI
    std::atomic<int> midiNote[kNumPads]{};
    std::atomic<int> midiZoneNote[6] = {{36}, {38}, {42}, {48}, {45}, {49}};
    std::atomic<bool> midiOutOn{false};
    std::atomic<int> midiOutChannel{10};

    // Comandos vindos da interface
    std::atomic<int> manualHit[kNumPads]{};  // velocity*1000 (0 = nenhum)
    std::atomic<int> manualZone[kNumZones] = {{0}, {0}, {0}, {0}, {0}, {0}};
    std::atomic<bool> learn{false};          // "Aprender": a próxima batida seleciona a peça/entrada
    std::atomic<int> calibZone{-1};          // >=0: aprendendo o som dessa peça
    std::atomic<float> profile[kNumZones][kBands];   // impressão digital de cada peça (0 = usar o padrão)
    std::atomic<float> blend{0.5f};          // 0 = só acústico, 1 = só kit eletrônico
    std::atomic<bool> antiFeedback{false};   // tira do microfone o som que o app toca nas caixas
    // EAD com trigger no bumbo (como o Yamaha EAD10): o bumbo dispara por um trigger físico numa entrada própria,
    // e o(s) microfone(s) ficam só para o som acústico. O trigger nunca vai para o som.
    std::atomic<bool> eadKickTrigger{false};
    std::atomic<int> eadTrigInput{1};        // entrada do trigger (0 = entrada 1; padrão: entrada 2)
    std::atomic<int> eadMicInput{0};         // entrada do microfone (padrão: entrada 1)
    std::atomic<int> eadMic2Input{-1};       // 2º microfone para estéreo real (-1 = nenhum: mono + estéreo virtual)
    // triggers extras do Modo HX (como as entradas 3 a 6 do EAD10): caixa, tom 1 e tom 2 (-1 = sem trigger)
    std::atomic<int> eadExtraIn[3] = {{-1}, {-1}, {-1}};
    // Mapa de vazamento do Módulo: quanto de uma batida na peça q chega no trigger da peça p (aprendido tocando cada peça sozinha).
    std::atomic<float> xtMap[kNumPads][kNumPads]{};   // [q][p], fração do pico de q
    std::atomic<int> xtCount[kNumPads]{};             // quantas batidas de q já foram medidas (0 = ainda não aprendida)
    std::atomic<bool> xtSmart{true};                  // usa o mapa e a força de cada peça (desligado = só o controle CROSSTALK)
    std::atomic<bool> xtLearn{false};                 // modo APRENDER VAZAMENTO ligado
    std::atomic<float> padRef[kNumPads]{};   // Módulo: força normal de cada peça no trigger dela (aprendida tocando; guardada com a sessão)
    std::atomic<float> kickRef{0.0f};        // força normal do bumbo no trigger (aprendida tocando; guardada com a sessão)
    std::atomic<float> trigXtalk{0.25f};
    std::atomic<bool> kickMicCheck{true};    // batida fraca no trigger do bumbo: confere no microfone se foi mesmo o bumbo (ou a caixa/tons vibrando o aro)     // crosstalk (como no EAD10): batida no trigger mais fraca que isto × a força normal dos bumbos = vibração de outra peça
    std::atomic<bool> eadMicDetect{false};   // também reconhecer as outras peças pelo microfone (o bumbo vem só do trigger)
    std::atomic<int> micType{0};             // 0 = condensador, 1 = dinâmico (ganha pré-amplificador +12 dB e brilho)
    std::atomic<float> micGainDb{0.0f};      // ganho extra do microfone (-12..+24 dB)
    std::atomic<bool> virtualStereo{true};   // 1 microfone só: cria estéreo virtual (a Largura passa a funcionar)
    std::atomic<bool> bypass{false};
    // Módulo: chimbal e pratos pelos overheads (som real de 2 microfones, sem pads)
    std::atomic<bool> ohEnabled{false};
    std::atomic<int> ohInputL{7}, ohInputR{8};   // entradas dos overheads (padrão: 8 e 9)
    std::atomic<float> ohLevel{1.0f};         // Bypass (EAD/HX): sai só o som acústico cru do microfone, sem sons nem efeitos
    std::atomic<int> previewSound{-1};

    // ---- Mixagem profissional
    // Alinhamento entre o microfone e os sons do kit (Modo HX): + atrasa o microfone, − atrasa os sons
    std::atomic<float> alignMs{0.0f};
    std::atomic<bool> micInvert{false};      // inverte a fase do microfone
    std::atomic<bool> autoAlign{false};      // mede sozinho nas próximas batidas do bumbo
    std::atomic<int> reverbType{1};          // 0 estúdio, 1 sala, 2 salão, 3 igreja, 4 plate
    std::atomic<float> acTransAttack{0.0f}, acTransSustain{0.0f};   // ataque / sustentação do microfone (-1..1)
    std::atomic<float> kitTransAttack{0.0f}, kitTransSustain{0.0f}; // idem para os sons do kit
    std::atomic<float> acSatDb{0.0f};        // saturação do microfone (0..12 dB)
    std::atomic<float> masterSatDb{0.0f};    // saturação do mix (0..12 dB)
    std::atomic<float> compMix{1.0f};        // compressão paralela do microfone (0 = sem, 1 = toda)
    std::atomic<float> mCompMix{1.0f};       // compressão paralela do mix
    std::atomic<bool> limiterOn{true};
    std::atomic<float> limiterCeilDb{-0.3f};
    std::atomic<int> mixPreset{-1};          // mixagem pronta escolhida (-1 = personalizada)

    EngineParams() {
        for (auto& z : profile) for (auto& v : z) v = 0.0f;
        // módulo: bumbo, caixa, tom 1-3, surdo 1-2, chimbal, ataque 1-2, splash 1, stack, splash 2, ataque 3, china, condução
        pad[0].setup(0, 0, -30.0f, 40.0f, 1500.0f, 70.0f, 0.0f);
        pad[1].setup(3, 1, -36.0f, 120.0f, 6000.0f, 70.0f, 0.0f);
        pad[2].setup(10, 2, -36.0f, 60.0f, 4000.0f, 60.0f, -0.3f);
        pad[3].setup(10, 3, -36.0f, 60.0f, 4000.0f, 60.0f, -0.1f);
        pad[4].setup(11, 4, -36.0f, 60.0f, 4000.0f, 60.0f, 0.1f);
        pad[5].setup(12, 5, -36.0f, 40.0f, 3000.0f, 60.0f, 0.35f);
        pad[6].setup(12, 6, -36.0f, 40.0f, 3000.0f, 60.0f, 0.5f);
        pad[7].setup(8, 7, -36.0f, 3000.0f, 16000.0f, 40.0f, -0.35f);
        const float cymPan[8] = {-0.45f, -0.6f, -0.2f, 0.0f, 0.2f, 0.4f, 0.65f, 0.5f};
        for (int i = 8; i < kNumPads; ++i) pad[i].setup(i == 15 ? 15 : 13, i, -36.0f, 2000.0f, 16000.0f, 120.0f, cymPan[i - 8]);
        static const int gm[kNumPads] = {36, 38, 50, 48, 47, 43, 41, 42, 49, 57, 55, 53, 55, 52, 52, 51};
        for (int i = 0; i < kNumPads; ++i) midiNote[i] = gm[i];
        // EAD: faixas de frequência do par estéreo
        zone[0].setup(0, 0, -30.0f, 30.0f, 150.0f, 70.0f, 0.0f);      // bumbo = graves
        zone[1].setup(3, 0, -32.0f, 800.0f, 4000.0f, 70.0f, 0.0f);    // caixa = médios
        zone[2].setup(8, 0, -30.0f, 7000.0f, 16000.0f, 40.0f, 0.25f); // chimbal = agudos
        zone[3].setup(10, 0, -32.0f, 60.0f, 4000.0f, 60.0f, -0.2f);   // tom 1
        zone[4].setup(12, 0, -32.0f, 60.0f, 4000.0f, 60.0f, 0.3f);    // tom 2 / surdo
        zone[5].setup(13, 0, -32.0f, 2000.0f, 16000.0f, 120.0f, -0.4f); // prato
    }
};

// Medidores e eventos para a interface.
struct EngineStatus {
    std::atomic<float> inputLevel[kMaxInputs]{};
    std::atomic<float> inputHold[kMaxInputs]{};   // pico guardado até a tela ler (DETECTAR entrada)
    std::atomic<float> lastVelocity[kNumPads]{};
    std::atomic<unsigned> hitCount[kNumPads]{};
    std::atomic<float> outputLevel{0.0f};
    std::atomic<float> gainReductionDb{0.0f};
    std::atomic<int> calibCount{0};
    std::atomic<unsigned> xtalkRejected{0};
    std::atomic<unsigned> xtLearnHits{0};     // batidas medidas no APRENDER VAZAMENTO   // batidas ignoradas como vibração de outra peça (crosstalk)      // batidas capturadas na calibração em andamento
    std::atomic<int> calibDone{-1};      // última zona calibrada (para a interface avisar)
    std::atomic<int> learnedInput{-1};   // entrada em que a batida foi ouvida (modo Aprender)
    std::atomic<int> learnedZone{-1};    // peça reconhecida (modo Aprender, EAD)
    std::atomic<int> alignHits{0};       // batidas medidas no alinhamento automático
    std::atomic<float> alignResultMs{0.0f};
    std::atomic<unsigned> alignDone{0};  // muda quando um alinhamento automático termina
    std::atomic<float> limiterDb{0.0f};  // redução do limitador
    std::atomic<int> wantSound{-1};      // som pedido que ainda não estava carregado
    std::atomic<int> wantReplay{-1};     // toque da tela num som que ainda carregava (tocar de novo quando chegar)
    // fila de batidas para a saída MIDI (1 produtor = áudio, 1 consumidor = thread MIDI)
    struct HitEvent { int idx = 0; bool zone = false; float vel = 0.0f; };
    HitEvent hitQueue[64];
    std::atomic<unsigned> hitHead{0}, hitTail{0};
    void pushHit(int idx, bool zone, float vel) {
        const unsigned h = hitHead.load(std::memory_order_relaxed);
        if (h - hitTail.load(std::memory_order_acquire) >= 64) return;
        hitQueue[h & 63] = {idx, zone, vel};
        hitHead.store(h + 1, std::memory_order_release);
    }
    bool popHit(HitEvent& e) {
        const unsigned t = hitTail.load(std::memory_order_relaxed);
        if (t == hitHead.load(std::memory_order_acquire)) return false;
        e = hitQueue[t & 63];
        hitTail.store(t + 1, std::memory_order_release);
        return true;
    }
};

// Gravação (aba GRAVAR): o motor entrega cada faixa separada, amostra por amostra.
// Faixa 0 = mix (pronto ou seco). Modo HX: 1 = microfone cru, 2 = kit (sons somados), 3 = trigger cru.
// Módulo: 1 = bumbo, 2 = caixa, 3 = tons e surdos, 4 = chimbal e pratos (ou os overheads).
constexpr int kRecTracks = 5;
struct RecTap {
    float* L[kRecTracks] = {};
    float* R[kRecTracks] = {};
    bool dryMix = false;            // mix seco: sem reverb, eco e efeitos do master
    struct Hit { int idx = 0; bool zone = false; float vel = 0.0f; int offset = 0; };
    static constexpr int kMaxHits = 256;
    Hit hits[kMaxHits];
    int numHits = 0;
};

class Engine {
public:
    RecTap* tap = nullptr;          // quando ligado, recebe as faixas do bloco (o app aponta os buffers antes de cada bloco)

    EngineParams params;
    EngineStatus status;

    void prepare(double sampleRate) {
        fs = sampleRate;
        bank.build(fs);
        for (int i = 0; i < kNumPads; ++i) { det[i].prepare(fs); det[i].setRecentWindowMs(12.0f); }
        sdet.prepare(fs); kdet.prepare(fs); for (auto& d : xdet) d.prepare(fs); micVoice[0].prepare(fs); micVoice[1].prepare(fs); vstereo.prepare(fs); aec[0].prepare(1024); aec[1].prepare(1024); prevOut = 0.0f;
        for (auto& h : zoneHold) h = 0;
        calSeen = -1; calN = 0;
        eq.prepare(fs); for (auto& q : chEq) q.prepare(fs); for (auto& v : chEqSet) v[0] = v[1] = v[2] = 0.0f; comp.prepare(fs); reverb.prepare(fs); meq.prepare(fs); mcomp.prepare(fs); delay.prepare(fs);
        acTs.prepare(fs); kitTs.prepare(fs); limiter.prepare(fs, 1.0f);
        comp.setSidechainHz(60.0f); mcomp.setSidechainHz(90.0f);
        micDelay[0].assign(static_cast<size_t>(fs * 0.032) + 4, 0.0f); micDelay[1] = micDelay[0]; mdPos = 0;
        alnBuf.assign(8192, 0.0f); alnPos = 0; alnLp = 0.0f; alnPending = -1; alnN = 0; alnSum = 0.0; clock = 0;
        for (auto& v : voices) v = Voice{};
        voiceCounter = 0;
        outMeter = 0.0f;
    }

    const SoundBank& sounds() const { return bank; }
    SoundBank& soundBank() { return bank; }
    const SoundBank& soundBank() const { return bank; }

    // inputs: um ponteiro por canal de entrada da interface (nIn canais). Saída estéreo.
    // extra: buffers das saídas 3..8 (kMaxOutputs-2 ponteiros; pode ser nullptr). Os sons com saída "1" e "2" vão para L e R.
    void processBlock(const float* const* inputs, int nIn, float* outL, float* outR, int n, float* const* extra = nullptr) {
        const Mode mode = static_cast<Mode>(params.mode.load(std::memory_order_relaxed));
        const bool hybrid = mode == Mode::Hybrid;
        nIn = std::min(nIn, kMaxInputs);
        // EAD: quais entradas são microfone e qual é o trigger do bumbo
        kickTrig = hybrid && params.eadKickTrigger.load() && nIn >= 2;
        micDetect = !kickTrig || params.eadMicDetect.load();
        const int trigIn = kickTrig ? std::min(nIn - 1, std::max(0, params.eadTrigInput.load())) : -1;
        int micA = 0, micB = nIn >= 2 ? 1 : 0;
        if (kickTrig) {
            // microfone escolhido pelo usuário (se for válido e diferente do trigger); senão, a primeira entrada livre
            const int mSel = params.eadMicInput.load();
            micA = (mSel >= 0 && mSel < nIn && mSel != trigIn) ? mSel : (trigIn == 0 ? 1 : 0);
            const int m2 = params.eadMic2Input.load();
            micB = (m2 >= 0 && m2 < nIn && m2 != trigIn && m2 != micA) ? m2 : micA;   // sem mic 2: mono (estéreo virtual)
        }
        if (kickTrig) kdet.configure(settingsOf(params.zone[0]));
        micCheck = params.kickMicCheck.load() && !params.bypass.load();
        capSamplesMic = static_cast<long long>(0.008 * fs);
        for (auto& t : trigIdle) t = std::min<long long>(t + n, 1LL << 40);   // tempo sem batida nem vazamento em cada trigger
        trigStale = static_cast<long long>(12.0 * fs);
        {   // referência do bumbo: acompanha a sensibilidade e volta com a sessão salva
            const float g = params.zone[0].inputGainDb.load();
            if (refGainDb > -900.0f && g != refGainDb && trigRef[0] > 0.0f) { trigRef[0] *= dbToLin(g - refGainDb); refPub = trigRef[0]; params.kickRef.store(refPub); }
            refGainDb = g;
            const float pr = params.kickRef.load();
            if (pr != refPub) { trigRef[0] = std::max(0.0f, pr); trigIdle[0] = trigStale; refPub = pr; }
        }
        // triggers extras (caixa, tom 1, tom 2): cada um na sua entrada, com filtro largo de trigger
        for (int k = 0; k < 3; ++k) {
            const int in = params.eadExtraIn[k].load();
            xin[k] = (hybrid && in >= 0 && in < nIn && in != trigIn) ? in : -1;
            extraZone[kExtraZone[k]] = xin[k] >= 0;
            if (xin[k] >= 0) { auto st = settingsOf(params.zone[kExtraZone[k]]); st.hpHz = 40.0f; st.lpHz = 7000.0f; xdet[k].configure(st); }
        }
        const bool monoMic = micB == micA;
        const bool vStereo = hybrid && monoMic && params.virtualStereo.load();
        const bool bypassOn = hybrid && params.bypass.load();
        const bool ohModule = !hybrid && params.ohEnabled.load();
        const int ohL = std::min(kMaxInputs - 1, std::max(0, params.ohInputL.load())), ohR = std::min(kMaxInputs - 1, std::max(0, params.ohInputR.load()));
        const float ohLvl = params.ohLevel.load() * (ohL < nIn ? 1.0f : 0.0f);
        if (hybrid) { const int mt = params.micType.load(); const float mg = params.micGainDb.load(); micVoice[0].configure(mt, mg); micVoice[1].configure(mt, mg); }

        const int active = std::min(kNumPads, std::max(1, params.activePads.load()));
        int chan[kNumPads];
        for (int p = 0; p < kNumPads; ++p) {
            chan[p] = std::min(kMaxInputs - 1, std::max(0, params.pad[p].inputChannel.load()));
            det[p].configure(settingsOf(params.pad[p]));
        }
        {   // EAD: reconhecedor espectral
            SpectralSettings ss;
            float minThr = 0.0f;
            for (int z = 0; z < kNumZones; ++z) minThr = std::min(minThr, params.zone[z].thresholdDb.load() + std::min(0.0f, params.zone[z].inputGainDb.load()));
            ss.minThresholdDb = std::max(-60.0f, minThr - 6.0f);
            ss.relReject = 0.2f + 0.5f * params.bleedReject.load();
            sdet.configure(ss);
            float pr[kNumZones][kBands];
            for (int z = 0; z < kNumZones; ++z) {
                float nrm = 0.0f;
                for (int b = 0; b < kBands; ++b) { pr[z][b] = params.profile[z][b].load(); nrm += pr[z][b] * pr[z][b]; }
                if (nrm < 1e-9f) { const float* d = defaultProfile(z); for (int b = 0; b < kBands; ++b) pr[z][b] = d[b]; }
            }
            sdet.setProfiles(pr, kNumZones);
        }

        const float bleed = params.bleedReject.load();
        for (int p = 0; p < kNumPads; ++p) {   // referência de cada peça: acompanha a sensibilidade e volta com a sessão salva
            const float g = params.pad[p].inputGainDb.load();
            if (padGainDb[p] > -900.0f && g != padGainDb[p] && padRefV[p] > 0.0f) { padRefV[p] *= dbToLin(g - padGainDb[p]); padRefPub[p] = padRefV[p]; params.padRef[p].store(padRefV[p]); }
            padGainDb[p] = g;
            const float pr = params.padRef[p].load();
            if (pr != padRefPub[p]) { padRefV[p] = std::max(0.0f, pr); padRefPub[p] = pr; }
        }
        const float xr = 0.06f + 0.4f * bleed;
        const bool smart = params.xtSmart.load(), learning = params.xtLearn.load() && mode == Mode::Module;
        if (!learning) capLeft = 0;
        for (int q = 0; q < kNumPads; ++q) { xtN[q] = params.xtCount[q].load(std::memory_order_relaxed);
            if (xtN[q] > 0) for (int p = 0; p < kNumPads; ++p) xtM[q][p] = params.xtMap[q][p].load(std::memory_order_relaxed); }   // batida abaixo disto × a força normal da peça, com outra peça soando mais forte, é vazamento
        eq.set(params.eqLowDb.load(), params.eqMidDb.load(), params.eqHighDb.load());
        comp.set(params.compThresholdDb.load(), params.compRatio.load(), params.compAttackMs.load(),
                 params.compReleaseMs.load(), params.compMakeupDb.load(), params.compMix.load());
        reverb.setType(params.reverbType.load());
        reverb.set(params.reverbRoom.load(), params.reverbDamp.load(), params.reverbWet.load());
        acTs.set(params.acTransAttack.load(), params.acTransSustain.load());
        kitTs.set(params.kitTransAttack.load(), params.kitTransSustain.load());
        acSat.set(params.acSatDb.load(), 1.0f);
        mSat.set(params.masterSatDb.load(), 1.0f);
        const bool limOn = params.limiterOn.load();
        limiter.set(std::min(0.0f, std::max(-6.0f, params.limiterCeilDb.load())));
        {   // alinhamento: + atrasa o microfone, − atrasa os sons do kit
            const float am = hybrid ? std::min(20.0f, std::max(-15.0f, params.alignMs.load())) : 0.0f;
            micDelaySamp = am > 0.0f ? std::min(static_cast<int>(micDelay[0].size()) - 2, static_cast<int>(am * 0.001f * static_cast<float>(fs))) : 0;
            voiceDelaySamp = am < 0.0f ? static_cast<int>(-am * 0.001f * static_cast<float>(fs)) : 0;
        }
        const float micPol = (hybrid && params.micInvert.load()) ? -1.0f : 1.0f;
        const bool aligning = hybrid && kickTrig && params.autoAlign.load();
        if (aligning && !wasAligning) { alnN = 0; alnSum = 0.0; alnPending = -1; status.alignHits.store(0); }
        wasAligning = aligning;
        const bool mEqOn = params.mEqOn.load(), mCompOn = params.mCompOn.load();
        meq.set(params.mEqLowDb.load(), params.mEqMidDb.load(), params.mEqHighDb.load());
        mcomp.set(params.mCompThresholdDb.load(), params.mCompRatio.load(), params.mCompAttackMs.load(), params.mCompReleaseMs.load(), params.mCompMakeupDb.load(), params.mCompMix.load());
        delay.set(params.delayMs.load(), params.delayFeedback.load(), params.delayMix.load());
        for (int c = 0; c < kChannels; ++c) {
            const PadParams& cp = c < kNumPads ? params.pad[c] : params.zone[c - kNumPads];
            const float lo = cp.chEqLowDb.load(), mi = cp.chEqMidDb.load(), hi = cp.chEqHighDb.load();
            chEqOn[c] = (lo != 0.0f || mi != 0.0f || hi != 0.0f);
            if (chEqOn[c] && (lo != chEqSet[c][0] || mi != chEqSet[c][1] || hi != chEqSet[c][2])) {
                chEq[c].set(lo, mi, hi); chEqSet[c][0] = lo; chEqSet[c][1] = mi; chEqSet[c][2] = hi;
            }
            chRev[c] = cp.revSend.load(); chDly[c] = cp.dlySend.load();
        }
        const float acRev = params.acRevSend.load(), acDly = params.acDlySend.load();
        anySolo = false;
        for (int p = 0; p < kNumPads; ++p) if (params.pad[p].solo.load()) anySolo = true;
        anySoloZone = false;
        for (int z = 0; z < kNumZones; ++z) if (params.zone[z].solo.load()) anySoloZone = true;
        const bool compOn = params.compOn.load();
        const float blend = params.blend.load();
        const bool aecOn = hybrid && params.antiFeedback.load();
        const float elec = params.electronicLevel.load() * (hybrid ? std::min(1.0f, 2.0f * blend) : 1.0f);
        const float master = params.master.load();
        const float acLvl = hybrid ? params.acousticLevel.load() * std::min(1.0f, 2.0f * (1.0f - blend)) : 0.0f;
        const float width = params.stereoWidth.load();

        // comandos da interface
        curSample = 0;
        if (tap) tap->numHits = 0;
        // toques da tela: se o som ainda estiver carregando, a interface toca de novo quando ele chegar
        auto replayIfMissing = [this](int snd) { if (bank.size() > 0 && !bank.get(snd).loaded()) status.wantReplay.store(snd, std::memory_order_relaxed); };
        for (int p = 0; p < kNumPads; ++p) {
            const int m = params.manualHit[p].exchange(0);
            if (m > 0) { replayIfMissing(params.pad[p].sound.load()); fire(params.pad[p], p, static_cast<float>(m) / 1000.0f, false); }
        }
        for (int z = 0; z < kNumZones; ++z) {
            const int m = params.manualZone[z].exchange(0);
            if (m > 0) { replayIfMissing(params.zone[z].sound.load()); fire(params.zone[z], z, static_cast<float>(m) / 1000.0f, false); }
        }
        const int pv = params.previewSound.exchange(-1);
        if (pv >= 0) { replayIfMissing(pv); startVoice(pv, 0.9f, 1.0f, 0.0f); }

        float inPeak[kMaxInputs] = {};
        float gr = 0.0f;
        RecTap* const tp = tap;
        for (int i = 0; i < n; ++i) {
            curSample = i;
            float x[kMaxInputs];
            for (int c = 0; c < kMaxInputs; ++c) {
                x[c] = (c < nIn && inputs[c]) ? inputs[c][i] : 0.0f;
                inPeak[c] = std::max(inPeak[c], std::fabs(x[c]));
            }
            if (params.learn.load(std::memory_order_relaxed) && !hybrid) {
                for (int c = 0; c < kMaxInputs; ++c)
                    if (std::fabs(x[c]) > 0.03f) { status.learnedInput.store(c); params.learn.store(false); break; }
            }
            if (aecOn) { x[micA] = aec[0].process(prevOut, x[micA], true); if (micB != micA) x[micB] = aec[1].process(prevOut, x[micB], true); }
            // microfone: o som acústico passa pelo tipo de mic (pré + EQ); a detecção recebe só o ganho
            float micSndA = 0.0f, micSndB = 0.0f;
            if (hybrid) {
                micSndA = micVoice[0].process(x[micA]) * micPol;
                micSndB = micB != micA ? micVoice[1].process(x[micB]) * micPol : micSndA;
                if (micDelaySamp > 0) {   // alinhamento: o microfone espera o som do kit
                    const int sz = static_cast<int>(micDelay[0].size());
                    micDelay[0][static_cast<size_t>(mdPos)] = micSndA; micDelay[1][static_cast<size_t>(mdPos)] = micSndB;
                    const int rp = (mdPos - micDelaySamp + sz) % sz;
                    micSndA = micDelay[0][static_cast<size_t>(rp)]; micSndB = micDelay[1][static_cast<size_t>(rp)];
                    mdPos = (mdPos + 1) % sz;
                }
                if (aligning) {   // guarda o grave do microfone para achar quando o bumbo chegou nele
                    alnLp += 0.02f * (std::fabs(x[micA]) - alnLp);
                    alnBuf[static_cast<size_t>(alnPos)] = alnLp; alnPos = (alnPos + 1) & 8191;
                    if (alnPending >= 0 && static_cast<long long>(clock) + i >= alnPending + static_cast<long long>(0.03 * fs)) measureAlign(static_cast<long long>(clock) + i);
                }
                const float g = micVoice[0].gainLin();
                x[micA] *= g; if (micB != micA) x[micB] *= g;
            }

            // 1) detecção
            if (hybrid) {
                // EAD: os 2 microfones viram um par estéreo; a soma é analisada pelo espectro (bumbo, caixa, chimbal, tons, prato)
                const float m = micB != micA ? 0.5f * (x[micA] + x[micB]) : x[micA];
                for (auto& h : zoneHold) if (h > 0) --h;
                if (kickTrig) { // bumbo pelo trigger físico (a força vem do pico do trigger)
                    const TriggerEvent ev = kdet.process(x[trigIn]);
                    if (pendLeft > 0 && --pendLeft == 0) {   // o microfone não deu resposta a tempo: decide pela força
                        if (!refKnown(0) || pendPeak >= std::max(0.0f, params.trigXtalk.load()) * 1.6f * trigRef[0]) acceptKick(pendVel, pendPeak, pendAt);
                        else rejectHit(0);
                    }
                    if (ev.fired) {
                        const int d = xtalkClass(0, ev.peak, micCheck);
                        if (d == 0) rejectHit(0);
                        else if (d == 2 && micCheck) {   // em dúvida: pergunta ao microfone
                            const long long now = static_cast<long long>(clock) + i;
                            if (now - lastCapAt <= static_cast<long long>(0.012 * fs)) {   // o microfone acabou de ouvir esta batida
                                if (lastCapKick) acceptKick(ev.velocity, ev.peak, now); else rejectHit(0);
                            } else {   // espera a análise do microfone (até ~16 ms)
                                if (pendLeft > 0) acceptKick(pendVel, pendPeak, pendAt);
                                pendLeft = static_cast<int>(0.016 * fs); pendVel = ev.velocity; pendPeak = ev.peak; pendAt = now;
                            }
                        }
                        else acceptKick(ev.velocity, ev.peak, static_cast<long long>(clock) + i);
                    }
                }
                for (int k = 0; k < 3; ++k) if (xin[k] >= 0) {
                    const TriggerEvent ev = xdet[k].process(x[xin[k]]);
                    if (ev.fired && xtalkClass(1 + k, ev.peak, false) == 0) rejectHit(1 + k);
                    else if (ev.fired) { updRef(1 + k, ev.peak); fire(params.zone[kExtraZone[k]], kExtraZone[k], ev.velocity); }
                }
                SpectralHit sh;
                if (sdet.process(m, sh)) {
                    {   // guarda o que o microfone ouviu por último (tinha bumbo?)
                        lastCapKick = micHeardKick(sh); lastCapAt = static_cast<long long>(clock) + i;
                    }
                    if (pendLeft > 0) {
                        const long long now = static_cast<long long>(clock) + i;
                        if (now - pendAt >= capSamplesMic - static_cast<long long>(0.006 * fs)) {   // a captura do microfone é desta batida (o som pelo ar e a vibração pelo aro chegam quase juntos)
                            if (lastCapKick) acceptKick(pendVel, pendPeak, pendAt);
                            else rejectHit(0);
                            pendLeft = 0;
                        }
                    }
                    onSpectral(sh);
                }
            } else {
                // Módulo virtual: cada pad escuta a sua entrada (com rejeição de vazamento entre os microfones)
                const bool ohOn = params.ohEnabled.load(std::memory_order_relaxed);
                for (int p = 0; p < active; ++p) {
                    if (ohOn && p >= 7) continue;   // chimbal e pratos vêm dos overheads
                    // Vazamento (crosstalk) entre os triggers:
                    //  - peça q já aprendida (APRENDER VAZAMENTO): o que chega dela neste trigger é conhecido; só rejeita o que cabe nessa medida
                    //  - peça q não aprendida: regra geral do controle CROSSTALK
                    float others = 0.0f, rej = 0.0f;
                    if (bleed > 0.0f && !learning) for (int q = 0; q < active; ++q) {
                        if (q == p || chan[q] == chan[p]) continue;
                        const float lv = det[q].recentLevel();
                        if (smart && xtN[q] > 0) rej += lv * xtM[q][p] * 1.4f;   // várias peças juntas: os vazamentos se somam
                        else others = std::max(others, lv);
                    }
                    const float ref = padRefV[p];
                    if (others > 0.0f) {
                        float r2 = others * bleed * 0.5f;
                        if (smart && ref > 0.0f) r2 = std::max(std::min(r2, 0.6f * ref), others > 0.3f * xr * ref ? xr * ref : 0.0f);
                        rej = std::max(rej, r2);
                    }
                    if (smart && ref > 0.0f) rej = std::min(rej, 0.5f * ref);   // batida com a força normal da peça nunca é cortada
                    const TriggerEvent ev = det[p].process(x[chan[p]], rej);
                    if (ev.fired) {
                        if (learning && capLeft == 0) {   // começa a medir: 25 ms com o maior nível de cada trigger
                            capLeft = static_cast<int>(0.025 * fs);
                            for (int q = 0; q < kNumPads; ++q) capMax[q] = q < active ? det[q].recentLevel() : 0.0f;
                        }
                        padRefV[p] = ref <= 0.0f ? ev.peak : (ev.peak > ref ? ref * 0.3f + ev.peak * 0.7f : ref * 0.95f + ev.peak * 0.05f);
                        padRefPub[p] = padRefV[p]; params.padRef[p].store(padRefV[p], std::memory_order_relaxed);
                        fire(params.pad[p], p, ev.velocity);
                    }
                }
                if (capLeft > 0) {
                    for (int q = 0; q < active; ++q) capMax[q] = std::max(capMax[q], det[q].lastLevel());
                    if (--capLeft == 0) learnXtalk(active, chan);
                }
            }

            // 2) sons eletrônicos
            float eL = 0.0f, eR = 0.0f, rvL = 0.0f, rvR = 0.0f, dyL = 0.0f, dyR = 0.0f;
            float bus[kMaxOutputs] = {};
            float cL[kChannels] = {}, cR[kChannels] = {};
            renderVoices(cL, cR, bus);
            float gL[kRecTracks] = {}, gR[kRecTracks] = {};
            for (int c = 0; c < kChannels; ++c) {
                if (cL[c] == 0.0f && cR[c] == 0.0f && !chEqOn[c]) continue;
                float l = cL[c] * elec, r = cR[c] * elec;
                if (chEqOn[c]) chEq[c].process(l, r);
                eL += l; eR += r;
                if (tp && !hybrid && c < kNumPads) { const int gi = c == 0 ? 1 : (c == 1 ? 2 : (c <= 6 ? 3 : 4)); gL[gi] += l; gR[gi] += r; }
                rvL += l * chRev[c]; rvR += r * chRev[c];
                dyL += l * chDly[c]; dyR += r * chDly[c];
            }

            if (kitTs.active()) kitTs.process(eL, eR);

            // 3) microfones acústicos (só na aba EAD): Mic 1 = esquerda, Mic 2 = direita
            float aL = 0.0f, aR = 0.0f;
            if (hybrid) {
                if (vStereo) {
                    vstereo.process(micSndA * acLvl, width, aL, aR);   // 1 microfone -> estéreo virtual
                } else {
                    const float l = micSndA * acLvl;
                    const float r = micSndB * acLvl;
                    const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
                    aL = mid + side; aR = mid - side;
                }
                eq.process(aL, aR);
                if (acTs.active()) acTs.process(aL, aR);
                if (compOn) { comp.process(aL, aR); gr = comp.gainReductionDb(); }
                if (acSat.active()) acSat.process(aL, aR);
            }
            else if (ohModule) { // módulo com overheads: som real do chimbal e pratos (par estéreo)
                aL = x[ohL] * ohLvl; aR = x[ohR] * ohLvl;
            }

            float L = aL + eL, R = aR + eR;
            const float dryL = L, dryR = R;
            rvL += aL * acRev; rvR += aR * acRev;
            dyL += aL * acDly; dyR += aR * acDly;

            // 4) reverb e eco por envio (cada peça manda a quantidade dela)
            float wL, wR, xL, xR;
            reverb.process(rvL, rvR, wL, wR);
            delay.processSend(dyL, dyR, xL, xR);
            L += wL + xL; R += wR + xR;
            if (mEqOn) meq.process(L, R);
            if (mCompOn) mcomp.process(L, R);
            if (mSat.active()) mSat.process(L, R);
            // saídas independentes (sem reverb): 1 -> L, 2 -> R, 3..8 -> canais extras
            L = L * master + softLimit(bus[0] * elec * master);
            R = R * master + softLimit(bus[1] * elec * master);
            if (limOn) {   // limitador com antecipação: segura os picos sem distorcer
                limiter.process(L, R);
                L = std::min(1.0f, std::max(-1.0f, L)); R = std::min(1.0f, std::max(-1.0f, R));
            } else { L = softLimit(L); R = softLimit(R); }
            if (extra) for (int k = 2; k < kMaxOutputs; ++k) if (extra[k - 2]) extra[k - 2][i] = softLimit(bus[k] * elec * master);
            if (bypassOn) { // Bypass: só o microfone cru, no centro (ou o par estéreo real), com o volume geral
                const float l = x[micA], r = x[micB];
                L = softLimit(l * master); R = softLimit(r * master);
            }
            outL[i] = L; outR[i] = R;
            if (tp) {
                float mL = L, mR = R;
                if (tp->dryMix && !bypassOn) {
                    mL = softLimit(softLimit(dryL * master) + softLimit(bus[0] * elec * master));
                    mR = softLimit(softLimit(dryR * master) + softLimit(bus[1] * elec * master));
                }
                auto put = [&](int t, float l, float r) { if (tp->L[t]) tp->L[t][i] = l; if (tp->R[t]) tp->R[t][i] = r; };
                put(0, mL, mR);
                if (hybrid) {
                    const float ra = (micA < nIn && inputs[micA]) ? inputs[micA][i] : 0.0f;
                    const float rb = (micB < nIn && inputs[micB]) ? inputs[micB][i] : ra;
                    const float rt = (trigIn >= 0 && trigIn < nIn && inputs[trigIn]) ? inputs[trigIn][i] : 0.0f;
                    put(1, ra, rb); put(2, eL, eR); put(3, rt, rt); put(4, 0.0f, 0.0f);
                } else {
                    if (ohModule) { gL[4] += aL; gR[4] += aR; }
                    for (int t = 1; t < kRecTracks; ++t) put(t, gL[t], gR[t]);
                }
            }
            prevOut = 0.5f * (L + R);
            outMeter = std::max(outMeter * 0.9995f, std::max(std::fabs(L), std::fabs(R)));
        }

        for (int c = 0; c < kMaxInputs; ++c) {
            status.inputLevel[c].store(inPeak[c], std::memory_order_relaxed);
            if (inPeak[c] > status.inputHold[c].load(std::memory_order_relaxed)) status.inputHold[c].store(inPeak[c], std::memory_order_relaxed);
        }
        status.outputLevel.store(outMeter, std::memory_order_relaxed);
        status.gainReductionDb.store(gr, std::memory_order_relaxed);
        status.limiterDb.store(limiter.reductionDb(), std::memory_order_relaxed);
        clock += static_cast<unsigned long long>(n);
    }

private:
    static TriggerDetector::Settings settingsOf(const PadParams& pp) {
        TriggerDetector::Settings s;
        s.inputGainDb = pp.inputGainDb.load(); s.thresholdDb = pp.thresholdDb.load();
        s.retriggerMs = pp.retriggerMs.load(); s.scanMs = pp.holdMs.load(); s.hpHz = pp.hpHz.load(); s.lpHz = pp.lpHz.load();
        s.dynamics = pp.dynamics.load();
        return s;
    }

    struct Voice {
        const float* dL = nullptr; const float* dR = nullptr; size_t len = 0;
        double pos = 0.0, inc = 1.0;
        float gainL = 0.0f, gainR = 0.0f;
        int choke = 0, route = 0, owner = 0;
        float fade = 1.0f, fadeStep = 0.0f; // fadeStep>0: em fade-out
        unsigned long long age = 0;
        int wait = 0;                       // alinhamento: espera antes de começar
        bool active = false;
    };

    // Crosstalk: cada trigger guarda a força típica das batidas dele; um pico bem mais fraco que isso
    // é a vibração de outra peça chegando pelo aro/estante (caixa batendo no trigger do bumbo, por exemplo).
    // 0 = vibração de outra peça (ignora), 1 = batida certa, 2 = em dúvida (confere no microfone).
    // A referência vale enquanto o trigger estiver recebendo batidas ou vazamentos; depois de ~12 s parado ela é reaprendida.
    bool refKnown(int t) const { return trigRef[t] > 0.0f && trigIdle[t] < trigStale; }
    int xtalkClass(int t, float peak, bool mic) const {
        const float xt = std::min(0.8f, std::max(0.0f, params.trigXtalk.load(std::memory_order_relaxed)));
        const float ref = trigRef[t];
        if (xt <= 0.0f || ref <= 0.0f) return 1;                     // ainda não conhece a força deste trigger: aprende com as primeiras batidas
        if (t == 0 && params.calibZone.load(std::memory_order_relaxed) == 0) return 1;   // CALIBRAR o bumbo: toda batida vale
        const float sure = std::min(0.9f, xt * 2.4f) * ref;
        if (!mic) return peak < xt * ref ? 0 : 1;
        if (trigIdle[t] >= trigStale) return peak >= sure ? 1 : 2;   // voltou depois de um tempo parado: fraca, o microfone decide
        if (peak < 0.5f * xt * ref) return 0;                        // muito fraco: vibração de outra peça
        return peak < sure ? 2 : 1;
    }
    void updRef(int t, float peak) {
        float& ref = trigRef[t];
        const bool cal = t == 0 && params.calibZone.load(std::memory_order_relaxed) == 0;
        ref = ref <= 0.0f ? peak : (peak > ref ? ref * 0.3f + peak * 0.7f : (cal ? ref * 0.5f + peak * 0.5f : ref * 0.85f + peak * 0.15f));
        trigIdle[t] = 0;
        if (t == 0) { refPub = ref; params.kickRef.store(ref, std::memory_order_relaxed); }
    }
    void rejectHit(int t) { trigIdle[t] = 0; status.xtalkRejected.fetch_add(1); }
    // O microfone ouviu bumbo nesta batida? O grave do bumbo tem de ser pelo menos tão forte quanto a caixa e os tons
    // (são eles que fazem o casco do bumbo vibrar); chimbal e pratos não entram na conta.
    static bool micHeardKick(const SpectralHit& sh) {
        float drums = 0.0f, kick = 0.0f;
        for (int j = 0; j < sh.count; ++j) {
            if (sh.zone[j] == 0) kick = sh.level[j];
            else if (sh.zone[j] != 2 && sh.zone[j] != 5) drums = std::max(drums, sh.level[j]);
        }
        return kick > 0.0f && kick >= 0.7f * drums;
    }
    void acceptKick(float vel, float peak, long long at) {
        updRef(0, peak);
        if (params.autoAlign.load() && alnPending < 0) alnPending = at;
        if (params.learn.load() && params.calibZone.load() < 0) { status.learnedZone.store(0); params.learn.store(false); }
        fire(params.zone[0], 0, vel);
    }

    // APRENDER VAZAMENTO: terminou a medida de uma batida. A peça tocada é a de maior nível; se outra ficou perto
    // (duas peças juntas), a batida não serve. Guarda, para cada outro trigger, a maior fração que já chegou nele.
    void learnXtalk(int active, const int* chan) {
        int q = -1; float mx = 0.0f;
        for (int k = 0; k < active; ++k) if (capMax[k] > mx) { mx = capMax[k]; q = k; }
        if (q < 0 || mx <= 0.0f) return;
        for (int k = 0; k < active; ++k) if (chan[k] != chan[q] && capMax[k] > 0.6f * mx) return;
        const int n = params.xtCount[q].load();
        for (int k = 0; k < active; ++k) {
            if (chan[k] == chan[q]) { params.xtMap[q][k].store(0.0f); continue; }
            const float r = std::min(0.6f, capMax[k] / mx);
            params.xtMap[q][k].store(n > 0 ? std::max(params.xtMap[q][k].load(), r) : r);
        }
        padRefV[q] = n > 0 && padRefV[q] > 0.0f ? padRefV[q] * 0.5f + mx * 0.5f : mx;   // a força normal da peça, medida com ela sozinha
        padRefPub[q] = padRefV[q]; params.padRef[q].store(padRefV[q]);
        params.xtCount[q].store(std::min(n + 1, 99));
        status.xtLearnHits.fetch_add(1);
    }

    void onSpectral(const SpectralHit& sh) {
        if (params.learn.load() && params.calibZone.load() < 0 && micDetect) {
            int best = -1; float bl = 0.0f;
            for (int j = 0; j < sh.count; ++j) if (!(kickTrig && sh.zone[j] == 0) && sh.level[j] > bl) { bl = sh.level[j]; best = sh.zone[j]; }
            if (best >= 0) { status.learnedZone.store(best); params.learn.store(false); }
        }
        const int cal = params.calibZone.load();
        if (cal != calSeen) { calSeen = cal; calN = 0; for (auto& v : calSum) v = 0.0f; status.calibCount.store(0); }
        if (cal >= 0 && cal < kNumZones) {
            float nrm = 0.0f; for (int b = 0; b < kBands; ++b) nrm += sh.observed[b] * sh.observed[b];
            nrm = std::sqrt(nrm);
            if (nrm < 1e-5f) return;
            for (int b = 0; b < kBands; ++b) calSum[b] += sh.observed[b] / nrm;
            ++calN; status.calibCount.store(calN);
            fire(params.zone[cal], cal, 0.8f);
            if (calN >= 8) {
                for (int b = 0; b < kBands; ++b) params.profile[cal][b].store(calSum[b] / static_cast<float>(calN));
                params.calibZone.store(-1); status.calibDone.store(cal); calSeen = -1; calN = 0;
            }
            return;
        }
        if (!micDetect) return;                 // modo trigger: o microfone só serve para o som
        for (int j = 0; j < sh.count; ++j) {
            const int z = sh.zone[j];
            if (kickTrig && z == 0) continue;   // o bumbo vem do trigger, nunca do microfone
            if (extraZone[z]) continue;         // esta peça tem trigger próprio
            PadParams& zp = params.zone[z];
            if (zoneHold[z] > 0) continue;
            const float lvl = sh.level[j] * dbToLin(zp.inputGainDb.load());
            const float thrDb = zp.thresholdDb.load();
            if (linToDb(lvl) < thrDb) continue;
            const float range = std::max(6.0f, -thrDb);
            float v = std::min(1.0f, std::max(0.0f, (linToDb(lvl) - thrDb) / range));
            v = std::pow(v, std::max(0.2f, zp.dynamics.load()));
            zoneHold[z] = std::max(1, static_cast<int>(zp.retriggerMs.load() * 0.001 * fs));
            fire(zp, z, std::max(0.04f, v));
        }
    }

    void fire(PadParams& pp, int statusIdx, float velocity, bool announce = true) {
        const bool isZone = (&pp >= &params.zone[0] && &pp < &params.zone[0] + kNumZones);
        status.lastVelocity[statusIdx].store(velocity, std::memory_order_relaxed);
        status.hitCount[statusIdx].fetch_add(1u, std::memory_order_relaxed);
        if (announce) status.pushHit(statusIdx, isZone, velocity);
        if (announce && tap && tap->numHits < RecTap::kMaxHits) tap->hits[tap->numHits++] = {statusIdx, isZone, velocity, curSample};
        if (pp.mute.load() || (isZone ? (anySoloZone && !pp.solo.load()) : (anySolo && !pp.solo.load()))) return;
        const float sens = pp.velocitySens.load();
        const float vel = 1.0f - sens + sens * velocity; // sens=0 -> sempre 1.0
        const float pitch = std::pow(2.0f, pp.pitchSemis.load() / 12.0f);
        startVoice(pp.sound.load(), pp.level.load(), pitch, pp.pan.load(), std::min(kMaxOutputs, std::max(0, pp.outRoute.load())),
                   isZone ? kNumPads + statusIdx : statusIdx, vel);
    }

    void startVoice(int soundIdx, float gain, float pitch, float pan, int route = 0, int owner = 0, float vel = 1.0f) {
        if (bank.size() == 0) return;
        const Sound& s = bank.get(soundIdx);
        // som gravado: a força escolhe a camada (a própria gravação já é mais fraca/forte) e as variações se alternam
        const auto lay = s.getLayers();
        if (s.lazy && !lay) { status.wantSound.store(soundIdx, std::memory_order_relaxed); return; }   // ainda carregando
        const float* dL = s.lazy ? nullptr : s.data.data(); const float* dR = nullptr; size_t len = s.lazy ? 0 : s.data.size();
        if (lay && !lay->empty()) {
            const int nl = static_cast<int>(lay->size());
            const float v = std::min(1.0f, std::max(0.0f, vel));
            const int li = std::min(nl - 1, static_cast<int>(v * static_cast<float>(nl)));
            const auto& takes = (*lay)[static_cast<size_t>(li)];
            const size_t si = static_cast<size_t>(std::min(std::max(soundIdx, 0), SoundBank::kMaxSounds - 1));
            const Take& t = takes[(rrCounter[si]++) % takes.size()];
            dL = t.L.data(); dR = t.R.empty() ? nullptr : t.R.data(); len = t.L.size();
            // suaviza o salto entre camadas: dentro da camada, varia um pouco o volume
            if (nl < 3) gain *= vel; // poucas camadas: a força ainda controla o volume
            else {
                const float within = v * static_cast<float>(nl) - static_cast<float>(li);
                gain *= 0.82f + 0.18f * std::min(1.0f, within);
            }
        } else {
            gain *= vel;
        }
        if (len < 2) return;
        if (s.chokeGroup > 0) // chimbal: novo golpe corta o anterior
            for (auto& v : voices) if (v.active && v.choke == s.chokeGroup && v.fadeStep == 0.0f) v.fadeStep = static_cast<float>(1.0 / (fs * 0.006));
        Voice* slot = nullptr;
        for (auto& v : voices) if (!v.active) { slot = &v; break; }
        if (!slot) { slot = &voices[0]; for (auto& v : voices) if (v.age < slot->age) slot = &v; } // rouba a mais antiga
        const float p = std::min(1.0f, std::max(-1.0f, pan));
        const float ang = (p + 1.0f) * 0.25f * static_cast<float>(kPi);
        slot->dL = dL; slot->dR = dR; slot->len = len; slot->pos = 0.0; slot->inc = pitch * (lay ? s.rate : 1.0);
        slot->gainL = gain * std::cos(ang) * 1.414f; slot->gainR = gain * std::sin(ang) * 1.414f;
        slot->route = route; slot->owner = std::min(kChannels - 1, std::max(0, owner));
        if (route > 0) { slot->gainL = slot->gainR = gain; }
        slot->choke = s.chokeGroup; slot->fade = 1.0f; slot->fadeStep = 0.0f; slot->age = ++voiceCounter; slot->active = true;
        slot->wait = owner >= kNumPads ? voiceDelaySamp : 0;   // alinhamento (Modo HX)
    }

    inline void renderVoices(float* L, float* R, float* bus) {
        for (auto& v : voices) {
            if (!v.active) continue;
            if (v.wait > 0) { --v.wait; continue; }
            const size_t i0 = static_cast<size_t>(v.pos);
            if (i0 + 1 >= v.len) { v.active = false; continue; }
            const float fr = static_cast<float>(v.pos - static_cast<double>(i0));
            const float sl = (v.dL[i0] * (1.0f - fr) + v.dL[i0 + 1] * fr) * v.fade;
            const float sr = v.dR ? (v.dR[i0] * (1.0f - fr) + v.dR[i0 + 1] * fr) * v.fade : sl;
            if (v.route > 0) bus[v.route - 1] += 0.5f * (sl + sr) * v.gainL;
            else { L[v.owner] += sl * v.gainL; R[v.owner] += sr * v.gainR; }
            v.pos += v.inc;
            if (v.fadeStep > 0.0f) { v.fade -= v.fadeStep; if (v.fade <= 0.0f) v.active = false; }
        }
    }

    double fs = 48000.0;
    SoundBank bank;
    unsigned rrCounter[SoundBank::kMaxSounds] = {};
    TriggerDetector det[kNumPads];
    SpectralDetector sdet;
    TriggerDetector kdet;
    float trigRef[4] = {};
    long long trigIdle[4] = {}, trigStale = 576000;
    float refPub = 0.0f, refGainDb = -1000.0f;
    float xtM[kNumPads][kNumPads] = {}, capMax[kNumPads] = {};
    int xtN[kNumPads] = {}, capLeft = 0;
    float padRefV[kNumPads] = {}, padRefPub[kNumPads] = {}, padGainDb[kNumPads] = {-1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f,
                                                                                  -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f, -1000.0f};
    long long lastCapAt = -1000000; bool lastCapKick = false;
    int pendLeft = 0; float pendVel = 0.0f, pendPeak = 0.0f; long long pendAt = 0; bool micCheck = true;
    long long capSamplesMic = 384;          // duração da captura do reconhecedor do microfone (8 ms)                  // força típica de cada trigger (bumbo + 3 extras), para o crosstalk                   // trigger do bumbo no modo EAD com trigger
    MicVoicing micVoice[2];                 // tipo de microfone (condensador / dinâmico com pré)
    VirtualStereo vstereo;                  // estéreo virtual para 1 microfone
    bool kickTrig = false, micDetect = true;
    TriggerDetector xdet[3]; int xin[3] = {-1, -1, -1}; bool extraZone[kNumZones] = {};
    static constexpr int kExtraZone[3] = {1, 3, 4};   // caixa, tom 1, tom 2
    EchoCanceller aec[2];
    float prevOut = 0.0f;
    int zoneHold[kNumZones] = {};
    int calSeen = -1, calN = 0;
    float calSum[kBands] = {};
    int curSample = 0;
    // mixagem profissional
    TransientShaper acTs, kitTs; Saturator acSat, mSat; Limiter limiter;
    std::vector<float> micDelay[2]; int mdPos = 0, micDelaySamp = 0, voiceDelaySamp = 0;
    std::vector<float> alnBuf; int alnPos = 0; float alnLp = 0.0f; long long alnPending = -1; int alnN = 0; double alnSum = 0.0; bool wasAligning = false;
    unsigned long long clock = 0;
    void measureAlign(long long now) {
        // janela: de 20 ms antes até 30 ms depois do disparo do trigger
        const long long fire = alnPending; alnPending = -1;
        const int pre = static_cast<int>(0.02 * fs), post = static_cast<int>(0.03 * fs);
        const long long back = now - (fire - pre);           // quantas amostras atrás está o início da janela
        if (back <= 0 || back + 1 >= 8192) return;
        float pk = 0.0f;
        for (long long k = 0; k <= pre + post; ++k) pk = std::max(pk, alnBuf[static_cast<size_t>((alnPos - back + k) & 8191)]);
        if (pk < 0.003f) return;   // microfone sem sinal do bumbo
        long long onset = -1;
        for (long long k = 0; k <= pre + post; ++k) if (alnBuf[static_cast<size_t>((alnPos - back + k) & 8191)] >= 0.3f * pk) { onset = k; break; }
        if (onset < 0) return;
        const double diff = static_cast<double>(pre - onset);   // >0: o microfone ouviu antes do disparo
        alnSum += diff; ++alnN; status.alignHits.store(alnN);
        if (alnN >= 6) {
            const float ms = static_cast<float>(alnSum / alnN * 1000.0 / fs);
            params.alignMs.store(std::min(15.0f, std::max(-15.0f, ms)));
            status.alignResultMs.store(ms);
            status.alignDone.fetch_add(1u);
            params.autoAlign.store(false);
        }
    }
    Eq3 eq; Compressor comp; Reverb reverb;
    Eq3 chEq[kChannels];
    bool chEqOn[kChannels] = {};
    float chEqSet[kChannels][3] = {};
    float chRev[kChannels] = {}, chDly[kChannels] = {};
    Eq3 meq;
    Compressor mcomp;
    Delay delay;
    bool anySolo = false, anySoloZone = false;
    std::array<Voice, 32> voices{};
    unsigned long long voiceCounter = 0;
    float outMeter = 0.0f;
};

} // namespace nexus
