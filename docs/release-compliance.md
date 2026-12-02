# Release compliance review — 2026-12-02

Status: preliminary technical review, not a legal certification. No existing
release or tag was changed.

## Findings

- High: The Windows installer embeds PawnIO_setup.exe and PawnIO modules,
  although earlier THIRD_PARTY.md described the driver as not redistributed.
  The installer downloads the latest official setup and checks its digest and
  Authenticode. Record the exact version, digest, original license and source
  location for each release; verify GPL-2.0 and LGPL-2.1 obligations and the
  scope of any driver exception. Do not assume an IOCTL exception covers
  every bundled component or redistributable.
- High: Qt DLLs/frameworks and plugins are bundled. Record exact Qt versions,
  modules and applicable GPL/LGPL and third-party notices, and make available
  corresponding source as required by the chosen license. Verify the user's
  ability to modify/replace LGPL libraries where applicable. See
  https://www.qt.io/development/open-source-lgpl-obligations.
- High: The Alpha tag resolves to
  `96eef8f387210d4157237270fe8d1cc5d5e7aebc`. LICENSE is present in that tree.
  The asset digests are available from GitHub, but the exact build revision
  and full corresponding source of each binary remain to be verified.
  The macOS release description contains size and SHA-256 placeholders.
- High: Retain source and license information for the pinned PresentMon
  revision, PawnIO modules and setup, Qt, qrcodegen, Inter font and all
  shipped libraries. ADLX must remain disabled for distributable builds.
  Verify MSVC runtime redistribution terms and exclude SDK components that
  cannot be redistributed. A repository source archive alone may not satisfy
  all obligations for downloaded and bundled components.
- Medium: README and THIRD_PARTY.md use GPL-3.0 and GPL-3.0-or-later wording.
  The copyright holder must confirm the intended grant; do not relicense
  or modify LICENSE automatically.
- Medium: Use immutable versioned tags such as v0.12.1-alpha in future releases.
  Do not move the published Alpha tag.

## Manual release verification

After merging the workflow, open Actions > Release verification > Run workflow.
The Windows and macOS jobs run the repository's installer scripts, report
the revision and SHA-256 for verification-only packages, and do not install
drivers, upload artifacts, create tags, sign with production keys or publish.

The build runs on standard public runners and uses no paid services.
Verify exact dependencies and the final package contents separately. Build
the final intended distributables locally, test installation and uninstallation,
verify signatures, and recalculate SHA-256 for those final files. A CI checksum
is not evidence that a locally produced installer is byte-identical.

Before publishing, collect corresponding source and notices, confirm exact
versions, verify redistributable licenses, test the documented platforms on
real hardware, and review the release draft. No production publication is
authorized by a successful verification job alone.

Reference: https://www.gnu.org/licenses/gpl-3.0.en.html (especially sections 4–6).

## Public launch policy

Promote the repository as an open-source alpha for source review and community
feedback, not as a production-ready or independently audited release. Do not
advertise binary downloads as install-ready until source/license, final checksum,
signature and platform checks have been completed. Keep LAN-only connections on
trusted networks. See README and SECURITY.md for contribution and reporting paths.
