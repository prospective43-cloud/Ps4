#include "network.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

/* OpenOrbis SDK's current headers still mark several implemented SceHttp
   imports as void. Declare the verified runtime signatures locally. */
#define NOVA_NET_POOL (64 * 1024)
#define NOVA_SSL_POOL (128 * 1024U)
#define NOVA_HTTP_POOL (128 * 1024U)
#define NOVA_HTTP_UA "NOVA/6.5 (PlayStation 4; OpenOrbis)"
#define NOVA_HTTP_1_1 2
#define NOVA_METHOD_GET 0
#define NOVA_METHOD_POST 1
#define NOVA_MOD_NET  0x8000001C
#define NOVA_MOD_HTTP 0x8000000A
#define NOVA_MOD_SSL  0x8000000B

extern int32_t sceSysmoduleLoadModuleInternal(uint32_t moduleId);
extern int32_t sceNetInit(void);
extern int32_t sceNetPoolCreate(const char *name, int32_t size, int32_t flags);
extern int32_t sceNetPoolDestroy(int32_t poolId);
extern int32_t sceSslInit(size_t poolSize);
extern void sceSslTerm(int32_t sslId);
extern int32_t sceHttpInit(int32_t netPoolId, int32_t sslId, size_t poolSize);
extern int32_t sceHttpTerm(int32_t httpId);
extern int32_t sceHttpCreateTemplate(int32_t httpId,const char *agent,int32_t version,int32_t proxy);
extern int32_t sceHttpSetConnectTimeOut(int32_t id,uint32_t usec);
extern int32_t sceHttpSetResolveTimeOut(int32_t id,uint32_t usec);
extern int32_t sceHttpSetSendTimeOut(int32_t id,uint32_t usec);
extern int32_t sceHttpCreateConnectionWithURL(int32_t tpl,const char *url,bool keepalive);
extern int32_t sceHttpCreateRequestWithURL(int32_t conn,int32_t method,const char *url,uint64_t length);
extern int32_t sceHttpAddRequestHeader(int32_t id,const char *name,const char *value,int32_t mode);
extern int32_t sceHttpSendRequest(int32_t req,const void *data,size_t size);
extern int32_t sceHttpGetStatusCode(int32_t req,int32_t *status);
extern int32_t sceHttpReadData(int32_t req,void *data,uint32_t size);
extern int32_t sceHttpDeleteRequest(int32_t req);
extern int32_t sceHttpDeleteConnection(int32_t conn);
extern int32_t sceHttpDeleteTemplate(int32_t tpl);

static int net_pool=-1,ssl_ctx=-1,http_ctx=-1,net_ready=0;
int nova_net_init(void){
 if(net_ready)return 0;
 int r=sceSysmoduleLoadModuleInternal(NOVA_MOD_NET);if(r<0)return r;
 r=sceSysmoduleLoadModuleInternal(NOVA_MOD_HTTP);if(r<0)return r;
 r=sceSysmoduleLoadModuleInternal(NOVA_MOD_SSL);if(r<0)return r;
 r=sceNetInit();if(r<0)return r;
 net_pool=sceNetPoolCreate("novaNetPool",NOVA_NET_POOL,0);if(net_pool<0)return net_pool;
 ssl_ctx=sceSslInit(NOVA_SSL_POOL);if(ssl_ctx<0){int e=ssl_ctx;sceNetPoolDestroy(net_pool);net_pool=-1;return e;}
 http_ctx=sceHttpInit(net_pool,ssl_ctx,NOVA_HTTP_POOL);if(http_ctx<0){int e=http_ctx;sceSslTerm(ssl_ctx);ssl_ctx=-1;sceNetPoolDestroy(net_pool);net_pool=-1;return e;}
 net_ready=1;return 0;
}
void nova_net_term(void){
 if(http_ctx>=0){sceHttpTerm(http_ctx);http_ctx=-1;}
 if(ssl_ctx>=0){sceSslTerm(ssl_ctx);ssl_ctx=-1;}
 if(net_pool>=0){sceNetPoolDestroy(net_pool);net_pool=-1;}
 net_ready=0;
}
static int request(const char *url,int method,const char *bearer,const char *body,char *out,size_t out_size,int *http_status){
 if(!url||!out||out_size<2||(method==NOVA_METHOD_POST&&!body))return -1;
 out[0]=0;if(http_status)*http_status=0;
 int r=nova_net_init();if(r<0)return r;
 int tpl=-1,conn=-1,req=-1,result=-1;
 size_t body_len=body?strlen(body):0;
 tpl=sceHttpCreateTemplate(http_ctx,NOVA_HTTP_UA,NOVA_HTTP_1_1,1);if(tpl<0){result=tpl;goto done;}
 if(sceHttpSetResolveTimeOut(tpl,5000000)<0){result=-20;goto done;}
 if(sceHttpSetConnectTimeOut(tpl,8000000)<0){result=-21;goto done;}
 if(sceHttpSetSendTimeOut(tpl,8000000)<0){result=-22;goto done;}
 conn=sceHttpCreateConnectionWithURL(tpl,url,1);if(conn<0){result=conn;goto done;}
 req=sceHttpCreateRequestWithURL(conn,method,url,(uint64_t)body_len);if(req<0){result=req;goto done;}
 if(method==NOVA_METHOD_POST){
  r=sceHttpAddRequestHeader(req,"Content-Type","application/json",0);if(r<0){result=r;goto done;}
 }
 if(bearer&&bearer[0]){
  char auth[4096];snprintf(auth,sizeof(auth),"Bearer %s",bearer);
  r=sceHttpAddRequestHeader(req,"Authorization",auth,0);if(r<0){result=r;goto done;}
 }
 r=sceHttpSendRequest(req,body,body_len);if(r<0){result=r;goto done;}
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
int nova_net_get(const char *url,char *out,size_t out_size,int *http_status){
 return request(url,NOVA_METHOD_GET,NULL,NULL,out,out_size,http_status);
}
int nova_net_get_auth(const char *url,const char *bearer,char *out,size_t out_size,int *http_status){
 return request(url,NOVA_METHOD_GET,bearer,NULL,out,out_size,http_status);
}
int nova_net_post_json(const char *url,const char *bearer,const char *json_body,char *out,size_t out_size,int *http_status){
 return request(url,NOVA_METHOD_POST,bearer,json_body,out,out_size,http_status);
}
