# ──────────────────────────────────────────────────────────────────────────
# Dependencies.cmake — Dynette's pinned dependencies.
#
# Included after project() by the root CMakeLists.txt. Resolution (sibling
# clone next to this repo, or the pinned commit fetched into build/_deps) is
# FxmeDeps.cmake's; -DFXME_USE_SIBLINGS=OFF forces the pins (CI, releases).
# ──────────────────────────────────────────────────────────────────────────

include_guard(GLOBAL)
include(${CMAKE_CURRENT_LIST_DIR}/FxmeDeps.cmake)

fxme_dependency(JUCE https://github.com/juce-framework/JUCE 9.0.5 SHALLOW)
fxme_dependency(FxmeTools https://github.com/odoare/FxmeTools
    3fc3820d066d722a989e059f82c45b9bd9bab2ee)

add_subdirectory(${JUCE_DIR} JUCE)

# Registers the `FxmeTools` JUCE module and FxmeCore, its JUCE-free half.
include(${FXMETOOLS_DIR}/cmake/FxmeTools.cmake)
