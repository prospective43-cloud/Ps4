# NOVA for PlayStation 4

NOVA is a controller-first native PS4 homebrew shell plus two web companions: an AI Studio backed by a private server, and a Wave player using YouTube's official embedded player.

## Current development: NOVA 6.5 / NOVA LINK 1.4

### Native PS4 package
- Native 1920x1080 framebuffer renderer using OpenOrbis VideoOut.
- DualShock 4 navigation using the PS4 Pad API.
- Home, AI Studio, Wave Music, Library and Settings sections, with a live Nexus overview showing conversation, memory, saved-track and playlist counts from the phone backend.
- Purple / cyan / magenta visual identity with static background details and event-driven redraws.
- Six-item system information and configuration screen.
- Native HTTPS GET/POST transport using OpenOrbis SceNet/SceSsl/SceHttp with platform certificate verification left enabled, plus bounded DNS/connect/send timeouts and partial-init cleanup.
- UDP LAN discovery (port 8788) lets the PS4 find the phone backend automatically; manual `/data/nova/backend.url` remains a fallback.
- AI Studio includes native DualShock prompt entry, authenticated HTTPS POST to the phone companion, conversation continuity, latest-response display and sync.
- Wave R2 can launch the separate OrbisWeb application (`WISP00001`) for a real WebKit browser and its native PS4 audio-output path. OrbisWeb is not embedded or bundled into NOVA; its documented console tests are PS4 base/Slim 13.52 and PS4 Pro 14.00, so firmware 11.50 compatibility is unverified.
- CI builds and validates the PS4 PKG and checks the generated SELF and GP4 manifest.

### Android companion setup
- In `backend/`, run `bash start-termux.sh`. It creates a persistent phone admin token, enables UDP discovery, starts the server and requests a Termux wake lock. Optional provider keys go in `$HOME/.nova.env` using `backend/nova.env.example` as a template.

### External browser and audio
- [OrbisWeb official releases](https://github.com/iHaiDeeZ/OrbisWeb/releases/latest). Install separately, then Wave → R2 launches Title ID `WISP00001`; if it is absent, NOVA falls back to the PS4 system browser. Use OrbisWeb for web pages and its native audio output. NOVA does not claim this is an embedded WebView or that OrbisWeb is tested on firmware 11.50.

### Web companions
- `web/ai.html`: AI Studio with relevance-ranked memory context, searchable/exportable memories, model selection, conversation search/delete/export, copy-answer, cancellable requests and a live ecosystem overview.
- `web/player.html`: Wave player with YouTube search, queue, previous/next, shuffle, repeat, seek, volume, browser-local persistence, saved library, named playlists synced to the backend, and validated JSON export/import backups.
- `backend/server.mjs`: server-side AI provider proxy, serialized atomic store updates with a previous-version `memory.json.bak` backup, relevance-ranked bilingual memory context with Arabic diacritic normalization, compact conversation windows, request timeouts, YouTube search caching, dashboard stats, conversation deletion, authenticated Wave library/playlist APIs, and one-time device pairing with revocation.

## Important architecture boundary

The PS4 PKG is a native C framebuffer application. It does not embed WebKit. Wave → R2 asks the PS4 system service to launch the separately installed OrbisWeb app (Title ID `WISP00001`). OrbisWeb is a real WPE WebKit browser with its own native PS4 AudioOut path, so pages played inside OrbisWeb can use the console's audio output. NOVA does not bundle OrbisWeb, does not keep its own UI rendered over that browser, and does not currently pass the phone's active YouTube queue into it. Navigate to the desired site inside OrbisWeb. Its documented hardware tests list PS4 base/Slim firmware 13.52 and PS4 Pro 14.00; firmware 11.50 is not verified.

The Wave phone companion uses YouTube's official embedded player. It does not extract audio, bypass ads, or promise background playback. Queue state is stored in the browser; saved tracks can be synced to the authenticated NOVA backend. Phone playback remains on the phone.

## Deploy the backend

1. Deploy the `backend/` folder to a Node.js 20+ host.
2. Set environment variables from `backend/.env.example` in the host's secret manager.
3. Set `NODE_ENV=production`, a long private `NOVA_TOKEN`, and your AI provider's `AI_API_KEY`.
4. Set `AI_MODEL` to a model available to your provider. The default is `gpt-4.1`.
5. Set `YOUTUBE_DATA_API_KEY` to enable YouTube search. This is optional for AI chat.
6. Mount a persistent volume at `NOVA_DATA_DIR` so saved memories, conversations, Wave tracks and playlists survive restarts.
7. Configure `NOVA_CORS_ORIGINS` with the exact origins hosting your companion pages. `*` is supported for non-cookie Bearer-token clients; use an explicit allowlist for production.
8. Run `npm start` from `backend/`.

Never put `AI_API_KEY` in the browser page, GitHub repository, or PS4 PKG. The phone administrator uses `Authorization: Bearer NOVA_TOKEN`; paired PS4 devices receive separate revocable tokens. The backend expects a Bearer token for protected API routes. The JSON store is access-restricted at the file level but is not encrypted at rest by this starter implementation; use encrypted persistent storage on the host for sensitive memories.

Before deployment, run `npm test` inside `backend/` to validate memory ranking, context compaction and media-library input normalization, one-time pairing validation and device-token hashing. The CI workflow also parses the inline JavaScript in both companion pages.\n\n## Use the companions

Host `web/ai.html` and `web/player.html` on a static web host. Enter the backend URL and private NOVA token in the page. The AI page sends chat requests to `POST /api/chat` and can save memories through `POST /api/memory`. The Wave page searches YouTube through `GET /api/youtube/search?q=...` and plays the selected video through YouTube's official IFrame Player API. Saved queues persist in the browser, while the saved library and named playlists sync through authenticated backend endpoints. Wave search results are cached for five minutes to reduce repeat provider requests. The AI engine ranks saved memories against the latest user message, then compacts the conversation window before sending context to the provider.

## Backend API
- `GET /health`
- `GET /api/memory`
- `POST /api/memory` with `{ "text": "...", "category": "note" }`
- `DELETE /api/memory/:id`
- `GET /api/conversations/:id`
- `POST /api/chat` with `{ "messages": [{"role":"user","content":"..."}], "conversationId": "optional" }`
- `GET /api/youtube/search?q=artist%20song`
- `GET /api/wave/library`
- `PUT /api/wave/library` with a `tracks` array containing YouTube video IDs and display metadata.\n- `GET /api/wave/playlists` and `PUT /api/wave/playlists` for named playlists.\n- `GET /api/overview` for live ecosystem counts.\n- `DELETE /api/conversations/:id` to remove a saved conversation.

## Build the PS4 package

Requires the OpenOrbis toolchain, LLVM clang/lld, and GNU make. Set `OO_PS4_TOOLCHAIN` to the SDK directory, then run:

```sh
make pkg
```

The GitHub Actions workflow also validates backend JavaScript syntax and validates the resulting PKG. The native renderer redraws only after controller input or another state change, then waits for the framebuffer flip; it does not continuously animate or burn CPU on idle frames. Each launch writes a checkpoint trace to `/data/nova/boot.log`; if startup fails, retrieve that file over FTP to identify the last completed initialization stage. CI now validates the generated SELF magic/header/declared size and confirms the GP4 manifest includes the executable, SFO and icon before validating the PKG. A successful CI build is not proof of hardware compatibility; test on the actual PS4.

## Controls
- On the dashboard: D-pad left/right/up/down changes the selected section; Cross opens it.
- In AI Studio: D-pad moves around the on-screen keyboard; Cross types; Square deletes one character; Triangle sends the prompt or claims a six-digit pairing code when the device is not linked; L2 switches case; L1 deletes; R1 syncs the latest response; L3 starts a new conversation; R3 clears the prompt.
- In Wave: R1 refreshes the backend connection and collection counts. Playback is handled by the phone browser companion, not the native PS4 shell.
- Circle returns to the dashboard from a module.

## Security
Never commit API keys, passwords, private tokens, or personal credentials to this repository or to a PKG.

## NOVA LINK pairing
- The phone dashboard creates a cryptographically random six-digit code valid for three minutes and one successful use.
- The PS4 claims the code over the local backend connection. The server issues a random 256-bit device token and stores only its SHA-256 hash.
- Pairing attempts are rate-limited by source IP and the active code has a bounded number of failed attempts.
- The phone dashboard lists paired devices and can revoke their access. Revocation takes effect on the next authenticated request.
- The backend URL still has to be configured once at `/data/nova/backend.url`; pairing removes the need to copy the long access token to the console. Keep the backend on a trusted LAN and do not expose it publicly.
- Pairing codes are held in server memory. Restarting the backend invalidates any active code; generate a new one.
