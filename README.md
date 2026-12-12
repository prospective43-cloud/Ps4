# NOVA for PlayStation 4

NOVA is a controller-first native PS4 homebrew project. Its visual direction is a premium midnight interface with cyan, violet and magenta accents.

## Current build: 0.1.0 preview

- Native 1920x1080 framebuffer renderer using OpenOrbis VideoOut.
- DualShock 4 navigation using the PS4 Pad API.
- Five navigable sections: Home, AI Studio, Wave Music, Library and Settings.
- Animated starfield and card-based dashboard.
- GitHub Actions workflow that builds and validates a PKG, then uploads it as an artifact.

## Build status and compatibility

The project targets a PS4 Fat running firmware 11.50 with a compatible GoldHEN environment. The CI build must complete successfully, and the resulting PKG must still be tested on the actual console. This repository does not claim hardware validation yet.

## Build locally

Requires the OpenOrbis toolchain, LLVM clang/lld, and GNU make. Set `OO_PS4_TOOLCHAIN` to the SDK directory, then run:

```sh
make pkg
```

## Controls

- D-pad left/right/up/down: move between sections.
- Circle: return to Home.
- Cross: reserved for opening the selected module in a later UI milestone.

## Roadmap

1. Validate the native shell and package on real PS4 hardware.
2. Add real page-specific screens and text entry.
3. Add a secure cloud AI gateway. API keys must remain server-side.
4. Add legal music-stream integrations and local playlists.
5. Add persistent chat history, settings and library storage.

## Security

Never commit API keys, passwords, private tokens, or personal credentials to this repository or to a PKG.
