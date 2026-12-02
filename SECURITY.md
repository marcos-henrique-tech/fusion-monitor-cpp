# Security Policy

## Supported versions

NyFusion is in alpha. Security fixes are prioritized for the latest available version and the current development branch on a best-effort basis. Older alpha versions may not receive backports. There is no guaranteed response or patch timeline.

## Reporting a vulnerability

Do not open a public issue, pull request or discussion containing vulnerability details, exploits, credentials or private logs.

Use [GitHub private vulnerability reporting](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/security/advisories/new) if the feature is enabled. If it is unavailable, contact the maintainer privately through a contact method listed on the [maintainer profile](https://github.com/marcos-henrique-tech) and request a private channel before sharing details.

Include the affected version/commit, platform, impact, reproduction steps, and sanitized evidence. For issues involving the LAN protocol, identify both desktop and mobile versions. Redact PINs, QR contents, tokens, device identifiers and private network information. Give maintainers a reasonable opportunity to investigate and coordinate disclosure.

## Deployment guidance

Use the LAN monitoring and pairing features only on trusted networks. Do not expose the telemetry service directly to the public Internet. Keep the application and OS up to date. Check the release notes and published checksums before installing.
