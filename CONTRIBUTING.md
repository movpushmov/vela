# Contributing to Vela

## Project layout

- `src` contains the Teyra application, library, launch plans and UI. Keep per-game settings and personal companion selections in the user's local data.
- `native` contains the macOS host and Windows helpers. The Teyra bridge in `src/base.te` calls the native operations in `native/Platform.m`.
- `assets` contains the WebKit interface, offline report template and DXVK patch. `tools/icon.m` generates the icon.
- `locales` stores the English and Russian UI catalogs and localized macOS descriptions. Use `tr("key")` in Teyra, `L(@"key")` in Objective-C and `msg('key')` in the web views. Keep keys stable, preserve native format placeholders and treat user data as opaque. Form values and library identifiers must retain their existing meaning in every language.
- `tools/deps.py` pins upstream archives. If a version changes, verify its provenance, update [credits and notices](THIRD_PARTY.md), and check a fresh build. Keep upstream license texts intact.
- `tests` contains isolated fixtures and integration tests. Use generated data, including fictitious file names and IDs. Use Vela Lab for screenshots. Remove personal paths, accounts, logs and image metadata before sharing. The reviewed images in `docs` are pinned in `PUBLIC_IMAGES` in `tools/source.py`. Inspect both language versions before changing their checksums.

The [website workflow](.github/workflows/site.yml) deploys the static output of [site/](site/README.md) independently of app releases. Never place deployment credentials in the site or source archive.

## Verification

Run these checks at the project root. The first four work with Python alone.

~~~sh
python3 -B tools/source.py --check
python3 -B tools/locales.py
python3 -B tests/source.py
python3 -B tests/releases.py
./build.sh release
./tools/test.sh --ui
~~~

Local builds pick up the installed Teyra SDK. To reproduce the CI toolchain locally, use `CI=1 ./build.sh release` with `TEYRA` unset. Rebuild after editing Teyra sources, since the lab uses the most recent compiled launcher. The background UI suite includes changes to the macOS language order, explicit overrides, switching back to automatic selection and checks for unchanged library data.

For changes to Wine or the Windows helpers, also run `./tools/test.sh`. This may open windows. Optional tests below exercise native dialogs and opening a folder in the macOS file manager. Run them locally after the main suite.

~~~sh
./tools/test-picker.sh
python3 tests/dialogs.py --live
python3 tests/dialogs.py --live --win32
python3 tests/dialogs.py --live --staging
python3 tests/dialogs.py --live --follow
python3 tests/folders.py
python3 tests/folders.py --follow --win32
python3 tests/folders.py --follow --staging
python3 tests/folders.py --follow --store --one
./tools/test-folder.sh
~~~

## Preparing a source release

Update the explicit file list in `tools/source.py` when adding a public file. Inspect the staged diff and any history you intend to publish. The checks cover the current files and optional Git index. They cannot certify the contents of earlier commits.

~~~sh
git diff --cached --check
python3 -B tools/source.py --check --index
python3 -B tools/source.py build/Vela-source.zip
shasum -a 256 build/Vela-source.zip
~~~

Use `--strict` in a clean source tree to reject extra files, including build output. The ZIP writer accepts regular files from the manifest, uses fixed timestamps and permissions, and reads every entry back. Keep the signed app, caches, prefixes, logs and local compatibility catalogs outside the public source release.

## Publishing

1. Review the changes on `master` and the [distribution notes](THIRD_PARTY.md#distribution-scope).
2. Open [Release Vela](https://github.com/movpushmov/vela/actions/workflows/release.yml) and choose **Run workflow** on `master`. Use **test** first. The check builds from the source ZIP, tests the UI, extracts the app ZIP and mounts the DMG read-only. It compares both apps to the signed build, checks the Applications link and runs the self-test on each copy. It signs the appcast and ZIP and checks both against the public key in `Info.plist`. The summary includes checksums. No release assets, drafts or tags are created in test mode.
3. Review the summary, then run **publish** on the same commit. Leave **version** empty for the source version on the first release and the next patch thereafter. A newer source version takes precedence. You can also specify a newer stable version such as `2.9.0`. The release process stamps the source ZIP and build together, leaving the branch unchanged.
4. Check the [latest release](https://github.com/movpushmov/vela/releases/latest) and use **Vela → Check for Updates…** on a previous updater-enabled build. A release includes the installer DMG, app ZIP, matching Vela source ZIP, Mach9 source references, signed `appcast.xml` and `SHA256SUMS`.

Only the publishing job receives repository write access. It verifies the files after transfer, uploads them to a draft, checks the GitHub asset digests and marks the verified release as latest. A failed upload can leave an unpublished draft. Inspect that draft before retrying. Never overwrite a published version or replace the signed files. If a build needs a fix, issue a higher version.

### Update signing

The official workflow reads the repository Actions secret `VELA_SPARKLE_KEY` only in the signing step. This is the private Ed25519 key exported by Sparkle's `generate_keys`. Keep the original in Keychain and protect a separate backup. Never put the key in a checkout, build artifact, log or command argument. Only sign trusted, reviewed source. Losing this key can prevent users from receiving updates.

Forks need their own key pair, bundle identifier, repository URLs and workflow guards. Use the pinned [Sparkle tools](https://sparkle-project.org/documentation/publishing/) and set `SUPublicEDKey` to the matching public key. The app requires a signed feed and verifies the update before extraction. Sparkle signing is separate from Apple Developer ID signing and notarization. These builds use ad hoc code signing.
