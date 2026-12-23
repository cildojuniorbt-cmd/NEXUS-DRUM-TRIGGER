#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "core/Engine.h"

// Tabela única com todos os parâmetros salvos em kit/preset (e na última sessão).
struct ParamEntry {
    juce::String key;
    std::atomic<float>* f = nullptr;
    std::atomic<int>* i = nullptr;
    std::atomic<bool>* b = nullptr;
};

inline std::vector<ParamEntry> makeParamTable(nexus::EngineParams& p) {
    std::vector<ParamEntry> t;
    auto F = [&](const juce::String& k, std::atomic<float>& a) { t.push_back({k, &a, nullptr, nullptr}); };
    auto I = [&](const juce::String& k, std::atomic<int>& a) { t.push_back({k, nullptr, &a, nullptr}); };
    auto B = [&](const juce::String& k, std::atomic<bool>& a) { t.push_back({k, nullptr, nullptr, &a}); };
    auto addPad = [&](const juce::String& s, nexus::PadParams& q) {
        I(s + "sound", q.sound); I(s + "inCh", q.inputChannel); I(s + "out", q.outRoute); F(s + "level", q.level); F(s + "pitch", q.pitchSemis); F(s + "pan", q.pan);
        F(s + "inGain", q.inputGainDb); F(s + "thr", q.thresholdDb); F(s + "retrig", q.retriggerMs); F(s + "hold", q.holdMs);
        B(s + "mute", q.mute); B(s + "solo", q.solo);
        F(s + "revSend", q.revSend); F(s + "dlySend", q.dlySend);
        F(s + "eqLo", q.chEqLowDb); F(s + "eqMid", q.chEqMidDb); F(s + "eqHi", q.chEqHighDb);
        F(s + "hp", q.hpHz); F(s + "lp", q.lpHz); F(s + "dyn", q.dynamics); F(s + "sens", q.velocitySens);
    };
    for (int n = 0; n < nexus::kNumPads; ++n) addPad("pad" + juce::String(n + 1) + "_", p.pad[n]);
    for (int n = 0; n < nexus::kNumZones; ++n) addPad("zone" + juce::String(n + 1) + "_", p.zone[n]);
    I("activePads", p.activePads);
    for (int z = 0; z < nexus::kNumZones; ++z)
        for (int b = 0; b < nexus::kBands; ++b) F("prof" + juce::String(z) + "_" + juce::String(b), p.profile[z][b]);
    F("blend", p.blend); B("antiFeedback", p.antiFeedback);
    B("eadKickTrig", p.eadKickTrigger); I("eadTrigIn", p.eadTrigInput); B("eadMicDetect", p.eadMicDetect);
    I("eadMicIn", p.eadMicInput); I("eadMic2In", p.eadMic2Input); I("micType", p.micType); F("micGain", p.micGainDb); B("virtualStereo", p.virtualStereo); B("ohOn", p.ohEnabled); I("ohInL", p.ohInputL); I("ohInR", p.ohInputR); F("ohLevel", p.ohLevel);
    F("mEqLow", p.mEqLowDb); F("mEqMid", p.mEqMidDb); F("mEqHigh", p.mEqHighDb); B("mEqOn", p.mEqOn);
    F("mCompThr", p.mCompThresholdDb); F("mCompRatio", p.mCompRatio); F("mCompAtt", p.mCompAttackMs);
    F("mCompRel", p.mCompReleaseMs); F("mCompMakeup", p.mCompMakeupDb); B("mCompOn", p.mCompOn);
    F("delayMs", p.delayMs); F("delayFb", p.delayFeedback); F("delayMix", p.delayMix);
    for (int n = 0; n < nexus::kNumPads; ++n) I("midiNote" + juce::String(n), p.midiNote[n]);
    for (int n = 0; n < 6; ++n) I("midiZoneNote" + juce::String(n), p.midiZoneNote[n]);
    B("midiOut", p.midiOutOn); I("midiOutCh", p.midiOutChannel);
    F("bleed2", p.bleedReject); F("master", p.master);
    F("revRoom", p.reverbRoom); F("revDamp", p.reverbDamp); F("revWet", p.reverbWet);
    F("electronic", p.electronicLevel); F("acoustic", p.acousticLevel); F("acRevSend", p.acRevSend); F("acDlySend", p.acDlySend); F("width", p.stereoWidth);
    F("eqLow", p.eqLowDb); F("eqMid", p.eqMidDb); F("eqHigh", p.eqHighDb);
    F("compThr", p.compThresholdDb); F("compRatio", p.compRatio); F("compAtt", p.compAttackMs);
    F("compRel", p.compReleaseMs); F("compMakeup", p.compMakeupDb); B("compOn", p.compOn);
    // mixagem profissional
    F("alignMs", p.alignMs); B("micInvert", p.micInvert); I("revType", p.reverbType);
    F("acTrAtt", p.acTransAttack); F("acTrSus", p.acTransSustain); F("kitTrAtt", p.kitTransAttack); F("kitTrSus", p.kitTransSustain);
    F("acSat", p.acSatDb); F("mSat", p.masterSatDb); F("compMix", p.compMix); F("mCompMix", p.mCompMix);
    B("limOn", p.limiterOn); F("limCeil", p.limiterCeilDb); I("mixPreset", p.mixPreset);
    for (int k = 0; k < 3; ++k) I("eadExtraIn" + juce::String(k), p.eadExtraIn[k]);
    for (int k = 0; k < nexus::kNumPads; ++k) F("padRef" + juce::String(k), p.padRef[k]);
    B("xtSmart", p.xtSmart);
    for (int q = 0; q < nexus::kNumPads; ++q) { I("xtN" + juce::String(q), p.xtCount[q]);
        for (int k = 0; k < nexus::kNumPads; ++k) F("xt" + juce::String(q) + "_" + juce::String(k), p.xtMap[q][k]); }
    F("xtalk", p.trigXtalk); B("kickMicChk", p.kickMicCheck); F("kickRef", p.kickRef);
    return t;
}

inline bool savePreset(nexus::EngineParams& p, const juce::File& file, const nexus::SoundBank* bank = nullptr) {
    juce::XmlElement xml("NexusDrumTriggerKit");
    xml.setAttribute("version", 1);
    if (bank != nullptr && bank->size() > 0) {   // o nome de cada som (os números mudam quando entram sons novos)
        for (int n = 0; n < nexus::kNumPads; ++n) xml.setAttribute("padName" + juce::String(n + 1), juce::String::fromUTF8(bank->get(p.pad[n].sound.load()).name.c_str()));
        for (int n = 0; n < nexus::kNumZones; ++n) xml.setAttribute("zoneName" + juce::String(n + 1), juce::String::fromUTF8(bank->get(p.zone[n].sound.load()).name.c_str()));
    }
    for (auto& e : makeParamTable(p)) {
        if (e.f) xml.setAttribute(e.key, static_cast<double>(e.f->load()));
        else if (e.i) xml.setAttribute(e.key, e.i->load());
        else if (e.b) xml.setAttribute(e.key, e.b->load() ? 1 : 0);
    }
    file.getParentDirectory().createDirectory();
    return xml.writeTo(file);
}

inline bool loadPreset(nexus::EngineParams& p, const juce::File& file, const nexus::SoundBank* bank = nullptr) {
    auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || xml->getTagName() != "NexusDrumTriggerKit") return false;
    for (auto& e : makeParamTable(p)) {
        if (!xml->hasAttribute(e.key)) continue; // ausente = mantém o valor atual
        if (e.f) e.f->store(static_cast<float>(xml->getDoubleAttribute(e.key)));
        else if (e.i) e.i->store(xml->getIntAttribute(e.key));
        else if (e.b) e.b->store(xml->getIntAttribute(e.key) != 0);
    }
    if (bank != nullptr) {
        auto byName = [bank](const juce::String& n) { const auto w = n.toStdString(); for (int i = 0; i < bank->size(); ++i) if (bank->get(i).name == w) return i; return -1; };
        for (int n = 0; n < nexus::kNumPads; ++n) { const auto k = "padName" + juce::String(n + 1); if (xml->hasAttribute(k)) { const int i = byName(xml->getStringAttribute(k)); if (i >= 0) p.pad[n].sound = i; } }
        for (int n = 0; n < nexus::kNumZones; ++n) { const auto k = "zoneName" + juce::String(n + 1); if (xml->hasAttribute(k)) { const int i = byName(xml->getStringAttribute(k)); if (i >= 0) p.zone[n].sound = i; } }
    }
    return true;
}
