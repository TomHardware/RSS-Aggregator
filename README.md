# RSS Aggregator

**Current version: 2.2.1** · A local RSS reader with a C core and a TypeScript + CSS interface.

Repository: <https://github.com/TomHardware/RSS-Aggregator>
Landing page: **<https://tomhardware.github.io/RSS-Aggregator/>**

## Architecture

- **C core** — feed fetching (WinHTTP), TSV storage, OPML, and a loopback-only HTTP service.
- **TypeScript + CSS interface** — compiled to a single bundle, served from `ui/`.
- **Desktop shell** — the C launcher opens the interface in an Edge app window; no browser chrome
  and no public port. Only `127.0.0.1` is bound and every API call needs a per-session token.
- **AI summaries** — the C core proxies OpenAI-compatible `chat/completions` calls, so the API key
  never reaches the browser.

## Features

- Three views (All / Unread / Bookmarked), instant search, keyboard navigation.
- Article stream and reading pane in one window, with unread dots and bookmark stars.
- **AI summary card** — one click generates three bullet points, streamed over SSE as they are produced.
- **Per-article summary cache** — results persist in `data/summaries.tsv` and replay instantly.
- **WebView2 window** — the interface is hosted directly in a native window, with no outer browser process.
- Add feeds, refresh in the background, import and export OPML.
- Check-for-updates entry pointing at the GitHub repository.

## Build

```powershell
python build_ui.py      # TypeScript + CSS -> ui/app.js (esbuild)
python build_c.py       # C core: rssagg.exe / rssagg-cli.exe / rssagg-native.exe
```

`build_ui.py` looks for `esbuild.exe` in `tools/esbuild/`, the workspace `_tools/` folder, or PATH.
`build_c.py` auto-detects `zig cc`, GCC/Clang and MSVC.

## Run

```powershell
.\rssagg.exe
```

On first launch the app creates `data/` and opens the interface in an Edge app window. Command-line
mode is available with `rssagg.exe --headless --port 8080` (prints the tokenised URL).

## AI configuration

```yaml
ai:
  enabled: true
  base_url: "https://api.openai.com/v1"   # any OpenAI-compatible endpoint
  api_key: "sk-..."
  model: "gpt-4o-mini"
```

The request uses the OpenAI chat format (`model` + `messages`) and reads
`choices[0].message.content`. Without a key the AI card shows how to configure it and the rest of
the app keeps working.

## Tests

```powershell
python run_tests_c.py
```

Runs C unit tests (45 checks), CLI self-check with an OPML round-trip, a native-UI smoke test, and
an end-to-end UI/AI suite that starts a mock OpenAI server, drives the real interface with a
headless browser, clicks **生成总结** and asserts the summary appears. Artefacts go to
`_test-artifacts/` outside the project.

## Layout

```
src/            C sources (server, AI proxy, store, fetch, opml, crypto, update, util, CLI)
ui/             index.html, app.ts, style.css (app.js is generated)
build_ui.py     TypeScript build (esbuild)
build_c.py      C build (three targets)
run_tests_c.py  Test entry point (artefacts outside the project)
config.yaml     Runtime configuration
```
