# Run NOVA locally on Android (Termux)

This runs the NOVA companion service on your phone. It does not require a PC and does not require an OpenAI API key when ChatGPT plan usage is available for your account.

## Install once
1. Install Termux from F-Droid or the official Termux GitHub releases. Do not use the outdated Play Store build.
2. Open Termux and run:

```sh
pkg update -y
pkg install git nodejs-lts openssl -y
git clone https://github.com/prospective43-cloud/Ps4.git
cd Ps4/backend
npm install
```

## Start NOVA
From the `Ps4/backend` folder:

```sh
export PORT=8787
export NOVA_DISCOVERY_PORT=8788
export NOVA_DATA_DIR="$HOME/.nova-data"
mkdir -p "$NOVA_DATA_DIR"
if [ ! -s "$NOVA_DATA_DIR/device-token.txt" ]; then
  openssl rand -hex 24 > "$NOVA_DATA_DIR/device-token.txt"
fi
export NOVA_TOKEN="$(cat "$NOVA_DATA_DIR/device-token.txt")"
echo "NOVA phone admin token: $NOVA_TOKEN"
echo "Phone Wi-Fi address:"
ip route get 1.1.1.1
termux-wake-lock
node server.mjs
```

Keep Termux running and exclude Termux from Android battery optimization; `termux-wake-lock` helps prevent the CPU from sleeping while the server is active. Run `termux-wake-unlock` after stopping NOVA if you no longer need the wake lock. The service listens on the phone Wi-Fi interface and answers NOVA LAN discovery probes on UDP port 8788. Each successful store update preserves the previous valid database as `memory.json.bak`; if the main JSON file is damaged, stop the server and restore the backup with `cp "$NOVA_DATA_DIR/memory.json.bak" "$NOVA_DATA_DIR/memory.json"` before restarting. Allow local-network UDP traffic in your phone firewall if you use one. The PS4 can now discover this phone automatically when you press R1 to sync; `/data/nova/backend.url` is only a manual fallback if your router blocks broadcast traffic. The generated device token authorizes the PS4 companion connection. The backend keeps the previous valid `memory.json` as `memory.json.bak` before each atomic store replacement; preserve this backup when moving NOVA data to another phone. It is not an OpenAI API key and it is reused after Termux restarts.

## Sign in
On the same phone, open Chrome and visit:

`http://127.0.0.1:8787/ai`

Paste the printed **NOVA phone admin token** into the field named `NOVA PHONE ADMIN TOKEN` (this authorizes the phone dashboard; it is not an OpenAI API key). Keep the backend URL as `http://127.0.0.1:8787`. Press **Continue with ChatGPT**, sign in, and approve ChatGPT plan usage if your account is eligible. Return to NOVA and press **Check account**.

The OAuth callback is a loopback URL on the same phone. The app generates and saves its host ID, uses PKCE and state/nonce checks, verifies the ID token against OpenAI's JWKS, and stores credentials in the Termux app's private data directory with owner-only file permissions.

## Important limits
- OpenAI currently documents ChatGPT plan usage for eligible Plus and Pro accounts in open-source/local apps. Free-plan sign-in may identify the account but does not guarantee permission to use plan usage. If permission is not granted, NOVA cannot send AI requests using the ChatGPT plan.
- Sign-in does not grant access to ChatGPT conversations or ChatGPT memory.
- The PS4 native AI screen can send prompts from the DualShock 4 to this phone service and display the answer. The PS4 first tries LAN discovery (UDP 8788) when you press R1 or send a prompt. If your router blocks broadcast packets, use FTP to create `/data/nova/backend.url` containing the phone Wi-Fi address and port (for example `http://192.168.0.100:8787/`). This URL is the local network address of your phone service, not an API key. Do not create `backend.token` manually. On the phone AI Studio, enter the admin token and press **GENERATE PS4 PAIR CODE**. On the PS4 open AI Studio, use the D-pad to enter the six digits shown on the phone, then press Triangle. NOVA claims the one-time code, receives a separate 256-bit device token, and saves it to `/data/nova/backend.token`. The code expires after three minutes and can be used once. You can view and revoke paired devices in the phone dashboard. After pairing, the native keyboard sends AI prompts with the device-specific token. Other controls: Square deletes one character, L2 switches case, L1 deletes, R1 syncs the latest phone-side response, L3 starts a new conversation, and R3 clears the unsent prompt. The phone companion is still used for ChatGPT sign-in, model selection and saved-memory management.
- Do not expose this local server to the public internet. Keep it on your trusted home network.
