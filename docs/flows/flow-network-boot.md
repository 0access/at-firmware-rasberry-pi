---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
flow-id: flow-network-boot
id: "flow-network-boot"
title: "Start from the network"
---

# Start from the network

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>flow-network-boot</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Start from the network</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>A Raspberry Pi starts a program from the network, by default before it looks at its disks.</td>
        </tr>
        </tbody>
    </table>
</div>

## Sequence Diagram
<p align="center">
  <img src="_diagrams/flow-network-boot-1.svg" alt="Diagram 1" />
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
            <td>UC-2, UC-3, UC-5, UC-21</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>ADR-4, ADR-6, ADR-20</td>
        </tr>
        </tbody>
    </table>
</div>
