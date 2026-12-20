---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
id: application-flow
title: Application flow
---

# Application flow

What happens in a build, and what the firmware does when a Raspberry Pi starts. CALM describes the parts and not the steps inside them, so this page
is kept by hand in `docs/tooling/templates/uml/application-flow.md`. The [flows](../index.md#flows) show how the parts work together.

## Build: scripts/firmware.sh

<p align="center">
  <img src="_diagrams/application-flow-1.svg" alt="Diagram 1" />
</p>

## Start: the firmware on a board

<p align="center">
  <img src="_diagrams/application-flow-2.svg" alt="Diagram 2" />
</p>
