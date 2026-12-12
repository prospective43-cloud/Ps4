import { createHash, randomInt } from "node:crypto";

export function createPairingCode(now=Date.now()) {
  return {code:String(randomInt(0,1000000)).padStart(6,"0"),expiresAt:now+180000,attempts:0};
}

export function normalizePairingCode(value) {
  return String(value||"").replace(/\s/g,"");
}

export function isPairingCode(value) {
  return /^\d{6}$/.test(normalizePairingCode(value));
}

export function hashDeviceToken(token) {
  return createHash("sha256").update(String(token)).digest("hex");
}
