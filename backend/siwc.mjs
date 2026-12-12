import { randomUUID, randomBytes, createHash } from "node:crypto";
import { readFile, writeFile, mkdir, rename } from "node:fs/promises";
import path from "node:path";
import { createRemoteJWKSet, jwtVerify } from "jose";

const issuer="https://auth.openai.com";
const authorize=issuer+"/api/accounts/authorize";
const tokenUrl=issuer+"/api/accounts/oauth/token";
const resource="https://api.openai.com/v1";
const port=Number(process.env.PORT||8787);
const redirectUri="http://127.0.0.1:"+port+"/auth/callback";
const dataDir=process.env.NOVA_DATA_DIR||"./data";
const profileFile=path.join(dataDir,"chatgpt-account.json");
const hostFile=path.join(dataDir,"host-id.json");
const scopes="openid profile email offline_access resource.invoke chatgpt.tokens.use.direct";
const pending=new Map();
const jwks=createRemoteJWKSet(new URL(issuer+"/.well-known/jwks.json"));
const b64=value=>Buffer.from(value).toString("base64url");
async function readJson(file){try{return JSON.parse(await readFile(file,"utf8"));}catch{return null;}}
async function writePrivate(file,value){
 await mkdir(dataDir,{recursive:true});const temp=file+".tmp";
 await writeFile(temp,JSON.stringify(value,null,2),{mode:0o600});await rename(temp,file);
}
async function hostId(){
 let h=await readJson(hostFile);if(!h?.id){h={id:"urn:uuid:"+randomUUID()};await writePrivate(hostFile,h);}return h.id;
}
export async function startSignIn(){
 const state=b64(randomBytes(32)),nonce=b64(randomBytes(32)),verifier=b64(randomBytes(48));
 const challenge=b64(createHash("sha256").update(verifier).digest()),profile=await readJson(profileFile);
 const p=new URLSearchParams({client_id:profile?.client_id||"dynamic_agent_client",response_type:"code",redirect_uri:redirectUri,scope:scopes,resource,state,nonce,code_challenge:challenge,code_challenge_method:"S256",ext_agent_host_id:await hostId()});
 if(!profile)p.set("agent_name_hint","NOVA");
 else{if(profile.id_token)p.set("id_token_hint",profile.id_token);if(profile.email)p.set("login_hint",profile.email);}
 pending.set(state,{nonce,verifier,clientId:profile?.client_id||null,createdAt:Date.now()});
 for(const [k,v] of pending)if(Date.now()-v.createdAt>600000)pending.delete(k);
 return {authorizationUrl:authorize+"?"+p.toString(),redirectUri};
}
export async function finishSignIn(query){
 const state=String(query.state||""),session=pending.get(state);
 if(!session||Date.now()-session.createdAt>600000)throw new Error("Sign-in expired or state did not match. Start again.");
 pending.delete(state);
 if(query.error)throw new Error(query.error_description||query.error);
 const code=query.code,issued=query.client_id,clientId=session.clientId||issued;
 if(!code||!clientId||(session.clientId&&issued&&issued!==session.clientId))throw new Error("Authorization callback was incomplete or used a different account registration.");
 const form=new URLSearchParams({grant_type:"authorization_code",client_id:clientId,code,code_verifier:session.verifier,redirect_uri:redirectUri,resource});
 const r=await fetch(tokenUrl,{method:"POST",headers:{"content-type":"application/x-www-form-urlencoded"},body:form});
 const tokens=await r.json().catch(()=>({}));if(!r.ok)throw new Error(tokens.error_description||tokens.error||"Could not exchange ChatGPT authorization code.");
 if(typeof tokens.id_token!=="string")throw new Error("OpenAI did not return an ID token.");
 const verified=await jwtVerify(tokens.id_token,jwks,{issuer,audience:clientId,nonce:session.nonce}),claims=verified.payload;
 const granted=String(tokens.scope||"").split(/\s+/).filter(Boolean);
 const profile={...tokens,client_id:clientId,subject:claims.sub,email:claims.email||"",name:claims.name||"",scope:granted.join(" "),expires_at:Date.now()+Number(tokens.expires_in||3600)*1000,host_id:await hostId()};
 await writePrivate(profileFile,profile);
 return {ok:true,connected:true,email:profile.email,planUsageEnabled:granted.includes("chatgpt.tokens.use.direct")};
}
export async function accountStatus(){
 const p=await readJson(profileFile);
 return {connected:Boolean(p),email:p?.email||null,planUsageEnabled:Boolean(p&&String(p.scope||"").split(/\s+/).includes("chatgpt.tokens.use.direct"))};
}
let accessProfileFlight=null;
async function loadAccessProfile(){
 let p=await readJson(profileFile);if(!p)return null;
 if(!p.access_token||(p.expires_at&&Date.now()>p.expires_at-60000)){
  if(!p.refresh_token)throw new Error("ChatGPT session expired. Sign in again.");
  const form=new URLSearchParams({grant_type:"refresh_token",client_id:p.client_id,refresh_token:p.refresh_token,resource});
  const r=await fetch(tokenUrl,{method:"POST",headers:{"content-type":"application/x-www-form-urlencoded"},body:form});
  const d=await r.json().catch(()=>({}));if(!r.ok)throw new Error(d.error_description||d.error||"ChatGPT token refresh failed.");
  p={...p,...d,expires_at:Date.now()+Number(d.expires_in||3600)*1000};await writePrivate(profileFile,p);
 }
 if(!String(p.scope||"").split(/\s+/).includes("chatgpt.tokens.use.direct"))throw new Error("ChatGPT plan usage permission was not granted.");
 return p;
}
export async function accessProfile(){
 if(!accessProfileFlight)accessProfileFlight=loadAccessProfile().finally(()=>{accessProfileFlight=null;});
 return accessProfileFlight;
}
export async function availableModels(){
 const p=await accessProfile();const r=await fetch(resource+"/models",{headers:{authorization:"Bearer "+p.access_token}});
 const d=await r.json().catch(()=>({}));if(!r.ok)throw new Error(d.error?.message||"Could not load available models.");
 return (d.data||[]).map(x=>({id:x.id,owned_by:x.owned_by}));
}
export async function createResponse(input,model){
 const p=await accessProfile();
 const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),90000);
 try{
  const r=await fetch(resource+"/responses",{method:"POST",headers:{"content-type":"application/json",authorization:"Bearer "+p.access_token},body:JSON.stringify({model,input,store:false,stream:true}),signal:controller.signal});
  if(!r.ok){const d=await r.json().catch(()=>({}));throw new Error(d.error?.message||"ChatGPT Responses request failed ("+r.status+").");}
  if(!r.body)throw new Error("ChatGPT returned no response stream.");
  const reader=r.body.getReader(),decoder=new TextDecoder();let pending="",answer="",completed=false;
  while(true){
   const {value,done}=await reader.read();if(done)break;
   pending+=decoder.decode(value,{stream:true});
   let cut;
   while((cut=pending.indexOf("\n"))>=0){
    const line=pending.slice(0,cut).replace(/\r$/,"");pending=pending.slice(cut+1);
    if(!line.startsWith("data:"))continue;
    const data=line.slice(5).trim();if(!data||data==="[DONE]")continue;
    let event;try{event=JSON.parse(data);}catch{continue;}
    if(event.type==="response.output_text.delta"){answer+=event.delta||"";if(answer.length>32000)throw new Error("NOVA response exceeded the 32 KB safety limit.");}
    if(event.type==="response.completed")completed=true;
    if(event.type==="response.failed")throw new Error(event.response?.error?.message||"ChatGPT response failed.");
   }
   if(completed)break;
  }
  if(!answer.trim())throw new Error("ChatGPT returned no text. Check model access and account usage.");
  return {answer,model};
 }catch(error){if(error.name==="AbortError")throw new Error("ChatGPT response timed out after 90 seconds.");throw error;}
 finally{clearTimeout(timeout);}
}
