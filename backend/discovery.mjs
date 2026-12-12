import dgram from "node:dgram";

export const DISCOVERY_REQUEST = "NOVA_DISCOVER_V1";
export const DISCOVERY_REPLY_PREFIX = "NOVA_NEXUS_V1|";

export function makeDiscoveryReply(message, httpPort) {
  if (String(message) !== DISCOVERY_REQUEST) return null;
  const port = Number(httpPort);
  if (!Number.isInteger(port) || port < 1 || port > 65535) return null;
  return Buffer.from(DISCOVERY_REPLY_PREFIX + port, "utf8");
}

export function parseDiscoveryReply(message) {
  const text = Buffer.isBuffer(message) ? message.toString("utf8") : String(message || "");
  const match = /^NOVA_NEXUS_V1\\|(\\d{1,5})$/.exec(text);
  if (!match) return null;
  const port = Number(match[1]);
  return Number.isInteger(port) && port >= 1 && port <= 65535 ? port : null;
}

export function startDiscoveryResponder(httpPort, {
  host = "0.0.0.0",
  port = 8788,
  logger = console
} = {}) {
  const socket = dgram.createSocket({ type: "udp4", reuseAddr: true });
  socket.on("message", (message, remote) => {
    const reply = makeDiscoveryReply(message, httpPort);
    if (!reply) return;
    socket.send(reply, remote.port, remote.address, error => {
      if (error) logger.error?.("NOVA discovery reply failed:", error.message);
    });
  });
  socket.on("error", error => {
    logger.error?.("NOVA discovery UDP disabled:", error.message);
    try { socket.close(); } catch {}
  });
  socket.bind(port, host, () => {
    logger.log?.("NOVA LAN discovery listening on UDP " + port);
  });
  return socket;
}
