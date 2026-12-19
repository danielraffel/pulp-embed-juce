// This regression test checks that failed view creation leaves
// PulpEmbedComponent safe to resize and exposes an error without opening a
// window.

#include <juce_gui_basics/juce_gui_basics.h>

#include "PulpEmbedComponent.h"

#include <cstdio>

int main() {
    // Deliberately omit ScopedJuceInitialiser_GUI. The invalid source takes the
    // failure path before any native child or message manager is needed.
    const juce::File missing("/pulp-embed-juce/does-not-exist/design.ir.json");
    pulp_juce::PulpEmbedComponent component(missing, 320, 200);

    const bool invalid = !component.isValid();
    const bool hasError = component.lastError().isNotEmpty();
    component.setBounds(0, 0, 320, 200);
    const bool stillInvalid = !component.isValid();
    const bool noParams = component.designParams().empty();

    std::printf("[%s] failed creation reports invalid\n", invalid ? "PASS" : "FAIL");
    std::printf("[%s] failed creation exposes an error\n", hasError ? "PASS" : "FAIL");
    std::printf("[%s] resizing failed component is safe\n", stillInvalid ? "PASS" : "FAIL");
    std::printf("[%s] failed component has no design parameters\n", noParams ? "PASS" : "FAIL");
    return invalid && hasError && stillInvalid && noParams ? 0 : 1;
}
