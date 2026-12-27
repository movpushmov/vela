# Vela website

[Русский](https://movpushmov.dev/vela/) · [English](https://movpushmov.dev/vela/en/)

Build from the repository root with Python 3.9 or later. The pages build offline.

```sh
python3 -B tests/source.py
python3 -B site/build.py
python3 -m http.server 8000 --bind 127.0.0.1 --directory build/site
```

Open [the preview](http://127.0.0.1:8000/). To build again, choose an empty
destination with `python3 -B site/build.py --output build/preview`.
Only the generated directory belongs under the server’s `/vela/` path.
The pages use relative links and ship with their own fonts and images.

- Edit shared markup in `template.html` and the matching copy in
  `ru.json` and `en.json`. The build rejects missing or unused keys.
- The library uses the localized screenshots from `docs/`. The graph
  illustrates a one-minute report.
- The texture comparison uses two lossless WebP captures at 2560 × 1440
  from the same camera position. Both layers share the same framing.
  Drag the divider or use the arrow keys. Home shows only the enhanced
  image and End shows only the original. The three views preserve the split.
- On HTTPS, the page checks the public GitHub Releases API for a stable
  arm64 build from `movpushmov/vela`. When both formats are available, the
  main buttons download the DMG and the ZIP has its own link. Keep the ZIP
  fallback in `build.py` pinned to a verified published version for offline
  previews, disabled JavaScript and GitHub rate limits.
- The public source manifest pins the web assets separately from the macOS
  app. See [third-party notices](../THIRD_PARTY.md#website).

Before publishing, check both languages on desktop and mobile. Try the
comparison with touch and keyboard, then verify download URLs and install
instructions for both the fallback and a release with a disk image.

## Deployment

[Deploy Vela website](../.github/workflows/site.yml) runs on pushes to
`master` affecting `site/`, the documentation images used here, or the
workflow itself. A manual run redeploys the current branch tip. Neither
path creates a Vela app release.

The `vela-site` GitHub environment allows only `master`. It provides a
dedicated SSH identity in `VELA_SITE_KEY` and an independently verified
Ed25519 host key in `VELA_SITE_HOST_KEY`. The server forces an unprivileged
account to run a root-owned copy of `deploy.py receive` outside the web
root. The only accepted command is `publish-vela-v1`. No filenames, shell
commands or executable permissions come from the payload.

The receiver verifies the payload and the staged files before atomically
changing its `releases/current` symlink. The web server exposes only that
directory at `/vela/`. The workflow compares every public file with its
build over HTTPS. Test framing, failures and replacement locally with
`python3 -B tests/deploy.py`. Adding or renaming a public file also
requires updating the receiver’s file list on the server.
