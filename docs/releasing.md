# Release checklist

This guide is a manual release process; it does not enable automatic publishing.

- Confirm the release scope, semantic version and alpha/beta/stable status.
- Review the changes since the previous release; document fixes, features, breaking changes and limitations.
- Run relevant CI checks and the documented manual platform tests.
- Check compatibility with the [companion repository](https://github.com/marcos-henrique-tech/FusionMonitorApp) and shared LAN protocol.
- Keep CMake/UI/installer version information consistent; test installation, upgrade, uninstallation, telemetry and permission behavior on each advertised platform. Keep ADLX disabled in distributable builds.
- Review dependency licenses and preserve notices; provide corresponding source and build instructions for distributed GPL binaries in accordance with LICENSE.
- Build the intended artifacts from the exact release revision. Verify signatures when available, generate SHA-256 checksums and disclose unsigned or unnotarized artifacts.
- Create a version tag and draft a GitHub release pointing to that revision. Mark alpha/beta builds as prereleases.
- Verify assets, checksums, source links, platform support and notes before publishing. Do not claim untested platforms as supported.
