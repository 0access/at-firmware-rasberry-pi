---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
flow-id: flow-release
id: "flow-release"
title: "Release the firmware"
---

# Release the firmware

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>flow-release</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Release the firmware</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>A merge to main becomes a tag and a release with tested files.</td>
        </tr>
        </tbody>
    </table>
</div>

## Sequence Diagram
<p align="center">
  <img src="_diagrams/flow-release-1.svg" alt="Diagram 1" />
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
            <td>UC-16</td>
        </tr>
        <tr>
            <th>Decisions</th>
            <td>ADR-13, ADR-15</td>
        </tr>
        </tbody>
    </table>
</div>
