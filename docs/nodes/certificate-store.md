---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
node-id: certificate-store
id: "certificate-store"
title: "Secure Boot certificates"
---

# Secure Boot certificates

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>certificate-store</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>Secure Boot certificates</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>PK, KEK and db: which keys are trusted. RSA, ECDSA, or ML-DSA-87 for a CA.</td>
        </tr>
        <tr>
            <th>Node Type</th>
            <td>data-asset</td>
        </tr>
        </tbody>
    </table>
</div>

## Interfaces
<p class="empty-message">No interfaces defined.</p>

## Related Nodes
<p align="center">
  <img src="_diagrams/certificate-store-1.svg" alt="Diagram 1" />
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
            <td>builder/secure.sh</td>
        </tr>
        </tbody>
    </table>
</div>
