---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
flow-id: flow-signed-boot
id: "flow-signed-boot"
title: "Only start our own firmware"
---

# Only start our own firmware

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>flow-signed-boot</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Only start our own firmware</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>The boot loader of a Raspberry Pi 4 or 5 checks the firmware itself.</td>
        </tr>
        </tbody>
    </table>
</div>

## Sequence Diagram
<p align="center">
  <img src="_diagrams/flow-signed-boot-1.svg" alt="Diagram 1" />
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
            <td>UC-10</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>ADR-7</td>
        </tr>
        </tbody>
    </table>
</div>
