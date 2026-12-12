import test from "node:test";
import assert from "node:assert/strict";
import { chooseMemories, compactHistory, normalizeTracks, normalizePlaylists } from "./nexus-core.mjs";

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
