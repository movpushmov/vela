# Contributing to Vela

## Project layout

- `src` contains the Teyra application, library, launch plans and UI. Keep per-game settings and personal companion selections in the user's local data.
- `native` contains the macOS host and Windows helpers. The Teyra bridge in `src/base.te` calls the native operations in `native/Platform.m`.
- `assets` contains the WebKit interface, offline report template and DXVK patch. `tools/icon.m` generates the icon.
- `locales` stores the English and Russian UI catalogs and localized macOS descriptions. Use `tr("key")` in Teyra, `L(@"key")` in Objective-C and `msg('key')` in the web views. Keep keys stable, preserve native format placeholders and treat user data as opaque. Form values and library identifiers must retain their existing meaning in every language.
- `tools/deps.py` pins upstream archives. If a version changes, verify its provenance, update [credits and notices](THIRD_PARTY.md), and check a fresh build. Keep upstream license texts intact.
- `tests` contains isolated fixtures and integration tests. Use generated data, including fictitious file names and IDs. Use Vela Lab for screenshots. Remove personal paths, accounts, logs and image metadata before sharing. The reviewed images in `docs` are pinned in `PUBLIC_IMAGES` in `tools/source.py`. Inspect both language versions before changing their checksums.

## Verification

Run these checks at the project root. The first three work with Python alone.

~~~sh
python3 -B tools/source.py --check
python3 -B tools/locales.py
python3 -B tests/source.py
./build.sh release
./tools/test.sh --ui
~~~

The release build uses the pinned compiler by default. Rebuild after editing Teyra sources, since the lab uses the most recent compiled launcher. The background UI suite includes changes to the macOS language order, explicit overrides, switching back to automatic selection and checks for unchanged library data.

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
