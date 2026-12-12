# NOVA backend

This is a separate companion service. It is not bundled into the PS4 PKG and is not deployed automatically.

## Run
1. Install Node.js 20 or newer.
2. Copy .env.example values into your host's environment/secret settings.
3. Set NODE_ENV=production, a long random NOVA_TOKEN, and AI_API_KEY.
4. Run npm start.
5. Persist NOVA_DATA_DIR on a durable volume. The service stores memory and recent conversations in a JSON file with restrictive file permissions.

## API
- GET /health
- GET /api/memory
- POST /api/memory { "text": "...", "category": "note" }
- DELETE /api/memory/:id
- POST /api/chat { "messages": [{"role":"user","content":"..."}], "conversationId": "optional" }
- GET /api/youtube/search?q=artist%20song

Send Authorization: Bearer YOUR_NOVA_TOKEN to all /api routes.

## YouTube playback
Open ../web/player.html from a web host and enter the backend URL. It uses YouTube's official IFrame Player API and YouTube Data API search. It does not extract audio or provide background playback. YouTube API key must be restricted in Google Cloud to the YouTube Data API and appropriate usage.
