# Hearth

<p align="left">
  <img src="pkgbuild/hearth.svg" alt="Hearth icon" width="48" />
</p>

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C.svg)](https://isocpp.org/)
[![Qt Quick](https://img.shields.io/badge/UI-Qt%20Quick-41CD52.svg)](https://www.qt.io/)
[![Omarchy](https://img.shields.io/badge/Desktop-Omarchy%20Linux-7C3AED.svg)](https://omarchy.org/)

Native Omarchy local LLM persona & interactive storytelling studio built with C++17 and Qt Quick.

## Features

- **Direct LLM Backends**: Streaming chat with Ollama, llama.cpp, OpenAI, OpenRouter, Anthropic Claude, and Google Gemini.
- **Character Cards (v2/v3)**: Native PNG (`chara`/`ccv3` `tEXt` chunks) and JSON import/export, plus 1-click bulk import from SillyTavern (`characters`, `chats`, `worlds`, `OpenAI Settings`).
- **Swipes & Branching**: Regenerate replies into swipes (`‹ 1/3 ›`), edit any message inline, or fork a conversation branch from any message.
- **World Info / Lorebooks**: Keyword and `/regex/i` matching with scan depth, insertion order, and token budget.
- **Local Vector Memory (RAG)**: Automatic semantic indexing and recall per character/group, using remote embeddings or a fast built-in local embedding fallback.
- **Group Chats**: Multi-character rooms with `round_robin`, `natural` (mention-triggered), and `manual` turn modes.
- **Voice & Image Generation**: TTS (`espeak-ng`, `spd-say`, or OpenAI `/v1/audio/speech`), STT (`ffmpeg` + `whisper-cli` or OpenAI), and `/imagine` scene generation via OVMS, ComfyUI, or OpenAI.
- **Omarchy Integration**: Follows `colors.toml` accent/surfaces, Hyprland window rounding, and `~/.config/omarchy/language` live.

## Architecture

```mermaid
flowchart LR
    UI["Qt Quick / QML UI\n+ Headless CLI"] --> Core["C++17 Core\nCards v2/v3 · Lorebooks · Branching"]
    Core --> RAG["Local Vector Memory\n(RAG + Embeddings)"]
    Core --> Backends["Streaming LLM Backends\nOllama · llama.cpp · OpenAI-compatible · Claude · Gemini"]
    Core --> Media["Voice & Image\nTTS · Whisper STT · ComfyUI / OVMS"]
```

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Enter` | Send message |
| `Shift + Enter` | Insert newline |
| `Ctrl + N` | New chat |
| `Ctrl + R` | Regenerate last reply |
| `Ctrl + K` | Filter characters |
| `Ctrl + I` | Import character card |
| `Ctrl + ,` | Settings & connections |
| `Esc` | Stop generation / close dialog |
| `F1` / `Ctrl + ?` | Toggle shortcuts help |
| `Ctrl + Q` | Quit |

## Build & Install

```sh
./bin/build
./bin/test
./bin/install
```

Deleted characters, chats, groups and presets are not removed outright: they move to `~/.local/share/hearth/trash/` with a deletion timestamp in the name, and entries older than 30 days are pruned on the next delete. To restore one, copy the file back (e.g. `cp ~/.local/share/hearth/trash/hearth-guide.json.* ~/.local/share/hearth/characters/hearth-guide.json`).

## Headless CLI

```sh
hearth characters --json
hearth import ~/SillyTavern/data/default-user --json
hearth export hearth-guide ~/Desktop/seraphina.png
hearth chat --character Seraphina --message "Hello!" --json
hearth skill install
```

## License

MIT — see [LICENSE](LICENSE).
