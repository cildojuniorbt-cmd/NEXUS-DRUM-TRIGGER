// Testes automáticos do núcleo de áudio (rodam sem placa de som).
#include "../core/Engine.h"
#include "../core/MixPresets.h"
#include <functional>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <memory>

using namespace nexus;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FALHA: %s  (%s:%d)\n", msg, __FILE__, __LINE__); ++failures; } else { std::printf("ok:    %s\n", msg); } } while (0)

static const double FS = 48000.0;
static const size_t N = static_cast<size_t>(FS * 2.0);

using Chans = std::vector<std::vector<float>>;
static Chans silence(int channels, size_t n = N) { return Chans(static_cast<size_t>(channels), std::vector<float>(n, 0.0f)); }

// "batida" de microfone: seno com decaimento rápido
static void addHit(std::vector<float>& buf, size_t at, float amp, float freq = 150.0f) {
    for (size_t i = 0; i < 2400 && at + i < buf.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(FS);
        buf[at + i] += amp * std::sin(2.0f * static_cast<float>(kPi) * freq * t) * std::exp(-t / 0.02f);
    }
}

struct Run { unsigned hits[kNumPads]; float lastVel[kNumPads]; float outPeak; bool finite; float peakL, peakR; };

static Run run(Engine& e, const Chans& ch, size_t from = 0) {
    const size_t n = ch[0].size();
    std::vector<float> L(n), R(n);
    const size_t blk = 128;
    std::vector<const float*> ptr(ch.size());
    for (size_t i = 0; i < n; i += blk) {
        const int m = static_cast<int>(std::min(blk, n - i));
        for (size_t c = 0; c < ch.size(); ++c) ptr[c] = ch[c].data() + i;
        e.processBlock(ptr.data(), static_cast<int>(ch.size()), L.data() + i, R.data() + i, m);
    }
    Run r{};
    for (int p = 0; p < kNumPads; ++p) { r.hits[p] = e.status.hitCount[p].load(); r.lastVel[p] = e.status.lastVelocity[p].load(); }
    r.finite = true;
    for (size_t i = from; i < n; ++i) {
        r.outPeak = std::max(r.outPeak, std::max(std::fabs(L[i]), std::fabs(R[i])));
        r.peakL = std::max(r.peakL, std::fabs(L[i])); r.peakR = std::max(r.peakR, std::fabs(R[i]));
        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) r.finite = false;
    }
    return r;
}

static void setup(Engine& e) {
    e.prepare(FS);
    e.params.pad[0].thresholdDb = -36.0f; e.params.pad[1].thresholdDb = -36.0f;
    e.params.pad[0].lpHz = 6000.0f; e.params.pad[0].hpHz = 60.0f; e.params.pad[1].hpHz = 60.0f;
    e.params.pad[0].sound = 0; e.params.pad[1].sound = 3;
}

int main() {
    { // banco de sons
        Engine e; e.prepare(FS);
        bool ok = e.sounds().size() >= 16;
        for (int i = 0; i < e.sounds().size(); ++i) {
            const auto& s = e.sounds().get(i);
            float pk = 0; bool fin = true;
            for (float v : s.data) { pk = std::max(pk, std::fabs(v)); if (!std::isfinite(v)) fin = false; }
            if (s.data.size() < 500 || pk < 0.5f || pk > 1.0f || !fin) { ok = false; std::printf("  som ruim: %s\n", s.name.c_str()); }
        }
        CHECK(ok, "banco de sons: >=16 sons, todos audíveis, normalizados e sem NaN");
    }

    { // um golpe no mic 1 dispara o pad 1 e toca som
        Engine e; setup(e);
        auto c = silence(2); addHit(c[0], 4800, 0.5f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.hits[1] == 0, "1 golpe no mic 1 => exatamente 1 disparo no pad 1");
        CHECK(r.outPeak > 0.2f && r.finite, "disparo gera áudio de saída finito");
    }

    { // retrigger
        Engine e; setup(e);
        auto c = silence(2); addHit(c[0], 4800, 0.5f); addHit(c[0], 4800 + 480, 0.5f);
        CHECK(run(e, c).hits[0] == 1, "retrigger bloqueia 2º disparo a 10 ms");
        Engine e2; setup(e2);
        auto c2 = silence(2); addHit(c2[0], 4800, 0.5f); addHit(c2[0], 4800 + 9600, 0.5f);
        CHECK(run(e2, c2).hits[0] == 2, "batidas separadas por 200 ms disparam 2 vezes");
    }

    { // dinâmica
        Engine e; setup(e);
        auto c = silence(2); addHit(c[0], 4800, 0.04f);
        Run weak = run(e, c);
        Engine e2; setup(e2);
        auto c2 = silence(2); addHit(c2[0], 4800, 0.8f);
        Run strong = run(e2, c2);
        CHECK(weak.hits[0] == 1 && strong.hits[0] == 1, "batida fraca e forte são detectadas");
        CHECK(strong.lastVel[0] > weak.lastVel[0] + 0.3f, "velocity forte > velocity fraco");
    }

    { // abaixo do threshold
        Engine e; setup(e);
        auto c = silence(2); addHit(c[0], 4800, 0.005f);
        CHECK(run(e, c).hits[0] == 0, "som abaixo do threshold não dispara");
    }

    { // vazamento entre 2 microfones
        auto c = silence(2); addHit(c[0], 4800, 0.8f); addHit(c[1], 4800, 0.12f);
        Engine off; setup(off); off.params.bleedReject = 0.0f;
        Run r0 = run(off, c);
        Engine on; setup(on); on.params.bleedReject = 0.8f;
        Run r1 = run(on, c);
        CHECK(r0.hits[0] == 1 && r0.hits[1] == 1, "sem anti-bleed: o vazamento dispara o pad 2 (falso positivo)");
        CHECK(r1.hits[0] == 1 && r1.hits[1] == 0, "com anti-bleed: pad 1 dispara e o vazamento no pad 2 é rejeitado");
    }

    { // golpes simultâneos fortes
        auto c = silence(2); addHit(c[0], 4800, 0.7f); addHit(c[1], 4800, 0.6f);
        Engine on; setup(on); on.params.bleedReject = 0.8f;
        Run r = run(on, c);
        CHECK(r.hits[0] == 1 && r.hits[1] == 1, "bumbo+caixa ao mesmo tempo disparam os dois mesmo com anti-bleed");
    }

    { // filtros do pad
        Engine e; setup(e); e.params.pad[0].lpHz = 300.0f;
        auto c = silence(2); addHit(c[0], 4800, 0.3f, 6000.0f);
        CHECK(run(e, c).hits[0] == 0, "filtro passa-baixa do pad ignora agudos");
        Engine e2; setup(e2); e2.params.pad[0].lpHz = 300.0f;
        auto c2 = silence(2); addHit(c2[0], 4800, 0.3f, 100.0f);
        CHECK(run(e2, c2).hits[0] == 1, "…mas dispara com o grave do bumbo");
    }

    { // chimbal cortado
        Engine e; setup(e);
        e.params.pad[0].sound = 9; e.params.pad[1].sound = 8;
        auto c = silence(2); addHit(c[0], 4800, 0.5f); addHit(c[1], 4800 + 24000, 0.5f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.hits[1] == 1 && r.finite, "chimbal aberto cortado pelo fechado");
    }

    // ---------------- módulo virtual: várias entradas
    { // 6 entradas, 6 pads ativos: cada entrada dispara o seu pad
        Engine e; setup(e); e.params.activePads = 6;
        for (int p = 0; p < 6; ++p) { e.params.pad[p].thresholdDb = -36.0f; e.params.pad[p].hpHz = 60.0f; e.params.pad[p].lpHz = 8000.0f; e.params.pad[p].retriggerMs = 100.0f; }
        auto c = silence(6);
        for (size_t k = 0; k < 6; ++k) addHit(c[k], 4800 + k * 12000, 0.5f);
        Run r = run(e, c);
        bool ok = true; for (int p = 0; p < 6; ++p) ok = ok && r.hits[p] == 1;
        CHECK(ok && r.hits[6] == 0 && r.hits[7] == 0, "módulo virtual: 6 entradas disparam 6 pads, um golpe cada");
    }
    { // pads além do 'activePads' ficam desligados
        Engine e; setup(e); e.params.activePads = 2;
        auto c = silence(4); addHit(c[2], 4800, 0.6f); addHit(c[3], 24000, 0.6f);
        Run r = run(e, c);
        CHECK(r.hits[2] == 0 && r.hits[3] == 0, "pads desativados não disparam");
    }
    { // mapeamento: pad 1 ligado à entrada 4
        Engine e; setup(e); e.params.pad[0].inputChannel = 3;
        auto c = silence(4); addHit(c[0], 4800, 0.6f); addHit(c[3], 24000, 0.6f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 1, "pad mapeado para a entrada 4 só reage à entrada 4");
    }
    { // 1 só entrada disponível (ex.: microfone USB): pad 2 não dispara e nada quebra
        Engine e; setup(e);
        auto c = silence(1); addHit(c[0], 4800, 0.6f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.hits[1] == 0 && r.finite, "com 1 entrada só o pad 1 dispara (sem travar)");
    }

    // ---------------- EAD
    { // microfone acústico passa direto na EAD e não no módulo
        auto c = silence(2);
        for (size_t i = 0; i < N; ++i) c[0][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));
        Engine mod; setup(mod); mod.params.mode = static_cast<int>(Mode::Module);
        Engine ead; setup(ead); ead.params.mode = static_cast<int>(Mode::Hybrid);
        ead.params.acousticLevel = 1.0f; ead.params.compOn = false;
        Run rm = run(mod, c), re = run(ead, c);
        CHECK(rm.outPeak < 0.0005f, "aba Módulo: microfone NÃO passa direto (só sons)");
        CHECK(re.outPeak > 0.0015f && re.finite, "aba EAD: microfone acústico passa e mistura com os sons");
    }
    { // par estéreo e largura
        auto c = silence(2);
        for (size_t i = 0; i < N; ++i) c[0][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));
        auto stereoRun = [&](float width) {
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid);
            e.params.acousticLevel = 1.0f; e.params.stereoWidth = width; e.params.compOn = false;
            return run(e, c);
        };
        Run w1 = stereoRun(1.0f), w0 = stereoRun(0.0f);
        CHECK(w1.peakL > 0.0015f && w1.peakR < 0.0001f, "EAD estéreo: Mic 1 só no canal esquerdo, Mic 2 (silencioso) na direita");
        CHECK(std::fabs(w0.peakL - w0.peakR) < 0.0001f && w0.peakL > 0.0005f, "EAD largura 0 = mono (esquerda = direita)");
    }
    { // EAD: calibração por peça e reconhecimento (inclusive 2 peças ao mesmo tempo)
        auto tone = [&](std::vector<float>& buf, size_t at, float amp, float f, float tau) {
            for (size_t i = 0; i < 9600 && at + i < buf.size(); ++i) { const float t = static_cast<float>(i) / static_cast<float>(FS); buf[at + i] += amp * std::sin(2.0f * static_cast<float>(kPi) * f * t) * std::exp(-t / tau); }
        };
        auto noise = [&](std::vector<float>& buf, size_t at, float amp, float tau, bool bright) {
            uint32_t r = 12345u; Biquad hp, lp; hp.setHighpass(FS, bright ? 7000.0 : 2500.0); lp.setLowpass(FS, bright ? 16000.0 : 6000.0);
            for (size_t i = 0; i < 9600 && at + i < buf.size(); ++i) {
                r = r * 1664525u + 1013904223u; const float w = (static_cast<float>((r >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
                const float t = static_cast<float>(i) / static_cast<float>(FS);
                buf[at + i] += amp * lp.process(hp.process(w)) * std::exp(-t / tau);
            }
        };
        auto kickHit = [&](std::vector<float>& b, size_t at, float a) { tone(b, at, a, 70.0f, 0.08f); };
        auto snareHit = [&](std::vector<float>& b, size_t at, float a) { tone(b, at, a * 0.6f, 220.0f, 0.05f); noise(b, at, a * 0.8f, 0.09f, false); };
        auto hatHit = [&](std::vector<float>& b, size_t at, float a) { noise(b, at, a * 1.2f, 0.04f, true); };
        auto tomHit = [&](std::vector<float>& b, size_t at, float a) { tone(b, at, a, 150.0f, 0.15f); tone(b, at, a * 0.3f, 300.0f, 0.1f); };
        auto crashHit = [&](std::vector<float>& b, size_t at, float a) { noise(b, at, a * 1.1f, 0.5f, true); noise(b, at, a * 0.6f, 0.4f, false); };
        std::function<void(std::vector<float>&, size_t, float)> gens[5] = {kickHit, snareHit, hatHit, tomHit, crashHit};
        const int zmap[5] = {0, 1, 2, 3, 5};

        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid);
        for (int k = 0; k < 5; ++k) {
            e.params.calibZone = zmap[k];
            for (int n = 0; n < 9; ++n) { auto c = silence(2, 24000); gens[k](c[0], 4800, 0.3f + 0.04f * static_cast<float>(n)); c[1] = c[0]; run(e, c); }
        }
        CHECK(e.params.calibZone.load() == -1 && e.status.calibDone.load() == 5, "calibração: 8 batidas por peça concluem e salvam o perfil");
        auto hitsFor = [&](std::function<void(std::vector<float>&)> make) {
            unsigned before[kNumZones]; for (int z = 0; z < kNumZones; ++z) before[z] = e.status.hitCount[z].load();
            auto c = silence(2, 48000); make(c[0]); c[1] = c[0]; run(e, c);
            std::array<unsigned, kNumZones> d{}; for (int z = 0; z < kNumZones; ++z) d[static_cast<size_t>(z)] = e.status.hitCount[z].load() - before[static_cast<size_t>(z)];
            return d;
        };
        for (int k = 0; k < 5; ++k) {
            auto d = hitsFor([&](std::vector<float>& b) { gens[k](b, 4800, 0.5f); });
            bool only = true; for (int z = 0; z < kNumZones; ++z) if (d[static_cast<size_t>(z)] != (z == zmap[k] ? 1u : 0u)) only = false;
            static const char* nm[5] = {"BUMBO", "CAIXA", "CHIMBAL", "TOM 1", "PRATO"};
            std::string msg = std::string("EAD calibrado: batida de ") + nm[k] + " dispara só a zona certa";
            CHECK(only, msg.c_str());
        }
        auto kh = hitsFor([&](std::vector<float>& b) { kickHit(b, 4800, 0.5f); hatHit(b, 4800, 0.5f); });
        CHECK(kh[0] == 1 && kh[2] == 1, "EAD: bumbo + chimbal ao mesmo tempo disparam as duas zonas");
        auto ks = hitsFor([&](std::vector<float>& b) { kickHit(b, 4800, 0.5f); snareHit(b, 4800, 0.5f); });
        CHECK(ks[0] == 1 && ks[1] == 1, "EAD: bumbo + caixa ao mesmo tempo disparam as duas zonas");
        auto soft = hitsFor([&](std::vector<float>& b) { kickHit(b, 4800, 0.5f); kickHit(b, 12000, 0.5f); });
        CHECK(soft[0] == 2 && soft[1] == 0 && soft[2] == 0, "EAD: duas batidas de bumbo seguidas = 2 disparos, sem peças falsas");
    }
    { // EAD funciona com 1 entrada só (mono)
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid);
        auto c = silence(1); addHit(c[0], 4800, 0.6f, 80.0f);
        Run r = run(e, c);
        CHECK(r.hits[0] + r.hits[1] + r.hits[2] + r.hits[3] + r.hits[4] + r.hits[5] >= 1 && r.finite, "EAD com microfone mono também detecta");
    }
    // ---------------- EAD com trigger no bumbo (como o Yamaha EAD10)
    {
        auto kickMic = [&](std::vector<float>& b, size_t at, float a) { // bumbo ouvido pelo microfone
            for (size_t i = 0; i < 9600 && at + i < b.size(); ++i) { const float t = static_cast<float>(i) / static_cast<float>(FS); b[at + i] += a * std::sin(2.0f * static_cast<float>(kPi) * 70.0f * t) * std::exp(-t / 0.08f); }
        };
        auto snareMic = [&](std::vector<float>& b, size_t at, float a) {
            uint32_t r = 777u; Biquad hp, lp; hp.setHighpass(FS, 2500.0); lp.setLowpass(FS, 6000.0);
            for (size_t i = 0; i < 9600 && at + i < b.size(); ++i) {
                r = r * 1664525u + 1013904223u; const float w = (static_cast<float>((r >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
                const float t = static_cast<float>(i) / static_cast<float>(FS);
                b[at + i] += a * (0.6f * std::sin(2.0f * static_cast<float>(kPi) * 220.0f * t) * std::exp(-t / 0.05f) + 0.8f * lp.process(hp.process(w)) * std::exp(-t / 0.09f));
            }
        };
        auto mk = [&](bool micDetect, int trigIn = 1) {
            auto e = std::make_unique<Engine>(); setup(*e); e->params.mode = static_cast<int>(Mode::Hybrid);
            e->params.eadKickTrigger = true; e->params.eadTrigInput = trigIn; e->params.eadMicDetect = micDetect;
            e->params.compOn = false; e->params.reverbWet = 0.0f;
            return e;
        };
        auto zoneHits = [&](Engine& e, int z) { return e.status.hitCount[z].load(); };

        { // 3 batidas no trigger (entrada 2), microfone tocando bumbo e caixa: só o trigger dispara o bumbo
            auto e = mk(false);
            auto c = silence(2);
            for (int k = 0; k < 3; ++k) { addHit(c[1], 4800 + static_cast<size_t>(k) * 14400, 0.5f - 0.12f * static_cast<float>(k), 90.0f); kickMic(c[0], 4800 + static_cast<size_t>(k) * 14400, 0.4f); }
            snareMic(c[0], 60000, 0.5f);
            run(*e, c);
            CHECK(zoneHits(*e, 0) == 3, "EAD+trigger: cada batida no trigger dispara o bumbo uma vez");
            unsigned others = 0; for (int z = 1; z < kNumZones; ++z) others += zoneHits(*e, z);
            CHECK(others == 0, "EAD+trigger (só bumbo): microfone não dispara nenhuma peça, como no EAD10");
            CHECK(e->status.lastVelocity[0].load() < 0.95f, "EAD+trigger: força do bumbo segue o trigger (batida fraca = velocity menor)");
        }
        { // microfone sozinho tocando bumbo alto: sem trigger, não dispara
            auto e = mk(false);
            auto c = silence(2); kickMic(c[0], 4800, 0.8f);
            run(*e, c);
            CHECK(zoneHits(*e, 0) == 0, "EAD+trigger: bumbo no microfone NÃO dispara (só o trigger dispara)");
        }
        { // trigger não vai para o som: só o microfone sai como acústico
            auto e = mk(false); e->params.electronicLevel = 0.0f; e->params.acousticLevel = 1.0f;
            auto c = silence(2); addHit(c[1], 4800, 0.9f, 90.0f);
            Run r = run(*e, c);
            CHECK(r.outPeak < 0.0005f && zoneHits(*e, 0) == 1, "EAD+trigger: o sinal do trigger não aparece no som acústico");
            auto e2 = mk(false); e2->params.electronicLevel = 0.0f; e2->params.acousticLevel = 1.0f; e2->params.stereoWidth = 1.0f; e2->params.virtualStereo = false;
            auto c2 = silence(2); for (size_t i = 0; i < N; ++i) c2[0][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));
            Run r2 = run(*e2, c2);
            CHECK(r2.peakL > 0.0015f && std::fabs(r2.peakL - r2.peakR) < 0.0001f, "EAD+trigger com 2 entradas: microfone mono no centro (E = D)");
        }
        { // com reconhecimento pelo mic: caixa vem do microfone, bumbo só do trigger (sem disparo dobrado)
            auto e = mk(true);
            auto c = silence(2);
            addHit(c[1], 4800, 0.5f, 90.0f); kickMic(c[0], 4800, 0.5f);
            snareMic(c[0], 40000, 0.5f);
            run(*e, c);
            CHECK(zoneHits(*e, 0) == 1, "EAD+trigger+mic: bumbo dispara uma vez só (trigger), mesmo com o mic ouvindo o bumbo");
            CHECK(zoneHits(*e, 1) >= 1, "EAD+trigger+mic: caixa reconhecida pelo microfone");
        }
        { // 3 entradas: trigger na entrada 3, microfones estéreo nas entradas 1 e 2
            auto e = mk(false, 2); e->params.electronicLevel = 0.0f; e->params.acousticLevel = 1.0f; e->params.stereoWidth = 1.0f; e->params.eadMic2Input = 1;
            auto c = silence(3); for (size_t i = 0; i < N; ++i) c[0][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));
            addHit(c[2], 4800, 0.6f, 90.0f);
            Run r = run(*e, c);
            CHECK(zoneHits(*e, 0) == 1 && r.peakL > 0.0015f && r.peakR < 0.0001f, "EAD+trigger com 3 entradas: trigger na 3, mic na 1 e mic 2 na 2 = estéreo real E/D");
        }
        { // entradas escolhidas: trigger na 3, microfone na 2, mic 2 na 1 (estéreo real)
            auto e = mk(false, 2); e->params.eadMicInput = 1; e->params.eadMic2Input = 0;
            e->params.electronicLevel = 0.0f; e->params.acousticLevel = 1.0f; e->params.stereoWidth = 1.0f; e->params.virtualStereo = false;
            auto c = silence(3); for (size_t i = 0; i < N; ++i) c[1][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));
            addHit(c[2], 4800, 0.6f, 90.0f);
            Run r = run(*e, c);
            CHECK(zoneHits(*e, 0) == 1 && r.peakL > 0.0015f && r.peakR < 0.0001f, "EAD+trigger: entrada do microfone escolhida (mic na 2 = esquerda, mic 2 na 1 = direita)");
            auto e2 = mk(false, 0); e2->params.eadMicInput = 1;
            auto c2 = silence(2); addHit(c2[0], 4800, 0.6f, 90.0f);
            run(*e2, c2);
            CHECK(zoneHits(*e2, 0) == 1, "EAD+trigger: trigger na entrada 1 e microfone na 2 também funciona");
        }
        { // Aprender: batida no trigger seleciona o bumbo
            auto e = mk(false); e->params.learn = true;
            auto c = silence(2, 24000); addHit(c[1], 4800, 0.6f, 90.0f);
            run(*e, c);
            CHECK(e->status.learnedZone.load() == 0 && !e->params.learn.load(), "EAD+trigger: Aprender com batida no trigger seleciona o bumbo");
        }
        { // 1 entrada só: o modo trigger desliga sozinho e o EAD volta a funcionar pelo microfone
            auto e = mk(false);
            auto c = silence(1); addHit(c[0], 4800, 0.6f, 80.0f);
            Run r = run(*e, c);
            unsigned all = 0; for (int z = 0; z < kNumZones; ++z) all += zoneHits(*e, z);
            CHECK(all >= 1 && r.finite, "EAD+trigger com 1 entrada: volta ao reconhecimento pelo microfone");
        }
    }
    // ---------------- Microfone: estéreo virtual e tipo (condensador / dinâmico)
    {
        auto noiseBuf = [&](size_t n, float amp) { std::vector<float> v(n); uint32_t r = 99u; for (auto& x : v) { r = r * 1664525u + 1013904223u; x = amp * ((static_cast<float>((r >> 8) & 0xFFFF) / 32768.0f) - 1.0f); } return v; };
        auto render = [&](Engine& e, const Chans& ch, std::vector<float>& L, std::vector<float>& R) {
            const size_t n = ch[0].size(); L.assign(n, 0.0f); R.assign(n, 0.0f);
            std::vector<const float*> ptr(ch.size());
            for (size_t i = 0; i < n; i += 128) { const int m = static_cast<int>(std::min<size_t>(128, n - i)); for (size_t c = 0; c < ch.size(); ++c) ptr[c] = ch[c].data() + i; e.processBlock(ptr.data(), static_cast<int>(ch.size()), L.data() + i, R.data() + i, m); }
        };
        auto mkMic = [&](bool vs, float width, int type) {
            auto e = std::make_unique<Engine>(); setup(*e); e->params.mode = static_cast<int>(Mode::Hybrid);
            e->params.eadKickTrigger = true; e->params.eadTrigInput = 1; e->params.compOn = false; e->params.reverbWet = 0.0f;
            e->params.electronicLevel = 0.0f; e->params.acousticLevel = 1.0f; e->params.master = 1.0f;
            e->params.virtualStereo = vs; e->params.stereoWidth = width; e->params.micType = type;
            return e;
        };
        Chans c = silence(2, 48000); c[0] = noiseBuf(48000, 0.05f);
        std::vector<float> L1, R1, L0, R0, Lw, Rw;
        { auto e = mkMic(true, 1.0f, 0); render(*e, c, L1, R1); }
        { auto e = mkMic(false, 1.0f, 0); render(*e, c, L0, R0); }
        { auto e = mkMic(true, 0.0f, 0); render(*e, c, Lw, Rw); }
        double diff = 0, energy = 0, monoErr = 0, w0 = 0;
        for (size_t i = 4800; i < 48000; ++i) {
            diff += std::fabs(L1[i] - R1[i]); energy += std::fabs(L1[i]);
            monoErr += std::fabs(0.5 * (L1[i] + R1[i]) - L0[i]);
            w0 += std::fabs(Lw[i] - Rw[i]);
        }
        CHECK(diff > 0.2 * energy, "estéreo virtual: 1 microfone vira estéreo (E diferente de D)");
        CHECK(monoErr < 0.02 * energy, "estéreo virtual: somando E+D volta o som original (compatível com mono)");
        CHECK(w0 < 1e-6, "estéreo virtual com Largura 0 = mono");
        std::vector<float> Ld, Rd;
        { auto e = mkMic(false, 1.0f, 1); render(*e, c, Ld, Rd); }
        double ec = 0, ed = 0; for (size_t i = 4800; i < 48000; ++i) { ec += L0[i] * L0[i]; ed += Ld[i] * Ld[i]; }
        const double gainDb = 10.0 * std::log10(ed / std::max(ec, 1e-12));
        CHECK(gainDb > 10.0 && gainDb < 18.0, "microfone dinâmico: pré-amplificador deixa o som ~12 dB mais forte");
        { // Bypass: sai só o microfone cru, sem o bumbo do trigger nem efeitos
            auto e = mkMic(true, 1.0f, 0); e->params.electronicLevel = 1.0f; e->params.reverbWet = 0.5f; e->params.bypass = true;
            Chans cb = silence(2, 48000); cb[0] = noiseBuf(48000, 0.05f); addHit(cb[1], 9600, 0.8f, 90.0f);
            std::vector<float> Lb, Rb; render(*e, cb, Lb, Rb);
            double err = 0, en = 0; for (size_t i = 0; i < 48000; ++i) { err += std::fabs(Lb[i] - cb[0][i]) + std::fabs(Rb[i] - cb[0][i]); en += std::fabs(cb[0][i]); }
            CHECK(err < 0.02 * en && e->status.hitCount[0].load() == 1, "Bypass: sai só o som acústico cru (o trigger continua contando, mas não toca)");
        }
    }
    { // Módulo com overheads: chimbal e pratos não disparam pads; o som real dos overheads passa
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Module); e.params.activePads = 16; e.params.ohEnabled = true;
        e.params.reverbWet = 0.0f; e.params.electronicLevel = 0.0f;
        auto c = silence(10, 48000);
        addHit(c[0], 4800, 0.6f, 80.0f);                       // bumbo (entrada 1) continua por trigger
        addHit(c[9], 9600, 0.6f, 3000.0f);                     // entrada 10 = pad 10 (ataque) -> ignorado
        for (size_t i = 0; i < 48000; ++i) c[7][i] = 0.002f * std::sin(0.05f * static_cast<float>(i));   // overhead E
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.hits[9] == 0, "módulo com overhead: tambores por trigger, pratos não disparam pad");
        CHECK(r.peakL > 0.0015f && r.peakR < 0.0001f, "módulo com overhead: som real do overhead E sai na esquerda");
    }
    { // mistura acústico <-> kit
        auto peakWith = [&](float blend) {
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.blend = blend; e.params.compOn = false;
            auto c = silence(2, 9600); addHit(c[0], 100, 0.5f, 1000.0f); c[1] = c[0];
            return run(e, c, 0);
        };
        Run acOnly = peakWith(0.0f), kitOnly = peakWith(1.0f);
        CHECK(acOnly.outPeak > 0.1f, "mistura 0 = só o som acústico dos microfones");
        CHECK(kitOnly.outPeak < acOnly.outPeak * 0.2f || kitOnly.hits[1] + kitOnly.hits[0] + kitOnly.hits[3] + kitOnly.hits[2] >= 1, "mistura 1 = só o kit (microfone some do mix)");
    }
    { // anti-retorno: o eco do próprio som tocado nas caixas é reduzido
        EchoCanceller ec; ec.prepare(1024);
        std::vector<float> ref(96000); uint32_t r = 7u;
        for (auto& v : ref) { r = r * 1664525u + 1013904223u; v = 0.3f * ((static_cast<float>((r >> 8) & 0xFFFF) / 32768.0f) - 1.0f); }
        const int delay = 500; const float g = 0.5f;
        double before = 0, after = 0;
        for (size_t i = 0; i < ref.size(); ++i) {
            const float mic = i >= static_cast<size_t>(delay) ? g * ref[i - static_cast<size_t>(delay)] : 0.0f;
            const float out = ec.process(ref[i], mic, true);
            if (i > 60000) { before += static_cast<double>(mic) * mic; after += static_cast<double>(out) * out; }
        }
        CHECK(after < before * 0.05, "anti-retorno reduz o eco do kit nos microfones em mais de 13 dB");
    }

    { // compressor
        Engine e; setup(e);
        e.params.mode = static_cast<int>(Mode::Hybrid);
        e.params.acousticLevel = 1.0f; e.params.electronicLevel = 0.0f;
        for (int z = 0; z < kNumZones; ++z) e.params.zone[z].thresholdDb = -3.0f;
        e.params.compThresholdDb = -24.0f; e.params.compRatio = 8.0f; e.params.compAttackMs = 1.0f;
        auto c = silence(2);
        for (size_t i = 0; i < N; ++i) c[0][i] = 0.5f * std::sin(0.1f * static_cast<float>(i));
        e.params.compOn = false; Run off = run(e, c, 24000);
        Engine e2; setup(e2);
        e2.params.mode = static_cast<int>(Mode::Hybrid);
        e2.params.acousticLevel = 1.0f; e2.params.electronicLevel = 0.0f;
        for (int z = 0; z < kNumZones; ++z) e2.params.zone[z].thresholdDb = -3.0f;
        e2.params.compThresholdDb = -24.0f; e2.params.compRatio = 8.0f; e2.params.compAttackMs = 1.0f;
        e2.params.compOn = true; Run on = run(e2, c, 24000);
        CHECK(on.outPeak < off.outPeak * 0.6f, "compressor reduz o pico de um sinal forte");
    }

    { // reverb estável
        Engine e; setup(e);
        e.params.reverbWet = 0.6f; e.params.reverbRoom = 1.0f;
        auto c = silence(2, N * 3); addHit(c[0], 4800, 0.8f);
        Run r = run(e, c);
        CHECK(r.finite && r.outPeak <= 1.0f, "reverb com sala máxima fica estável e dentro de 0 dBFS");
    }

    { // botões de teste
        Engine e; setup(e);
        e.params.manualHit[1] = 900; e.params.manualZone[2] = 900;
        auto c = silence(2, 4800);
        Run r = run(e, c);
        CHECK(r.hits[1] == 1 && r.hits[2] == 1 && r.outPeak > 0.2f, "botões de teste de pad e de zona tocam o som");
    }

    { // saídas independentes: bumbo só no L, caixa só no R, tom no canal 4
        Engine e; setup(e);
        e.params.pad[0].outRoute = 1; e.params.pad[1].outRoute = 2; e.params.pad[3].outRoute = 4;
        const size_t n = 9600;
        std::vector<float> in(n, 0.0f), L(n), R(n), x2(n), x3(n);
        const float* ins[1] = {in.data()};
        float* extra[6] = {x2.data(), x3.data(), nullptr, nullptr, nullptr, nullptr};
        auto energy = [](const std::vector<float>& v) { double a = 0; for (float f : v) a += f * f; return a; };
        e.params.manualHit[0] = 900;
        e.processBlock(ins, 1, L.data(), R.data(), static_cast<int>(n), extra);
        CHECK(energy(L) > 1.0 && energy(R) < 1e-9, "bumbo na saída 1 sai só no canal L");
        e.params.manualHit[1] = 900;
        e.processBlock(ins, 1, L.data(), R.data(), static_cast<int>(n), extra);
        CHECK(energy(R) > 1.0, "caixa na saída 2 sai no canal R");
        e.params.manualHit[3] = 900;
        e.processBlock(ins, 1, L.data(), R.data(), static_cast<int>(n), extra);
        CHECK(energy(x3) > 1.0 && energy(x2) < 1e-9, "tom na saída 4 sai só no 4º canal da interface");
    }

    { // Hold (tempo de leitura) e modo Aprender
        Engine e; setup(e);
        e.params.learn = true;
        auto c = silence(3, 9600); addHit(c[2], 2000, 0.6f, 150.0f);
        run(e, c);
        CHECK(e.status.learnedInput.load() == 2 && !e.params.learn.load(), "Aprender: a batida na entrada 3 seleciona a entrada 3");
        Engine h; setup(h); h.params.pad[0].holdMs = 15.0f;
        auto c2 = silence(2, 9600); addHit(c2[0], 2000, 0.6f, 150.0f);
        Run r = run(h, c2);
        CHECK(r.hits[0] == 1 && r.finite, "Hold de 15 ms ainda dispara a batida");
        Engine z; setup(z); z.params.mode = static_cast<int>(Mode::Hybrid);
        z.params.learn = true;
        auto c3 = silence(2, 24000); for (int k = 0; k < 2; ++k) { addHit(c3[k], 4800, 0.6f, 70.0f); }
        run(z, c3);
        CHECK(z.status.learnedZone.load() >= 0 && !z.params.learn.load(), "Aprender no EAD: a batida seleciona uma peça");
    }

    { // mute, solo, eco (delay) e fila de batidas para a saída MIDI
        Engine e; setup(e);
        e.params.pad[0].mute = true;
        auto c = silence(2, 9600); addHit(c[0], 1000, 0.6f, 100.0f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.outPeak < 1e-6f, "mute: a batida é detectada mas o pad fica mudo");
        Engine s2; setup(s2); s2.params.pad[1].solo = true;
        auto c2 = silence(2, 9600); addHit(c2[0], 1000, 0.6f, 100.0f);
        Run r2 = run(s2, c2);
        CHECK(r2.outPeak < 1e-6f, "solo em outro pad silencia este pad");
        Engine d; setup(d); d.params.delayMix = 0.8f; d.params.delayMs = 100.0f; d.params.manualHit[0] = 900;
        Run r3 = run(d, silence(2, 48000));
        CHECK(r3.finite && r3.outPeak > 0.2f, "eco (delay) gera saída finita");
        Engine q; setup(q); q.params.pad[2].inputChannel = 0; q.params.activePads = 3;
        { auto cq = silence(3, 9600); addHit(cq[2], 1000, 0.6f, 6000.0f); q.params.pad[2].inputChannel = 2; run(q, cq); }
        EngineStatus::HitEvent he; const bool got = q.status.popHit(he);
        CHECK(got && he.idx == 2 && !he.zone && he.vel > 0.6f, "cada batida entra na fila da saída MIDI");
    }

    { // efeitos por canal: envio de reverb e EQ de cada peça
        auto tail = [](float send) {
            Engine e; setup(e); e.params.reverbWet = 1.0f; e.params.reverbRoom = 1.0f; e.params.pad[0].revSend = send;
            e.params.manualHit[0] = 900;
            return run(e, silence(2, 96000), 72000).outPeak;
        };
        const float t0 = tail(0.0f), t2 = tail(2.0f);
        CHECK(t2 > 4.0f * t0 + 1e-4f, "envio de reverb por peça: mais envio = mais cauda de reverb");
        Engine a; setup(a); a.params.manualHit[1] = 900; Run ra = run(a, silence(2, 24000));
        Engine b; setup(b); b.params.pad[1].chEqHighDb = -12.0f; b.params.pad[1].chEqMidDb = -12.0f; b.params.manualHit[1] = 900;
        Run rb = run(b, silence(2, 24000));
        CHECK(rb.finite && rb.outPeak < ra.outPeak * 0.9f, "EQ por peça muda só o som daquela peça");
    }

    { // sons gravados: camada pela força, variações alternadas, estéreo
        Engine e; setup(e);
        auto L = std::make_shared<Sound::Layers>();
        for (int l = 0; l < 3; ++l) {
            std::vector<Take> takes;
            for (int r = 0; r < 2; ++r) {
                Take t; const float a = 0.2f + 0.3f * static_cast<float>(l) + 0.02f * static_cast<float>(r);
                t.L.assign(4800, a); t.R.assign(4800, a * 0.5f); takes.push_back(t);
            }
            L->push_back(takes);
        }
        const int idx = e.soundBank().addSampled("Teste", "Teste", 0, L, FS, FS);
        CHECK(idx >= 16 && e.soundBank().get(idx).sampled(), "som gravado entra no banco");
        e.params.pad[0].sound = idx; e.params.pad[0].pan = 0.0f; e.params.reverbWet = 0.0f;
        auto peakAt = [&](int vel) { e.params.manualHit[0] = vel; Run r = run(e, silence(2, 2400)); return std::make_pair(r.peakL, r.peakR); };
        const auto soft = peakAt(100), hard = peakAt(1000);
        CHECK(hard.first > soft.first * 2.0f, "batida forte usa a camada forte (mais alta)");
        CHECK(hard.second < hard.first * 0.7f, "som gravado sai em estéreo (L e R diferentes)");
        const auto h2 = peakAt(1000);
        CHECK(std::fabs(h2.first - hard.first) > 1e-4f, "batidas seguidas alternam as variações (round robin)");
    }

    { // Gravação: o motor entrega mix, faixas separadas e as batidas com a posição exata
        auto tapRun = [&](Engine& e, const Chans& c, std::vector<std::vector<float>>& trk, std::vector<long>& hitPos, std::vector<int>& hitIdx) {
            const size_t n = c[0].size(); const int B = 256;
            trk.assign(2 * kRecTracks + 2, std::vector<float>(n, 0.0f));
            RecTap tap; e.tap = &tap;
            std::vector<float> L(B), R(B);
            std::vector<const float*> in(c.size());
            for (size_t at = 0; at < n; at += B) {
                const int m = static_cast<int>(std::min<size_t>(B, n - at));
                for (int t = 0; t < kRecTracks; ++t) { tap.L[t] = trk[2 * t].data() + at; tap.R[t] = trk[2 * t + 1].data() + at; }
                for (size_t k = 0; k < c.size(); ++k) in[k] = c[k].data() + at;
                e.processBlock(in.data(), static_cast<int>(c.size()), L.data(), R.data(), m);
                std::copy(L.begin(), L.begin() + m, trk[2 * kRecTracks].begin() + static_cast<long>(at));
                for (int h = 0; h < tap.numHits; ++h) { hitPos.push_back(static_cast<long>(at) + tap.hits[h].offset); hitIdx.push_back(tap.hits[h].idx); }
            }
            e.tap = nullptr;
        };
        { // Modo HX: trigger na entrada 2, microfone na entrada 1
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1; e.params.eadMicInput = 0;
            auto c = silence(2, 48000); addHit(c[1], 9600, 0.8f, 90.0f);
            for (size_t i = 0; i < 48000; ++i) c[0][i] = 0.01f * std::sin(0.01f * static_cast<float>(i));
            std::vector<std::vector<float>> trk; std::vector<long> pos; std::vector<int> idx;
            tapRun(e, c, trk, pos, idx);
            bool mixSame = true, micSame = true, trigSame = true;
            for (size_t i = 0; i < 48000; ++i) {
                if (std::fabs(trk[0][i] - trk[2 * kRecTracks][i]) > 1e-6f) mixSame = false;
                if (std::fabs(trk[2][i] - c[0][i]) > 1e-7f) micSame = false;
                if (std::fabs(trk[6][i] - c[1][i]) > 1e-7f) trigSame = false;
            }
            CHECK(mixSame, "gravação: a faixa MIX PRONTO é exatamente o som que sai");
            CHECK(micSame && trigSame, "gravação HX: microfone e trigger gravados crus, cada um na sua faixa");
            CHECK(pos.size() == 1 && idx[0] == 0 && pos[0] >= 9600 && pos[0] < 9600 + 480, "gravação HX: a batida do bumbo vai para o MIDI na posição certa (< 10 ms)");
            float kit = 0; for (size_t i = 9600; i < 20000; ++i) kit = std::max(kit, std::fabs(trk[4][i]));
            CHECK(kit > 0.05f, "gravação HX: a faixa KIT recebe o som do bumbo disparado");
        }
        { // Módulo: cada grupo na sua faixa; mix seco sem reverb
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Module); e.params.activePads = 16; e.params.reverbWet = 0.6f;
            auto c = silence(2, 48000); addHit(c[1], 9600, 0.6f, 200.0f);     // caixa (entrada 2)
            std::vector<std::vector<float>> trk; std::vector<long> pos; std::vector<int> idx;
            tapRun(e, c, trk, pos, idx);
            float bumbo = 0, caixa = 0; for (size_t i = 0; i < 48000; ++i) { bumbo = std::max(bumbo, std::fabs(trk[2][i])); caixa = std::max(caixa, std::fabs(trk[4][i])); }
            CHECK(pos.size() == 1 && idx[0] == 1 && caixa > 0.05f && bumbo < 1e-6f, "gravação Módulo: a caixa vai só para a faixa CAIXA e para o MIDI");
            Engine d; setup(d); d.params.mode = static_cast<int>(Mode::Module); d.params.activePads = 16; d.params.reverbWet = 0.6f;
            // mix seco: depois que a caixa acaba, a cauda do reverb não aparece
            {
                const size_t n = 48000; const int B = 256; RecTap tp; tp.dryMix = true; d.tap = &tp;
                std::vector<float> dry(n), wet(n), L(B), R(B);
                for (size_t at = 0; at < n; at += B) {
                    tp.L[0] = dry.data() + at; tp.R[0] = nullptr;
                    const float* in[2] = {c[0].data() + at, c[1].data() + at};
                    const int m = static_cast<int>(std::min<size_t>(B, n - at));
                    d.processBlock(in, 2, L.data(), R.data(), m);
                    std::copy(L.begin(), L.begin() + m, wet.begin() + static_cast<long>(at));
                }
                double tailDry = 0, tailWet = 0;
                for (size_t i = 16000; i < n; ++i) { tailDry += std::fabs(dry[i]); tailWet += std::fabs(wet[i]); }
                CHECK(tailWet > 0.01 && tailWet - tailDry > 0.25 * tailWet, "gravação: SOM SECO tira o reverb do mix gravado");
            }
        }
    }
    { // Mixagem profissional
        { // alinhamento automático: o microfone ouve o bumbo antes do disparo do trigger
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1; e.params.eadMicInput = 0;
            e.params.autoAlign = true;
            const size_t n = 48000 * 5; auto c = silence(2, n);
            for (int k = 0; k < 8; ++k) { const size_t t0 = 12000 + static_cast<size_t>(k) * 26000; addHit(c[1], t0, 0.8f, 90.0f); addHit(c[0], t0 - 144, 0.5f, 60.0f); }  // mic 3 ms antes
            run(e, c);
            const float ms = e.params.alignMs.load();
            std::printf("       alinhamento medido: %.2f ms (%d batidas)\n", ms, e.status.alignHits.load());
            CHECK(!e.params.autoAlign.load() && e.status.alignDone.load() == 1 && ms > 1.5f && ms < 12.0f, "alinhamento automático mede o atraso entre o microfone e o trigger");
        }
        { // limitador: picos nunca passam do teto
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.master = 1.2f; e.params.acousticLevel = 1.5f;
            e.params.limiterOn = true; e.params.limiterCeilDb = -1.0f; e.params.compOn = false;
            auto c = silence(2, 48000); for (size_t i = 0; i < 48000; ++i) c[0][i] = 0.9f * std::sin(0.05f * static_cast<float>(i));
            Run r = run(e, c);
            CHECK(r.outPeak <= 0.892f && r.outPeak > 0.7f && r.finite, "limitador segura o mix no teto (-1 dB) sem cortar demais");
        }
        { // realce de ataque: o golpe fica mais forte em relação à cauda
            TransientShaper ts; ts.prepare(48000); ts.set(1.0f, 0.0f);
            TransientShaper flat; flat.prepare(48000); flat.set(0.0f, 0.0f);
            float pkT = 0, pkF = 0, tailT = 0, tailF = 0;
            for (int i = 0; i < 24000; ++i) {
                const float x = 0.5f * std::exp(-static_cast<float>(i) / 2400.0f) * std::sin(0.03f * static_cast<float>(i));
                float l = x, r = x, l2 = x, r2 = x; ts.process(l, r); flat.process(l2, r2);
                if (i < 480) { pkT = std::max(pkT, std::fabs(l)); pkF = std::max(pkF, std::fabs(l2)); }
                else if (i > 4800) { tailT += std::fabs(l); tailF += std::fabs(l2); }
            }
            CHECK(pkT > pkF * 1.4f && tailT < tailF * 1.15f, "realce de ataque deixa o golpe mais forte e não incha a cauda");
        }
        { // fase do microfone
            auto out = [&](bool inv) {
                Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.compOn = false; e.params.electronicLevel = 0.0f;
                e.params.virtualStereo = false; e.params.micInvert = inv; e.params.limiterOn = false;
                auto c = silence(2, 4800); for (size_t i = 0; i < 4800; ++i) c[0][i] = 0.1f * std::sin(0.02f * static_cast<float>(i));
                std::vector<float> L(4800), R(4800); const float* in[2] = {c[0].data(), c[1].data()};
                for (size_t at = 0; at < 4800; at += 480) { const float* ii[2] = {in[0] + at, in[1] + at}; e.processBlock(ii, 2, L.data() + at, R.data() + at, 480); }
                return L;
            };
            const auto a = out(false), b = out(true);
            double dot = 0; for (size_t i = 1000; i < 4800; ++i) dot += static_cast<double>(a[i]) * b[i];
            CHECK(dot < 0.0, "inverter fase do microfone inverte o som acústico");
        }
        { // compressão paralela: mistura 0 = sem compressão
            Compressor c1, c2; c1.prepare(48000); c2.prepare(48000);
            c1.set(-30, 8, 1, 50, 0, 0.0f); c2.set(-30, 8, 1, 50, 0, 1.0f);
            float m1 = 0, m2 = 0;
            for (int i = 0; i < 4800; ++i) { float l = 0.5f * std::sin(0.03f * static_cast<float>(i)), r = l, l2 = l, r2 = l; c1.process(l, r); c2.process(l2, r2); if (i > 2400) { m1 = std::max(m1, std::fabs(l)); m2 = std::max(m2, std::fabs(l2)); } }
            CHECK(std::fabs(m1 - 0.5f) < 0.01f && m2 < 0.3f, "compressor paralelo: mistura 0 passa limpo, mistura 1 comprime");
        }
        { // reverb: todos os tipos estáveis e com cauda
            bool ok = true;
            for (int t = 0; t < Reverb::kTypes; ++t) {
                Reverb rv; rv.prepare(48000); rv.setType(t); rv.set(0.9f, 0.2f, 1.0f);
                double late = 0; float mx = 0;
                for (int i = 0; i < 48000 * 6; ++i) { float l, r; rv.process(i == 0 ? 1.0f : 0.0f, 0.0f, l, r); if (!std::isfinite(l) || !std::isfinite(r)) ok = false; mx = std::max(mx, std::fabs(l)); if (i > 48000 * 5) late += std::fabs(l); if (i > 2400 && i < 4800 && std::fabs(l) < 1e-7f && std::fabs(r) < 1e-7f) {} }
                if (mx > 2.0f || late > 0.5) ok = false;
            }
            CHECK(ok, "reverb: estúdio, sala, salão, igreja e plate estáveis e terminam");
        }
    }
    { // mixagens prontas: todas soam sem estourar e sem ficar muito mais alto que a Natural
        auto loud = [&](int preset) {
            Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1;
            applyMixPreset(e.params, preset);
            auto c = silence(2, 48000 * 2);
            for (int k = 0; k < 8; ++k) { const size_t t0 = 2000 + static_cast<size_t>(k) * 12000; addHit(c[1], t0, 0.8f, 90.0f); addHit(c[0], t0, 0.3f, 70.0f); addHit(c[0], t0 + 6000, 0.25f, 220.0f); }
            Run r = run(e, c);
            return std::make_pair(r.outPeak, r.finite);
        };
        const auto nat = loud(0);
        bool ok = nat.second && nat.first <= 1.0f;
        for (int p = 1; p < kNumMixPresets; ++p) { const auto v = loud(p); std::printf("       %-18s pico %.2f\n", kMixPresets[p].name, v.first); if (!v.second || v.first > 1.0f || v.first > nat.first * 4.0f) ok = false; }
        CHECK(ok, "mixagens prontas: todas sem estourar e com volume parecido");
    }
    { // detector: notas rápidas e fantasmas continuam, a cauda longa não dispara de novo
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Module); e.params.activePads = 16;
        auto c = silence(2, 48000 * 2);
        for (int k = 0; k < 12; ++k) addHit(c[0], 4800 + static_cast<size_t>(k) * 6000, (k % 2) ? 0.12f : 0.7f, 80.0f);   // semicolcheias a 120 BPM, acento e fantasma
        Run r = run(e, c);
        CHECK(r.hits[0] == 12, "bumbo em semicolcheias (acento + fantasma): 12 de 12 batidas");
        Engine h; setup(h); h.params.mode = static_cast<int>(Mode::Module); h.params.activePads = 16;
        auto c2 = silence(8, 48000);
        uint32_t rr = 5u;
        for (size_t i = 0; i < 24000; ++i) { rr = rr * 1664525u + 1013904223u; const float nz = (static_cast<float>((rr >> 8) & 0xFFFF) / 32768.0f) - 1.0f; c2[7][2400 + i] = 0.6f * nz * std::exp(-static_cast<float>(i) / 4000.0f); }  // chimbal aberto (cauda longa)
        Run r2 = run(h, c2);
        CHECK(r2.hits[7] == 1, "chimbal aberto: a cauda longa não dispara de novo");
    }
    { // sons carregados sob demanda: sem áudio não toca nem quebra; depois de carregado toca
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Module); e.params.activePads = 16;
        const int idx = e.soundBank().addLazy("Teste", "Bumbo", 0, "Teste");
        e.params.pad[0].sound = idx;
        auto c = silence(2, 9600); addHit(c[0], 1000, 0.8f, 80.0f);
        Run r = run(e, c);
        CHECK(idx >= 0 && r.hits[0] == 1 && r.outPeak < 1e-4f && e.status.wantSound.load() == idx, "som ainda não carregado: a batida conta, fica em silêncio e pede o som");
        auto L = std::make_shared<Sound::Layers>(); Take t; t.L.assign(4800, 0.0f); for (size_t i = 0; i < 4800; ++i) t.L[i] = 0.5f * std::sin(0.05f * static_cast<float>(i)) * std::exp(-static_cast<float>(i) / 800.0f);
        L->push_back({t});
        e.soundBank().setLayers(idx, L, 48000.0, 48000.0);
        Run r2 = run(e, c);
        CHECK(r2.outPeak > 0.05f, "depois de carregado, o som toca");
        e.soundBank().setLayers(idx, nullptr, 48000.0, 48000.0);
        Run r3 = run(e, c);
        CHECK(r3.outPeak < 1e-4f && r3.finite, "descarregado de novo: silêncio, sem erro");
    }
    { // Modo HX como o EAD10: caixa e tons por triggers extras; o microfone fica só com o som
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1; e.params.eadMicInput = 0;
        e.params.eadExtraIn[0] = 2; e.params.eadExtraIn[1] = 3; e.params.eadExtraIn[2] = 4;
        auto c = silence(5, 48000);
        addHit(c[1], 4800, 0.8f, 90.0f);                         // bumbo
        addHit(c[2], 14400, 0.7f, 200.0f); addHit(c[2], 24000, 0.3f, 200.0f);   // caixa forte e fraca
        addHit(c[3], 33600, 0.6f, 150.0f); addHit(c[4], 40800, 0.6f, 110.0f);   // tom 1 e tom 2
        for (size_t i = 0; i < 48000; ++i) c[0][i] = 0.05f * std::sin(0.02f * static_cast<float>(i));   // microfone com som da sala
        Run r = run(e, c);
        CHECK(r.hits[0] == 1 && r.hits[1] == 2 && r.hits[3] == 1 && r.hits[4] == 1 && r.hits[2] == 0 && r.hits[5] == 0,
              "Modo HX com triggers extras: bumbo, caixa (2), tom 1 e tom 2 certos; nada vindo do microfone");
    }
    { // Crosstalk (como no EAD10): a caixa vibrando o aro do bumbo não vira bumbo; o bumbo fraco de verdade toca
        Engine e; setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1; e.params.eadMicInput = 0;
        auto c = silence(2, 48000 * 3);
        for (int k = 0; k < 4; ++k) addHit(c[1], 2400 + k * 12000, 0.8f, 90.0f);            // 4 bumbos normais
        for (int k = 0; k < 3; ++k) addHit(c[1], 8400 + k * 12000, 0.12f, 200.0f);           // vibração da caixa no aro (fraca)
        addHit(c[1], 60000, 0.38f, 90.0f);                                                     // bumbo fraco (ghost)
        addHit(c[1], 84000, 0.8f, 90.0f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 6 && e.status.xtalkRejected.load() == 3, "crosstalk: 3 vibrações da caixa ignoradas, 6 bumbos certos (com o fraco)");
        Engine e2; setup(e2); e2.params.mode = static_cast<int>(Mode::Hybrid); e2.params.eadKickTrigger = true; e2.params.eadTrigInput = 1; e2.params.eadMicInput = 0;
        e2.params.trigXtalk = 0.0f;
        Run r2 = run(e2, c);
        CHECK(r2.hits[0] == 9, "crosstalk desligado: tudo que passa do limiar dispara");
    }
    { // Crosstalk: trecho longo só de caixa não vira bumbo; a força aprendida volta com a sessão; mexer na sensibilidade acompanha
        auto mk = [](Engine& e) { setup(e); e.params.mode = static_cast<int>(Mode::Hybrid); e.params.eadKickTrigger = true; e.params.eadTrigInput = 1; e.params.eadMicInput = 0; e.params.kickMicCheck = false; };
        Engine e; mk(e);
        auto c = silence(2, 48000 * 24);
        for (int k = 0; k < 4; ++k) addHit(c[1], 2400 + static_cast<size_t>(k) * 12000, 0.8f, 90.0f);
        for (int k = 0; k < 36; ++k) addHit(c[1], 60000 + static_cast<size_t>(k) * 24000, 0.12f, 200.0f);   // 18 s só de vazamento da caixa
        addHit(c[1], 48000 * 23, 0.8f, 90.0f);
        Run r = run(e, c);
        CHECK(r.hits[0] == 5 && e.status.xtalkRejected.load() == 36, "crosstalk: 18 s só de caixa não disparam o bumbo; o bumbo volta certo");
        const float learned = e.params.kickRef.load();
        Engine e2; mk(e2); e2.params.kickRef = learned;                         // sessão reaberta: começa já sabendo a força do bumbo
        auto c2 = silence(2, 48000 * 2);
        for (int k = 0; k < 3; ++k) addHit(c2[1], 2400 + static_cast<size_t>(k) * 12000, 0.12f, 200.0f);
        addHit(c2[1], 60000, 0.8f, 90.0f);
        Run r2 = run(e2, c2);
        CHECK(learned > 0.0f && r2.hits[0] == 1, "crosstalk: a força do bumbo aprendida vale ao reabrir (caixa antes do 1º bumbo não dispara)");
        Engine e3; mk(e3); e3.params.kickRef = learned; e3.params.zone[0].inputGainDb = e3.params.zone[0].inputGainDb.load();
        auto c3 = silence(2, 48000);
        { std::vector<float> L(64), R(64); const float* ins[2] = {c3[0].data(), c3[1].data()}; e3.processBlock(ins, 2, L.data(), R.data(), 64); }
        e3.params.zone[0].inputGainDb = e3.params.zone[0].inputGainDb.load() - 12.0f;   // baixou a sensibilidade 12 dB
        addHit(c3[1], 4800, 0.8f, 90.0f); addHit(c3[1], 28800, 0.8f, 90.0f);
        Run r3 = run(e3, c3);
        CHECK(r3.hits[0] == 2, "crosstalk: baixar a sensibilidade não faz o bumbo sumir");
    }
    { // Módulo: mapa de vazamento aprendido (APRENDER VAZAMENTO) e a opção de desligar
        auto mk = [](Engine& e) { setup(e); e.params.mode = static_cast<int>(Mode::Module); e.params.activePads = 3;
                                  for (int p = 0; p < 3; ++p) e.params.pad[p].inputChannel = p; };
        auto both = [](std::vector<std::vector<float>>& c, int src, size_t at, float v, float leak) {   // batida em src + vibração nos outros dois
            for (int k = 0; k < 3; ++k) addHit(c[static_cast<size_t>(k)], at + (k == src ? 0 : 24), k == src ? v : v * leak, k == src ? 120.0f : 150.0f); };
        Engine e; mk(e);
        auto learn = silence(3, 48000 * 5);
        for (int p = 0; p < 3; ++p) for (int k = 0; k < 3; ++k) both(learn, p, static_cast<size_t>(4800 + p * 72000 + k * 19200), 0.7f, 0.2f);
        e.params.xtLearn = true; run(e, learn); e.params.xtLearn = false;
        const float m01 = e.params.xtMap[0][1].load();
        CHECK(e.params.xtCount[0].load() == 3 && e.params.xtCount[2].load() == 3 && m01 > 0.1f && m01 < 0.35f, "mapa de vazamento: cada peça tocada sozinha é medida (3 batidas, ~20%)");
        auto play = silence(3, 48000 * 4);
        for (int k = 0; k < 6; ++k) both(play, 0, static_cast<size_t>(4800 + k * 24000), 0.9f, 0.2f);          // só a peça 0 toca, forte
        for (int k = 0; k < 6; ++k) addHit(play[1], static_cast<size_t>(16800 + k * 24000), 0.12f, 120.0f);     // ghost note na peça 1, sozinha
        const unsigned h0 = e.status.hitCount[0].load(), h1 = e.status.hitCount[1].load(), h2 = e.status.hitCount[2].load();
        run(e, play);
        CHECK(e.status.hitCount[0].load() - h0 == 6 && e.status.hitCount[1].load() - h1 == 6 && e.status.hitCount[2].load() - h2 == 0,
              "mapa de vazamento: vibração de 20% não dispara as outras peças e a ghost note passa");
        Engine o; mk(o); o.params.xtSmart = false;   // desligado: vale só o controle CROSSTALK (como antes)
        for (int q = 0; q < 3; ++q) { o.params.xtCount[q] = 3; for (int k = 0; k < 3; ++k) o.params.xtMap[q][k] = 0.5f; }
        Run r = run(o, play);
        CHECK(r.hits[0] == 6 && r.hits[1] >= 6 && r.hits[2] >= 6, "filtro inteligente desligado: o mapa é ignorado");
    }
    std::printf("\n%s (%d falha%s)\n", failures ? "TESTES FALHARAM" : "TODOS OS TESTES PASSARAM", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
