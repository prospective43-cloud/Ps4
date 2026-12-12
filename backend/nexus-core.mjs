export function chooseMemories(memories,query) {
  const terms=new Set(String(query||"").toLowerCase().split(/[^\p{L}\p{N}]+/u).filter(x=>x.length>2));
  const ranked=memories.map((m,index)=>{
    const words=String(m.text||"").toLowerCase().split(/[^\p{L}\p{N}]+/u);
    let score=0;for(const word of words)if(terms.has(word))score+=1;
    return {m,index,score:score+(index<3?0.35:0)};
  }).sort((a,b)=>b.score-a.score||a.index-b.index);
  const chosen=[...ranked.filter(x=>x.score>0).slice(0,10),...ranked.filter(x=>x.score===0).slice(0,2)];
  const seen=new Set();return chosen.filter(x=>!seen.has(x.m.id)&&seen.add(x.m.id)).map(x=>x.m);
}

export function compactHistory(history,maxChars=30000) {
  let remaining=maxChars;const out=[];
  for(let i=history.length-1;i>=0&&remaining>0;i--){
    const message=history[i],content=String(message.content||"");
    const clipped=content.length>remaining?content.slice(-remaining):content;
    out.unshift({role:message.role,content:clipped});remaining-=clipped.length;
  }
  return out;
}

export function normalizeTracks(input) {
  if(!Array.isArray(input))return [];
  return input.slice(0,200).filter(x=>x&&typeof x.id==="string"&&/^[A-Za-z0-9_-]{6,20}$/.test(x.id))
    .map(x=>({id:x.id,title:String(x.title||"Untitled").slice(0,180),channel:String(x.channel||"").slice(0,120),thumbnail:String(x.thumbnail||"").slice(0,600)}));
}

export function normalizePlaylists(input) {
  if(!Array.isArray(input))return [];
  return input.slice(0,50).filter(p=>p&&typeof p.id==="string"&&p.id.length>0&&p.id.length<=80)
    .map(p=>({id:p.id,title:String(p.title||"Untitled playlist").trim().slice(0,100),updatedAt:new Date().toISOString(),
      tracks:normalizeTracks(p.tracks)}));
}
