---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
flow-id: flow-measured-boot
id: "flow-measured-boot"
title: "Measure what starts"
---

# Measure what starts

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>flow-measured-boot</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Measure what starts</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>The TPM shows which software started, so that a disk key can depend on it.</td>
        </tr>
        </tbody>
    </table>
</div>

## Sequence Diagram
<p align="center">
  <img src="_diagrams/flow-measured-boot-1.svg" alt="Diagram 1" />
</p>

## Controls
_No controls defined._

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
            <th>Use Cases</th>
            <td>UC-11</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>ADR-11</td>
        </tr>
        </tbody>
    </table>
</div>
