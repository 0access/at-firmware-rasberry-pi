---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
flow-id: flow-secure-boot
id: "flow-secure-boot"
title: "Only start signed software"
---

# Only start signed software

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>flow-secure-boot</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Only start signed software</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>A program starts when a trusted certificate is above its signature.</td>
        </tr>
        </tbody>
    </table>
</div>

## Sequence Diagram
<p align="center">
  <img src="_diagrams/flow-secure-boot-1.svg" alt="Diagram 1" />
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
            <td>UC-6, UC-7, UC-8, UC-9</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>ADR-7, ADR-8, ADR-9</td>
        </tr>
        </tbody>
    </table>
</div>
