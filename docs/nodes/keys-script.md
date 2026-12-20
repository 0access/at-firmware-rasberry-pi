---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
node-id: keys-script
id: "keys-script"
title: "keys.sh"
---

# keys.sh

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>keys-script</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>keys.sh</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>Makes RSA or ECDSA keys, and signs EFI programs. Refuses a certificate that the firmware would not accept.</td>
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
  <img src="_diagrams/keys-script-1.svg" alt="Diagram 1" />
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
            <td>scripts/keys.sh, tests/sign-inside.sh</td>
        </tr>
        </tbody>
    </table>
</div>
