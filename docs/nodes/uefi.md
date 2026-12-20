---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
node-id: uefi
id: "uefi"
title: "UEFI firmware"
---

# UEFI firmware

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>uefi</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>UEFI firmware</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>TF-A and EDK2, in RPI_EFI.fd. Finds the devices, and starts an EFI program from a disk or the network.</td>
        </tr>
        <tr>
            <th>Node Type</th>
            <td>component</td>
        </tr>
        </tbody>
    </table>
</div>

## Interfaces
<p class="empty-message">No interfaces defined.</p>

## Related Nodes
<p align="center">
  <img src="_diagrams/uefi-1.svg" alt="Diagram 1" />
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
            <th>Source</th>
            <td>builder/configure.py, builder/patches</td>
        </tr>
        </tbody>
    </table>
</div>
