---
architecture: ../calm/at-firmware-raspberry-pi.architecture.json
url-to-local-file-mapping: ../calm/url-mapping.json
node-id: release-workflow
id: "release-workflow"
title: "GitHub Actions workflow"
---

# GitHub Actions workflow

## Details
<div class="table-container">
    <table>
        <tbody>
        <tr>
            <th>Unique Id</th>
            <td>release-workflow</td>
        </tr>
        <tr>
            <th>Name</th>
            <td>GitHub Actions workflow</td>
        </tr>
        <tr>
            <th>Description</th>
            <td>Checks, builds and tests every change. After a merge to main it also makes a release.</td>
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
  <img src="_diagrams/release-workflow-1.svg" alt="Diagram 1" />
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
            <td>.github/workflows/build.yml, scripts/version.sh</td>
        </tr>
        </tbody>
    </table>
</div>
