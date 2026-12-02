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

## Release manifest and draft

Build the installers locally following the Windows/macOS packaging guides.
From the directory containing the selected final distributable installers
and any required license or corresponding-source archives, run:

```sh
python /path/to/fusion-monitor-cpp/tools/prepare_release_manifest.py <asset1> <asset2>
```

The helper creates `SHA256SUMS.txt` and refuses to overwrite an existing
manifest. Regenerate it only after verifying that the chosen assets are final.

After verifying CI, exact source tag, GPL compliance (including Qt and all
redistributed PawnIO components), installation and platform compatibility,
use an authenticated GitHub CLI to create a **draft** from an existing tag.
Replace the placeholders with actual filenames and the exact tag:

```sh
gh release create <tag> <asset1> <asset2> SHA256SUMS.txt --repo marcos-henrique-tech/fusion-monitor-cpp --verify-tag --draft --generate-notes
```

For an alpha or beta release, also pass `--prerelease`. Review generated
notes, signatures, assets, license notices, source availability and
checksums before publishing. Disclose unsigned/ad hoc/not notarized
installers accurately. The `.github/release.yml` configuration categorizes
generated release notes.

No CI workflow creates tags, uploads installers, uses signing secrets or
publishes releases automatically. Desktop packaging and third-party
redistribution must be reviewed before enabling automated publishing.
