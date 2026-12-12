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
export NOVA_DATA_DIR="$HOME/.nova-data"
mkdir -p "$NOVA_DATA_DIR"
if [ ! -s "$NOVA_DATA_DIR/device-token.txt" ]; then
  openssl rand -hex 24 > "$NOVA_DATA_DIR/device-token.txt"
fi
export NOVA_TOKEN="$(cat "$NOVA_DATA_DIR/device-token.txt")"
echo "NOVA device token: $NOVA_TOKEN"
echo "Phone Wi-Fi address:"
ip route get 1.1.1.1
node server.mjs
```

Keep Termux running. The service listens on the phone Wi-Fi interface. The generated device token authorizes the PS4 companion connection. It is not an OpenAI API key and it is reused after Termux restarts.

## Sign in
On the same phone, open Chrome and visit:

`http://127.0.0.1:8787/ai`

Paste the printed **NOVA device token** into the field named `NOVA DEVICE ACCESS TOKEN` (this is only the local phone-to-app password, not an OpenAI API key). Keep the backend URL as `http://127.0.0.1:8787`. Press **Continue with ChatGPT**, sign in, and approve ChatGPT plan usage if your account is eligible. Return to NOVA and press **Check account**.

The OAuth callback is a loopback URL on the same phone. The app generates and saves its host ID, uses PKCE and state/nonce checks, verifies the ID token against OpenAI's JWKS, and stores credentials in the Termux app's private data directory with owner-only file permissions.

## Important limits
- OpenAI currently documents ChatGPT plan usage for eligible Plus and Pro accounts in open-source/local apps. Free-plan sign-in may identify the account but does not guarantee permission to use plan usage. If permission is not granted, NOVA cannot send AI requests using the ChatGPT plan.
- Sign-in does not grant access to ChatGPT conversations or ChatGPT memory.
- The PS4 native AI screen can send prompts from the DualShock 4 to this phone service and display the answer. In PS4 FTP, create `/data/nova/backend.url` containing the phone Wi-Fi address and port (for example `http://192.168.0.100:8787/`) and `/data/nova/backend.token` containing the device token printed by Termux. Open AI Studio in NOVA: use the D-pad to select a character, Cross to type, Square to delete one character, Triangle to send, L2 to switch uppercase/lowercase, L1 to delete, R1 to sync the latest phone-side response, L3 to start a new conversation, and R3 to clear the unsent prompt. The phone companion is still used for ChatGPT sign-in, model selection and saved-memory management. The token is only local PS4-to-phone authorization, not an OpenAI API key.
- Do not expose this local server to the public internet. Keep it on your trusted home network.
