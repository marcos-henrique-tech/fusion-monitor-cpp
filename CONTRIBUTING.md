# Contributing to NyFusion Monitor

Thank you for helping improve NyFusion. Contributions, bug reports and documentation in English or Brazilian Portuguese are welcome. This repository is in alpha; compatibility and reproducibility matter more than feature volume.

## Getting started

1. Search open issues and discuss major changes before implementation.
2. Fork the repository and create a focused branch from `main`, for example `fix/pairing-timeout` or `docs/build-guide`.
3. Follow the [README](README.md) and existing architectural conventions. Keep unrelated refactors out of the same pull request.
4. Follow the README for Qt 6.12.1, CMake and platform prerequisites. On macOS use `cmake --preset macos-release` and `cmake --build --preset macos-release`. On Windows use MSVC x64 and the documented CMake/build procedure. Check affected providers, permissions, sensor availability and performance on real hardware. Keep ADLX disabled in redistributable builds.
5. Open a pull request against `main` with the provided template, linking the issue and any companion-project change.
6. Address review feedback. Maintainers decide when changes are ready to merge.

## Commits

Follow [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/):

```text
feat(protocol): add negotiated capability
fix(sensors): handle unavailable metrics
docs: clarify local build steps
```

Use `type(scope): summary` or `type: summary`; the scope is optional. Types: feat, fix, docs, style, refactor, perf, test, build, ci, chore and revert. Use an imperative summary; explain motivation in the body when needed. For breaking changes add `!` and a `BREAKING CHANGE:` footer with migration details. PR titles should follow the same convention.

To activate the repository's optional commit template in your local clone:

```bash
git config --local commit.template .gitmessage
```

This setting is local to your clone; GitHub does not automatically apply it to commits.

## Architecture and compatibility

Keep the core/domain independent from OS-specific infrastructure. Follow the existing C++20/Qt 6 architecture, provider abstractions and platform guards. See [the protocol specification](docs/mobile-protocol.md) and [third-party notices](THIRD_PARTY.md). Coordinate changes to the shared LAN protocol with the [companion repository](https://github.com/marcos-henrique-tech/FusionMonitorApp); test old/new client-server combinations when changing the protocol. Never replace unavailable sensor values with misleading zeros. Provide relevant regression evidence; CI cannot validate physical hardware or every supported device.

## License and conduct

By submitting a contribution, you confirm that you have the right to provide it under the existing license of this repository. See [LICENSE](LICENSE). Preserve copyright and license notices, document new third-party dependencies and confirm compatibility before including or distributing them. No copyright assignment is required by this guide.

Follow the [Code of Conduct](CODE_OF_CONDUCT.md). Report vulnerabilities according to [SECURITY.md](SECURITY.md), not in public issues or pull requests.
