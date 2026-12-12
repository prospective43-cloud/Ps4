# NOVA companion backend

This service can run locally on Android (Termux) or another user-controlled machine. It supports two AI routes:

- **Sign in with ChatGPT** for eligible open-source/local apps. No OpenAI API key is needed when the user grants ChatGPT plan usage.
- An optional OpenAI-compatible API key configured only on the backend.

## Android setup
Follow [TERMUX.md](TERMUX.md). It installs Node.js, starts NOVA on the phone, and opens the local AI Studio page at `http://127.0.0.1:8787/ai`.

## Sign in with ChatGPT
The local OAuth implementation uses the official open-source flow:
- Dynamic client registration with a persistent `ext_agent_host_id`.
- Authorization code + PKCE (S256), fresh state and nonce.
- Loopback callback on `127.0.0.1`.
- ID-token signature and claim verification against OpenAI's JWKS.
- Refresh-token handling and private local credential storage.
- ChatGPT Responses API requests with `store:false` and streaming enabled upstream.
- Available model discovery through `/api/models`.

Sign-in does not expose ChatGPT conversations or memory. Plan usage is a separate permission and is currently limited to eligible accounts and local/open-source use. A successful identity sign-in alone does not guarantee inference access.

## Routes
- `GET /health`
- `GET /ai` - local AI Studio page
- `GET /player` - local Wave companion page
- `GET /auth/start` - loopback-only ChatGPT OAuth start
- `GET /auth/callback` - loopback-only OAuth callback
- `GET /api/account`
- `GET /api/models`
- `GET /api/memory`
- `POST /api/memory`
- `DELETE /api/memory/:id`
- `POST /api/chat`
- `GET /api/youtube/search?q=...`

When `NOVA_TOKEN` is unset, API routes are available only from loopback. This is intended for the same-phone Termux setup. Configure a strong `NOVA_TOKEN` before allowing trusted LAN clients. Never expose this service directly to the public internet.

Memory, conversations, and ChatGPT credentials are stored under `NOVA_DATA_DIR`. Credential files are written with owner-only permissions, but are not encrypted by the app. Keep the Android device locked and do not share its Termux data directory.

## YouTube
Wave uses YouTube's official IFrame Player API. Search requires an optional YouTube Data API key. NOVA does not extract audio or bypass YouTube playback restrictions.

## Native PS4 status
The PS4 PKG currently has the native HTTPS health-check foundation and an event-driven renderer. The ChatGPT OAuth and full chat experience currently run in the phone-side companion service. PS4-to-phone pairing and native chat rendering are not yet implemented.
