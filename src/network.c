#include "network.h"
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>

#define NOVA_NET_POOL (64 * 1024)
#define NOVA_HTTP_UA "NOVA/6.1 (PlayStation 4; OpenOrbis)"
static int net_pool=-1, ssl_ctx=-1, http_ctx=-1, net_ready=0;

int nova_net_init(void){
 if(net_ready)return 0;
 int r=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET); if(r<0)return r;
 r=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP); if(r<0)return r;
 r=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL); if(r<0)return r;
 r=sceNetInit(); if(r<0)return r;
 net_pool=sceNetPoolCreate("novaNetPool",NOVA_NET_POOL,0); if(net_pool<0)return net_pool;
 ssl_ctx=sceSslInit(SSL_POOLSIZE); if(ssl_ctx<0)return ssl_ctx;
 http_ctx=sceHttpInit(net_pool,ssl_ctx,LIBHTTP_POOLSIZE); if(http_ctx<0)return http_ctx;
 net_ready=1;return 0;
}
void nova_net_term(void){
 if(http_ctx>=0){sceHttpTerm(http_ctx);http_ctx=-1;}
 if(ssl_ctx>=0){sceSslTerm(ssl_ctx);ssl_ctx=-1;}
 if(net_pool>=0){sceNetPoolDestroy(net_pool);net_pool=-1;}
 net_ready=0;
}
int nova_net_get(const char *url,char *out,size_t out_size,int *http_status){
 if(!url||!out||out_size<2)return -1;
 out[0]=0;if(http_status)*http_status=0;
 int r=nova_net_init();if(r<0)return r;
 int tpl=-1,conn=-1,req=-1,result=-1;
 tpl=sceHttpCreateTemplate(http_ctx,NOVA_NET_UA,ORBIS_HTTP_VERSION_1_1,1);if(tpl<0){result=tpl;goto done;}
 sceHttpSetConnectTimeOut(tpl,5000000);
 conn=sceHttpCreateConnectionWithURL(tpl,url,1);if(conn<0){result=conn;goto done;}
 req=sceHttpCreateRequestWithURL(conn,ORBIS_METHOD_GET,url,0);if(req<0){result=req;goto done;}
 r=sceHttpSendRequest(req,NULL,0);if(r<0){result=r;goto done;}
 int32_t code=0;r=sceHttpGetStatusCode(req,&code);if(r<0){result=r;goto done;}
 if(http_status)*http_status=code;
 size_t used=0;
 while(used+1<out_size){
  int n=sceHttpReadData(req,out+used,(uint32_t)(out_size-1-used));
  if(n==0){result=0;break;}
  if(n<0){result=n;break;}
  used+=(size_t)n;out[used]=0;
 }
 if(used+1>=out_size)out[out_size-1]=0;
 if(code<200||code>=300)result=-1000-code;
done:
 if(req>=0)sceHttpDeleteRequest(req);
 if(conn>=0)sceHttpDeleteConnection(conn);
 if(tpl>=0)sceHttpDeleteTemplate(tpl);
 return result;
}

int nova_net_post_json(const char *url,const char *bearer,const char *json_body,char *out,size_t out_size,int *http_status){
 if(!url||!json_body||!out||out_size<2)return -1;
 out[0]=0;if(http_status)*http_status=0;
 int r=nova_net_init();if(r<0)return r;
 int tpl=-1,conn=-1,req=-1,result=-1;
 size_t body_len=strlen(json_body);
 tpl=sceHttpCreateTemplate(http_ctx,NOVA_NET_UA,ORBIS_HTTP_VERSION_1_1,1);if(tpl<0){result=tpl;goto done_post;}
 sceHttpSetConnectTimeOut(tpl,5000000);
 conn=sceHttpCreateConnectionWithURL(tpl,url,1);if(conn<0){result=conn;goto done_post;}
 req=sceHttpCreateRequestWithURL(conn,ORBIS_METHOD_POST,url,(uint64_t)body_len);if(req<0){result=req;goto done_post;}
 r=sceHttpAddRequestHeader(req,"Content-Type","application/json",0);if(r<0){result=r;goto done_post;}
 if(bearer&&bearer[0]){
  char auth[4096];snprintf(auth,sizeof(auth),"Bearer %s",bearer);
  r=sceHttpAddRequestHeader(req,"Authorization",auth,0);if(r<0){result=r;goto done_post;}
 }
 r=sceHttpSendRequest(req,json_body,body_len);if(r<0){result=r;goto done_post;}
 int32_t code=0;r=sceHttpGetStatusCode(req,&code);if(r<0){result=r;goto done_post;}
 if(http_status)*http_status=code;
 size_t used=0;
 while(used+1<out_size){
  int n=sceHttpReadData(req,out+used,(uint32_t)(out_size-1-used));
  if(n==0){result=0;break;}
  if(n<0){result=n;break;}
  used+=(size_t)n;out[used]=0;
 }
 if(used+1>=out_size)out[out_size-1]=0;
 if(code<200||code>=300)result=-1000-code;
done_post:
 if(req>=0)sceHttpDeleteRequest(req);
 if(conn>=0)sceHttpDeleteConnection(conn);
 if(tpl>=0)sceHttpDeleteTemplate(tpl);
 return result;
}
