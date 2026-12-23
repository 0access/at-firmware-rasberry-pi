---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
node-id: boot-server
id: "boot-server"
title: "Boot server"
---

# Boot server

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>boot-server</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Boot server</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>DHCP, TFTP and HTTP in your network, for example Smee of at-infra-cluster-bootstrap. Gives the firmware files and the EFI program.</td>
        </tr>
        <tr>
            <th>Node Type</th>
            <td>system</td>
        </tr>
        </tbody>
    </table>
</div>

## Interfaces
<div class="table-container">
    <table>
        <thead>
        <tr>
            <th>Unique Id</th>
            <th>Host</th>
            <th>Port</th>
        </tr>
        </thead>
        <tbody>
        <tr>
            <td>boot-server-dhcp</td>
            <td></td>
            <td>67</td>
        </tr>
        <tr>
            <td>boot-server-tftp</td>
            <td></td>
            <td>69</td>
        </tr>
        </tbody>
    </table>
</div>

## Related Nodes
<p align="center">
  <img src="_diagrams/boot-server-1.svg" alt="Diagram 1" />
</p>

## Controls
_No controls defined._

## Metadata
<p class="empty-message">No metadata defined.</p>
