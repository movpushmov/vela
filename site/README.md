# Vela website

[Русский](https://movpushmov.dev/vela/) · [English](https://movpushmov.dev/vela/en/)

Build from the repository root with Python 3.9 or later. No package manager,
network access, app build or credentials are needed.

```sh
python3 -B tests/source.py
python3 -B site/build.py
python3 -m http.server 8000 --bind 127.0.0.1 --directory build/site
```

Open [the preview](http://127.0.0.1:8000/). For another build, pass an empty
destination, for example `python3 -B site/build.py --output build/preview`.
Deploy **only the generated directory** under the server's `/vela/` path.
The pages use relative links and ship with their own fonts and images.

- Edit the shared markup in `template.html` and the matching copy in
  `ru.json` and `en.json`. The build rejects missing or unused keys.
- The example games, covers, overlay and frame-time series are illustrative.
  The slider models the upper budget of one adaptive insertion per pair at
  144 Hz. It is not a measurement. The demo never launches a game.
- On HTTPS, the page checks the public GitHub Releases API for a newer
  non-prerelease macOS arm64 ZIP. Only a versioned asset from
  `movpushmov/vela` is accepted. Keep the fallback in `build.py` pinned
  to a verified published version. The experimental MetalFX build is separate.
- The launcher does not bundle the web assets. The public source manifest pins
  their checksums. See [third-party notices](../THIRD_PARTY.md#website).

Before publishing, try both languages and the compact phone layout. Switch
sources and favorites, change one profile, open the preview and return,
inspect a sample frame, try the slider at both ends and check the ZIP link.
