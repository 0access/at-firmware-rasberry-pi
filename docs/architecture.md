# Architecture

How at-firmware-raspberry-pi is made up, and how it is used. The model is in [FINOS CALM](https://calm.finos.org) (Common
Architecture Language Model, 1.0): one JSON file,
[at-firmware-raspberry-pi.architecture.json](calm/at-firmware-raspberry-pi.architecture.json), from which a program makes all
pages and diagrams.

Start at [index.md](index.md), which has a page for every part, connection and flow. The [use cases](use-cases.md) say what
it has to do, and the [decisions](decisions.md) why it is like this.

![Architecture](_diagrams/index-1.svg)

## Flows

How it is used, step by step.

| Flow | What happens | Use cases | Decisions |
| --- | --- | --- | --- |
| [Build the firmware](flows/flow-build.md) | From a board name to a zip file that is tested. | UC-1, UC-12, UC-13 | ADR-1, ADR-2, ADR-3 |
| [Start from the network](flows/flow-network-boot.md) | A Raspberry Pi without storage starts a program from the network. | UC-2, UC-3, UC-5 | ADR-4, ADR-6 |
| [Only start signed software](flows/flow-secure-boot.md) | A program starts when a trusted certificate is above its signature. | UC-6, UC-7, UC-8, UC-9 | ADR-7, ADR-8, ADR-9 |
| [Only start our own firmware](flows/flow-signed-boot.md) | The boot loader of a Raspberry Pi 4 or 5 checks the firmware itself. | UC-10 | ADR-7 |
| [Measure what starts](flows/flow-measured-boot.md) | The TPM shows which software started, so that a disk key can depend on it. | UC-11 | ADR-11 |
| [Release the firmware](flows/flow-release.md) | A merge to main becomes a tag and a release with tested files. | UC-16 | ADR-13, ADR-15 |

### Build the firmware

![Build the firmware](flows/_diagrams/flow-build-1.svg)

### Start from the network

![Start from the network](flows/_diagrams/flow-network-boot-1.svg)

### Only start signed software

![Only start signed software](flows/_diagrams/flow-secure-boot-1.svg)

### Only start our own firmware

![Only start our own firmware](flows/_diagrams/flow-signed-boot-1.svg)

### Measure what starts

![Measure what starts](flows/_diagrams/flow-measured-boot-1.svg)

### Release the firmware

![Release the firmware](flows/_diagrams/flow-release-1.svg)

## Application flow

What happens inside the parts, with the choices that are made. See [the page](uml/application-flow.md).

### Build: scripts/firmware.sh

![Build: scripts/firmware.sh](uml/_diagrams/application-flow-1.svg)

### Start: the firmware on a board

![Start: the firmware on a board](uml/_diagrams/application-flow-2.svg)

## Controls

What keeps it safe. The model has the settings of each control, and [calm/controls](calm/controls) what they have to look like.

| Control | What it does | Decision |
| --- | --- | --- |
| `secure-boot` | UEFI only starts programs that are signed below a certificate in db. | ADR-7 |
| `signed-boot` | The Raspberry Pi 4 and 5 only load firmware that is signed with our key, after the owner put that key in the EEPROM. | ADR-7 |
| `measured-boot` | The firmware, its settings and every program that it starts are measured in the TPM. | ADR-11 |
| `private-keys` | No private key is in Git, in a container image or in the firmware. | ADR-7 |
| `pinned-sources` | Every source is pinned to a commit or digest, and listed with its licence in the result. | ADR-2 |

## Change it

Never change a generated page. Change the source, and make the pages again:

```sh
task calm:validate   # check the model
task calm:docs       # check it, and make the pages and diagrams; seconds, the first time a minute
task hooks           # once: do that by itself when a commit changes the model
```

You need Docker and Python 3. The first time, it downloads the CALM CLI and a browser that draws the diagrams.
`tests/unit.sh` fails when the pages are older than the model, and needs no Docker for that.

| In `docs/` | What it is | |
| --- | --- | --- |
| [calm/](calm) | the model, and a file per control | source |
| [tooling/templates/uml/](tooling/templates/uml) | the application flow, in Mermaid: CALM cannot describe that | source |
| `architecture.md` | this page; a check compares its flows and controls with the model | source |
| [tooling/](tooling) | the scripts | source |
| [index.md](index.md), `nodes/`, `relationships/`, `flows/`, `uml/`, `_diagrams/` | a page with its diagram for everything in the model | generated |

| Script | What it does |
| --- | --- |
| `validate.sh` | `check_calm.py`, then `calm validate --strict`: the schemas of CALM and of our controls |
| `check_calm.py` | every reference exists, also those to use cases and decisions; the pages belong to the model |
| `generate.sh` | `validate.sh`, then `calm docify`, then `postprocess.py` |
| `postprocess.py` | puts the pages in `docs/`, removes old ones, and gives the same files for the same model |
| `calm-cli.sh` | runs the CALM CLI in a container without network, with the versions in `calm-cli.Containerfile` |
