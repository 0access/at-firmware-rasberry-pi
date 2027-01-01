---
id: application-flow
title: Application flow
---

# Application flow

What happens in a build, and what the firmware does when a Raspberry Pi starts. CALM describes the parts and not the steps inside them, so this page
is kept by hand in `docs/tooling/templates/uml/application-flow.md`. The [flows](../index.md#flows) show how the parts work together.

## Build: scripts/firmware.sh

```mermaid
---
config:
  handDrawnSeed: 1
---
flowchart TB
  a(["firmware.sh build board options"]) --> b["Read .env, versions.env and board.env"]
  b --> c{"Known board and options, and valid certificates?"}
  c -->|no| x(["Stop with a message"])
  c -->|yes| n{"Custom boot logo?"}
  n -->|no| d
  n -->|yes| o["Make it 600 x 400 and 256 colours, if it is more"]
  o --> p{"Could it be converted?"}
  p -->|no| x
  p -->|yes| d["Download the pinned sources"]
  d --> e["Add patches, drivers, settings, ECDSA and ML-DSA"]
  e --> f{"Found every place to change?"}
  f -->|no| x
  f -->|yes| g["Compile TF-A (Raspberry Pi 5) and EDK2"]
  g --> h{"secure-boot?"}
  h -->|yes| i["Put the certificates in RPI_EFI.fd"] --> j
  h -->|no| j{"signed-boot?"}
  j -->|yes| k["Make boot.img, and sign it outside the container"] --> l
  j -->|no| l(["Zip file, licences and firmware.json"])
```

## Start: the firmware on a board

```mermaid
---
config:
  handDrawnSeed: 1
---
flowchart TB
  a(["Power on"]) --> b["The boot loader of the Raspberry Pi loads the files"]
  b --> c["TF-A, then UEFI"]
  c --> d["Find all devices, remove the boot options of another board, and sort the rest like BOOT_ORDER"]
  d --> e{"A key pressed?"}
  e -->|Esc| m["Setup screen"]
  e -->|no| f["Next boot option: in the order of BOOT_ORDER"]
  f --> g{"Found a program?"}
  g -->|no| h{"More options?"}
  h -->|yes| f
  h -->|no| d
  g -->|yes| i{"Secure Boot on?"}
  i -->|yes| j{"Signed below a certificate in db?"}
  j -->|no| f
  j -->|yes| k["Measure it in the TPM, if there is one"]
  i -->|no| k
  k --> l(["Start the program"])
```
