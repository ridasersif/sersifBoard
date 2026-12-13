# Releases — Sersif Board

**Copyright © 2026 Rida Sersif — Sersif Académie (`sersifacademie`). Proprietary & Closed-Source — All Rights Reserved.**

## Versioning

Every release of **Sersif Board** is tagged with a unique incrementing semantic version (`MAJOR.MINOR.PATCH`).

### Main Version

Sersif Board uses `MAJOR.MINOR.PATCH`:

```
[0-9]+\.[0-9]+\.[0-9]+
```

- **Major** bump: high-impact architectural or default file-format changes.
- **Minor** bump: new user-facing features (such as studio themes, PDF Dock capabilities, or `.srb` format extensions).
- **Patch** bump: bug fixes, stability improvements, and small refinements.

### Version Suffix

An optional suffix starting with `+` (newer than base) or `~` (pre-release before base) may follow the main version (e.g., `1.0.0` for the official Sersif Board V1.0.0 release, `+dev` on development branches, or `~dev` while preparing a release).

## Branching Strategy

- `main` / `master`: primary development branch hosting the latest state of Sersif Board.
- `release-*`: stabilization branches for preparing a release (bug fixes only).
- `hotfix-*`: branches originating from a released tag for urgent fixes.
- `feature-*` / `bugfix-*`: short-lived branches for features and bug fixes.

## Release Helper Script

Version updates across project metadata can be assisted by `scripts/release_helper.sh`:

- `scripts/release_helper.sh prepare <version>` — prepares a release branch and updates version strings with `~dev`.
- `scripts/release_helper.sh publish` — removes `~dev` and prepares release changelog entries.

## Release Checklist

* [ ] Verify clean builds on all target platforms (Windows MSYS2 UCRT64, Linux, macOS).
* [ ] Run the full test suite (`ctest --output-on-failure`) and confirm 100% pass rate, including `.srb` and `.srbt` format tests.
* [ ] Update `CHANGELOG.md` and `debian/changelog` with the Sersif Board release notes.
* [ ] Verify `LICENSE`, `AUTHORS`, `copyright.txt`, and `debian/copyright` remain accurate and aligned with Rida Sersif / Sersif Académie Closed-Source attribution.
* [ ] Build and smoke-test release installers/packages (`SersifBoard-setup.exe` + portable `dist/`, `.deb`/AppImage, `SersifBoard.app`).
* [ ] Tag and publish the release once all artifacts pass verification.
