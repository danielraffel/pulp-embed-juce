#include "PluginEditor.h"

#include <cstdlib>

#ifndef PULP_EMBED_DEMO_IR
 #define PULP_EMBED_DEMO_IR ""
#endif

namespace {
constexpr int kW = 1000;
constexpr int kH = 600;

juce::File outDir() {
    if (auto* e = std::getenv("PULP_EMBED_OUT"); e && *e)
        return juce::File(juce::String::fromUTF8(e));
    return juce::File("/tmp");
}
bool wantSelfCheck() {
    auto* e = std::getenv("PULP_EMBED_SELFCHECK");
    return e && *e && juce::String(e) != "0";
}
}

PulpEmbedJuceEditor::PulpEmbedJuceEditor(PulpEmbedJuceProcessor& p)
    : juce::AudioProcessorEditor(&p) {
    // Bind the embedded design's controls to this plugin's APVTS parameters
    // (control key == parameter ID == the control's widget id). A dragged knob
    // writes the host param; host automation pushes values back into the UI.
    // Controls without a matching parameter id stay visual-only.
    //
    // PULP_EMBED_BUNDLE overrides the baked-in demo bundle, so a self-check or
    // dev run can point at a param-bound bundle (one whose control ids match
    // "gain"/"mix") and see boundParameterCount() > 0. The bundled figma demo is
    // visual-only, so it binds 0 — that is expected, not a failure.
    juce::File source{PULP_EMBED_DEMO_IR};
    if (auto* b = std::getenv("PULP_EMBED_BUNDLE"); b && *b)
        source = juce::File(juce::String::fromUTF8(b));
    // PULP_EMBED_DEMO_IR_PATH points at a DesignIR file (for example the output
    // of `vellum import`). CI uses it to prove the embed loads that file.
    if (auto* d = std::getenv("PULP_EMBED_DEMO_IR_PATH"); d && *d)
        source = juce::File(juce::String::fromUTF8(d));
    sourcePath_ = source.getFullPathName();
    embed_ = std::make_unique<pulp_juce::PulpEmbedComponent>(source, kW, kH, p);
    if (!embed_->isValid())
        juce::Logger::writeToLog("Pulp embed failed: " + embed_->lastError());
    addAndMakeVisible(*embed_);
    setSize(kW, kH);

    selfCheck_ = wantSelfCheck();
    if (selfCheck_)
        startTimer(250);  // poll until attached, then capture + quit
}

PulpEmbedJuceEditor::~PulpEmbedJuceEditor() { stopTimer(); }

void PulpEmbedJuceEditor::resized() {
    if (embed_) embed_->setBounds(getLocalBounds());
}

void PulpEmbedJuceEditor::timerCallback() {
    if (embed_ == nullptr) {
        stopTimer();
        if (auto* app = juce::JUCEApplicationBase::getInstance())
            app->setApplicationReturnValue(1);
        juce::JUCEApplicationBase::quit();
        return;
    }
    // Wait until the embed has attached and drawn a few live frames.
    if (!embed_->isOpened()) { if (++waits_ < 40) return; }
    if (++frames_ < 6) return;  // ~1.5s of live frames after attach

    const auto dir = outDir();
    const bool valid = embed_->isValid();
    const bool opened = embed_->isOpened();
    const bool gpu = embed_->isGpuBacked();
    const bool live = embed_->writeCapturePng(dir.getChildFile("juce-plugin-live-capture.png"));
    const bool det  = embed_->writeRenderPng(dir.getChildFile("juce-plugin-render.png"), kW, kH);
    const int bound = embed_->boundParameterCount();
    // A live capture needs a GPU back buffer; without one the deterministic
    // Skia render is the proof. Everything else is required.
    const bool pass = valid && opened && det && (!gpu || live);
    juce::Logger::writeToLog(juce::String("SELFCHECK source=") + sourcePath_
        + " valid=" + (valid ? "1" : "0")
        + " opened=" + (opened ? "1" : "0")
        + " gpu=" + (gpu ? "1" : "0")
        + " liveCapture=" + (live ? "ok" : "FAIL")
        + " deterministic=" + (det ? "ok" : "FAIL")
        + " boundParams=" + juce::String(bound)
        + " result=" + (pass ? "PASS" : "FAIL"));
    fprintf(stderr, "SELFCHECK source=%s valid=%d opened=%d gpu=%d liveCapture=%s deterministic=%s boundParams=%d result=%s\n",
            sourcePath_.toRawUTF8(), valid ? 1 : 0, opened ? 1 : 0, gpu ? 1 : 0,
            live ? "ok" : "FAIL", det ? "ok" : "FAIL", bound, pass ? "PASS" : "FAIL");
    if (!pass)
        if (auto* app = juce::JUCEApplicationBase::getInstance())
            app->setApplicationReturnValue(1);
    stopTimer();
    juce::JUCEApplicationBase::quit();
}
