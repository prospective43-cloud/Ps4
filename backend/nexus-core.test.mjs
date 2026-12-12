import test from "node:test";
import dgram from "node:dgram";
import { once } from "node:events";
import assert from "node:assert/strict";
import { chooseMemories, compactHistory, normalizeTracks, normalizePlaylists } from "./nexus-core.mjs";
import { createPairingCode, normalizePairingCode, isPairingCode, hashDeviceToken } from "./pairing-core.mjs";

test("memory ranking prefers facts related to the latest question",()=>{
  const memories=[
    {id:"recent",text:"The user prefers a dark interface."},
    {id:"music",text:"The user wants music playlists and a queue in NOVA Wave."},
    {id:"ai",text:"The user uses an AI companion for long conversations."}
  ];
  const chosen=chooseMemories(memories,"How do I save music playlists?");
  assert.equal(chosen[0].id,"music");
  assert.ok(chosen.length<=12);
});

test("memory ranking handles Arabic words",()=>{
  const memories=[{id:"a",text:"أريد موسيقى وقوائم تشغيل"},{id:"b",text:"واجهة داكنة"}];
  assert.equal(chooseMemories(memories,"أريد موسيقى")[0].id,"a");
});

test("history compaction keeps newest messages within the character budget",()=>{
  const compact=compactHistory([
    {role:"user",content:"x".repeat(20)},
    {role:"assistant",content:"y".repeat(20)},
    {role:"user",content:"LATEST"}
  ],25);
  assert.ok(compact.reduce((n,m)=>n+m.content.length,0)<=25);
  assert.equal(compact.at(-1).content,"LATEST");
});

test("track normalization rejects invalid IDs and bounds metadata",()=>{
  const tracks=normalizeTracks([
    {id:"dQw4w9WgXcQ",title:"A".repeat(250),channel:"Channel"},
    {id:"bad id",title:"Invalid"}
  ]);
  assert.equal(tracks.length,1);
  assert.equal(tracks[0].title.length,180);
});

test("playlist normalization bounds playlist and track collections",()=>{
  const playlists=normalizePlaylists([{id:"mix-1",title:"  Night Drive  ",tracks:[{id:"dQw4w9WgXcQ",title:"Track"}]}]);
  assert.equal(playlists[0].title,"Night Drive");
  assert.equal(playlists[0].tracks.length,1);
  assert.equal(normalizePlaylists([{id:""}]).length,0);
});

test("pairing codes are six digits, expire after three minutes, and start with zero attempts",()=>{
  const pair=createPairingCode(1000);
  assert.match(pair.code,/^\d{6}$/);
  assert.equal(pair.expiresAt,181000);
  assert.equal(pair.attempts,0);
});

test("pairing code normalization accepts whitespace but rejects malformed codes",()=>{
  assert.equal(normalizePairingCode(" 123 456 "),"123456");
  assert.equal(isPairingCode("123 456"),true);
  assert.equal(isPairingCode("12x456"),false);
  assert.equal(isPairingCode("12345"),false);
});

test("device tokens are stored as one-way SHA-256 digests",()=>{
  const token="a".repeat(64),digest=hashDeviceToken(token);
  assert.equal(digest.length,64);
  assert.notEqual(digest,token);
  assert.equal(hashDeviceToken(token),digest);
});

import { makeDiscoveryReply, parseDiscoveryReply, startDiscoveryResponder } from "./discovery.mjs";

test("LAN discovery answers only the NOVA probe with a valid HTTP port",()=>{
  const reply=makeDiscoveryReply("NOVA_DISCOVER_V1",8787);
  assert.equal(reply.toString(),"NOVA_NEXUS_V1|8787");
  assert.equal(makeDiscoveryReply("OTHER",8787),null);
  assert.equal(makeDiscoveryReply("NOVA_DISCOVER_V1",70000),null);
});

test("LAN discovery parser rejects malformed and out-of-range replies",()=>{
  assert.equal(parseDiscoveryReply("NOVA_NEXUS_V1|8787"),8787);
  assert.equal(parseDiscoveryReply(Buffer.from("NOVA_NEXUS_V1|443")),443);
  assert.equal(parseDiscoveryReply("NOVA_NEXUS_V1|0"),null);
  assert.equal(parseDiscoveryReply("NOVA_NEXUS_V1|99999"),null);
  assert.equal(parseDiscoveryReply("NOVA_NEXUS_V1|8787|extra"),null);
  assert.equal(parseDiscoveryReply("NOPE"),null);
});

test("LAN discovery responder answers a real UDP broadcast-style probe",async()=>{
  const server=startDiscoveryResponder(8787,{host:"127.0.0.1",port:0,logger:{log(){},error(){}}});
  await once(server,"listening");
  const address=server.address();
  const client=dgram.createSocket("udp4");
  try {
    const reply=await new Promise((resolve,reject)=>{
      const timer=setTimeout(()=>reject(new Error("discovery response timed out")),1200);
      client.once("message",message=>{clearTimeout(timer);resolve(message.toString("utf8"));});
      client.send(Buffer.from("NOVA_DISCOVER_V1"),address.port,"127.0.0.1",error=>{if(error){clearTimeout(timer);reject(error);}});
    });
    assert.equal(reply,"NOVA_NEXUS_V1|8787");
  } finally {
    client.close();
    server.close();
  }
});

test("memory ranking normalizes Arabic diacritics and definite articles",()=>{
  const memories=[
    {id:"music",text:"قائمة الموسيقى التي احبها",category:"ترفيه"},
    {id:"other",text:"واجهة داكنة والوان هادئة",category:"تصميم"}
  ];
  assert.equal(chooseMemories(memories,"أُرِيدُ المُوسِيقَى")[0].id,"music");
});

test("memory ranking ignores common question words and uses recency fallback",()=>{
  const memories=[{id:"latest",text:"A recent project note"},{id:"older",text:"An older saved fact"}];
  assert.deepEqual(chooseMemories(memories,"what can you tell me"),memories);
});
