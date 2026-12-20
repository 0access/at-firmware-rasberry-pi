---
architecture: calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: calm/url-mapping.json
id: index
title: Welcome to CALM Documentation
sidebar_position: 1
slug: /
---

# Welcome to CALM Documentation

This documentation is generated from the **CALM Architecture-as-Code** model.

## High Level Architecture
<p align="center">
  <img src="_diagrams/index-1.svg" alt="Diagram 1" />
</p>

## Nodes
- [Maintainer](nodes/maintainer.md)
- [Build system](nodes/build-system.md)
- [firmware.sh](nodes/firmware-script.md)
- [keys.sh](nodes/keys-script.md)
- [Build container](nodes/build-container.md)
- [Board definitions](nodes/board-definitions.md)
- [Pinned versions](nodes/version-pins.md)
- [Keys and certificates](nodes/keys.md)
- [Tests](nodes/tests.md)
- [GitHub Actions workflow](nodes/release-workflow.md)
- [GitHub releases](nodes/releases.md)
- [Source repositories](nodes/source-repositories.md)
- [Raspberry Pi](nodes/raspberry-pi.md)
- [Raspberry Pi boot loader](nodes/boot-loader.md)
- [UEFI firmware](nodes/uefi.md)
- [Ethernet drivers](nodes/ethernet-drivers.md)
- [TPM drivers](nodes/tpm-drivers.md)
- [Secure Boot certificates](nodes/certificate-store.md)
- [TPM 2.0 chip](nodes/tpm.md)
- [Boot server](nodes/boot-server.md)
- [EFI program](nodes/efi-program.md)
- [Local network](nodes/boot-network.md)

## Relationships
- [Build System Parts](relationships/build-system-parts.md)
- [Raspberry Pi Parts](relationships/raspberry-pi-parts.md)
- [Boot Network Members](relationships/boot-network-members.md)
- [Maintainer Builds](relationships/maintainer-builds.md)
- [Maintainer Signs](relationships/maintainer-signs.md)
- [Maintainer Tests](relationships/maintainer-tests.md)
- [Script Reads Board](relationships/script-reads-board.md)
- [Script Reads Pins](relationships/script-reads-pins.md)
- [Script Starts Container](relationships/script-starts-container.md)
- [Container Downloads Sources](relationships/container-downloads-sources.md)
- [Script Signs Image](relationships/script-signs-image.md)
- [Keys Script Uses Keys](relationships/keys-script-uses-keys.md)
- [Tests Check Build](relationships/tests-check-build.md)
- [Maintainer Merges](relationships/maintainer-merges.md)
- [Workflow Builds](relationships/workflow-builds.md)
- [Workflow Tests](relationships/workflow-tests.md)
- [Workflow Releases](relationships/workflow-releases.md)
- [Files To Server](relationships/files-to-server.md)
- [Program To Server](relationships/program-to-server.md)
- [Loader Gets Files](relationships/loader-gets-files.md)
- [Loader Starts Uefi](relationships/loader-starts-uefi.md)
- [Uefi Uses Ethernet](relationships/uefi-uses-ethernet.md)
- [Uefi Asks Address](relationships/uefi-asks-address.md)
- [Uefi Gets Program](relationships/uefi-gets-program.md)
- [Uefi Checks Certificate](relationships/uefi-checks-certificate.md)
- [Uefi Uses Tpm Driver](relationships/uefi-uses-tpm-driver.md)
- [Driver Measures](relationships/driver-measures.md)
- [Uefi Starts Program](relationships/uefi-starts-program.md)

## Flows
- [Build the firmware](flows/flow-build.md)
- [Start from the network](flows/flow-network-boot.md)
- [Only start signed software](flows/flow-secure-boot.md)
- [Only start our own firmware](flows/flow-signed-boot.md)
- [Measure what starts](flows/flow-measured-boot.md)
- [Release the firmware](flows/flow-release.md)

## Metadata
<div class="table-container">
    <table>
        <thead>
        <tr>
            <th>Key</th>
            <th>Value</th>
        </tr>
        </thead>
        <tbody>
        <tr>
            <th>Version</th>
            <td>1.0.0</td>
        </tr>
        <tr>
            <th>Calm Version</th>
            <td>1.0</td>
        </tr>
        <tr>
            <th>Use Cases</th>
            <td>docs/use-cases.md</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>docs/decisions.md</td>
        </tr>
        </tbody>
    </table>
</div>

## ADRs
- [decisions.md](decisions.md)
