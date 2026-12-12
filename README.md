# NOVA for PS4

A native homebrew project targeting PlayStation 4, with a long-term goal of combining cloud AI chat, music streaming, controller-first navigation, and locally saved conversations and playlists.

## Target environment

- Console: PS4 Fat
- Firmware target: 11.50 (testing required)
- Jailbreak environment: GoldHEN 2.4b18 or compatible

## Project status

This repository is at the project-bootstrap stage. No installable PKG or working PS4 build is available yet.

## Planned milestones

1. Establish a reproducible homebrew build pipeline.
2. Build and test a minimal native PS4 application.
3. Add a controller-friendly user interface.
4. Add cloud AI through a backend service. Provider secrets must stay on the backend, never inside the PKG.
5. Add supported music-streaming sources and local playlists.
6. Package, test, and document installation on the target console.

## Important notes

- Firmware and toolchain compatibility must be verified on real hardware.
- Streaming services must be used in accordance with their terms and licensing.
- Background playback after leaving the app is not assumed to be supported.
