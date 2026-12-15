# Licensing

Flyball is a JUCE plugin built on
[FxmeTools](https://github.com/odoare/FxmeTools), and follows its terms: the
JUCE-free part and the JUCE part are under different licences. Each source
file states its own in its header, as an SPDX identifier.

```
Source/dsp/, tests/   LGPL-3.0-or-later
everything else       AGPL-3.0-or-later, or commercial terms from the author
```

## The plugin: AGPL-3.0-or-later, or commercial

The processor, the editor and the rest of the plugin compile against JUCE and
FxmeTools' JUCE module. Like them, they are dual-licensed:

    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial

- **Under the AGPLv3** (full text in [LICENSE](LICENSE)): use, modify and
  distribute freely, provided the complete corresponding source is offered
  under the same licence. The published builds (VST3, AU, CLAP and standalone)
  are distributed under these terms.
- **Under commercial terms** from the author, for those holding a commercial
  JUCE licence who do not wish to release under the AGPL. Contact via
  [github.com/odoare](https://github.com/odoare) or www.fx-mechanics.com. A
  commercial grant covers this code only: JUCE is licensed separately, by Raw
  Material Software.

## The equalizer engine: LGPL-3.0-or-later

The bands and the engine (`Source/dsp/`) and their tests (`tests/`) use neither
JUCE nor FxmeTools' JUCE module, only FxmeTools' JUCE-free core, which is also
LGPL-3.0-or-later. They can be reused without JUCE under the LGPL alone.

    SPDX-License-Identifier: LGPL-3.0-or-later

Full text in [LICENSE.LGPL](LICENSE.LGPL). The LGPLv3 is written as additional
permissions on top of the GPLv3, so [LICENSE.LGPL.GPL](LICENSE.LGPL.GPL)
carries the GPLv3 text it incorporates; the two are read together.

## Third-party code

None of it is in this repository: CMake fetches it, or uses a local clone.

- JUCE: AGPLv3 or the commercial JUCE licence. It bundles the VST3 SDK (MIT,
  Steinberg) and other libraries listed in its `JUCE.spdx.json`.
- clap-juce-extensions, clap and clap-helpers, for the CLAP build: MIT.
- FxmeTools: see its own `LICENSE.md`.

---

Copyright (c) 2026 Olivier Doaré.
