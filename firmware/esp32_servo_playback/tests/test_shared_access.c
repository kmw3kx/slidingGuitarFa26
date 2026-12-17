#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
int64_t test_now_us;int test_lock_depth;
#include "../main/shared_access.c"
static int status=200,stops,forwarded;
static const char *sent_marker="1",*sent_token,*sent_code="0";
static char body[256];static httpd_uri_t last_route;
uint32_t esp_random(void){static uint32_t n=123;return ++n;}
void esp_fill_random(void *out,size_t n){unsigned char *b=out;for(size_t i=0;i<n;i++)b[i]=(unsigned char)esp_random();}
esp_err_t motor_control_stop(void){++stops;return ESP_OK;}
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r,const char *key,char *out,size_t n){(void)r;const char *v=!strcmp(key,"X-Setup-Request")?sent_marker:!strcmp(key,"X-Control-Token")?sent_token:sent_code;if(!v||strlen(v)>=n)return ESP_FAIL;strcpy(out,v);return ESP_OK;}
esp_err_t httpd_resp_set_type(httpd_req_t *r,const char *v){(void)r;(void)v;return ESP_OK;}
esp_err_t httpd_resp_set_hdr(httpd_req_t *r,const char *k,const char *v){(void)r;(void)k;(void)v;return ESP_OK;}
esp_err_t httpd_resp_set_status(httpd_req_t *r,const char *v){(void)r;status=atoi(v);return ESP_OK;}
esp_err_t httpd_resp_sendstr(httpd_req_t *r,const char *v){(void)r;snprintf(body,sizeof(body),"%s",v);return ESP_OK;}
esp_err_t httpd_register_uri_handler(httpd_handle_t s,const httpd_uri_t *r){assert(s);last_route=*r;return ESP_OK;}
static esp_err_t command(httpd_req_t *r){(void)r;assert(test_lock_depth>0);++forwarded;return ESP_OK;}
int main(void){
 assert(shared_access_init()==ESP_OK);assert(shared_access_register((void *)1,true)==ESP_OK);assert(shared_access_register((void *)2,false)==ESP_OK);
 httpd_req_t ap={.handle=(void *)1,.uri="/access/session"},lan={.handle=(void *)2,.uri="/access/pair"};
 session_post(&ap);assert(status==200);char first[33];strcpy(first,clients[0].token);
 session_post(&lan);assert(status==200);char second[33];strcpy(second,clients[1].token);assert(strcmp(first,second));
 sent_token=first;ap.uri="/access/claim";control_post(&ap);assert(status==200&&owner==0&&stops==1);
 sent_token=second;lan.uri="/access/claim";control_post(&lan);assert(status==409&&owner==0);
 lan.uri="/access/release";int before=stops;control_post(&lan);assert(owner==0&&stops==before);
 sent_marker=NULL;sent_token=first;control_post(&ap);assert(status==403&&owner==0);sent_marker="1";
 test_now_us+=2900000;ap.uri="/access/keepalive";control_post(&ap);assert(status==200);timer_tick(NULL);assert(owner==0);
 test_now_us+=3000001;timer_tick(NULL);assert(owner==-1&&stops==before+1);
 sent_token=second;lan.uri="/access/claim";control_post(&lan);assert(status==200&&owner==1);
 sent_token=first;assert(!shared_access_allow(&lan,false));assert(shared_access_allow(&lan,true));
 sent_token=NULL;assert(shared_access_allow(&lan,true));assert(!shared_access_allow(&ap,false));assert(shared_access_allow(&ap,true));
 httpd_uri_t guarded_route={.uri="/strum/start",.method=HTTP_POST,.handler=command};assert(shared_access_register_control((void *)2,&guarded_route)==ESP_OK);lan.uri=guarded_route.uri;lan.user_ctx=last_route.user_ctx;
 sent_token=first;last_route.handler(&lan);assert(status==403&&!forwarded);
 sent_token=second;last_route.handler(&lan);assert(forwarded==1&&test_lock_depth==0);
 httpd_uri_t stop_route={.uri="/motor/stop",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&stop_route)==ESP_OK);lan.uri=stop_route.uri;lan.user_ctx=last_route.user_ctx;
 sent_token=NULL;sent_marker=NULL;last_route.handler(&lan);assert(status==403&&owner==1);
 sent_marker="1";last_route.handler(&lan);assert(owner==-1);
 sent_token=second;lan.uri="/access/claim";control_post(&lan);assert(owner==1);
 for(int i=0;i<12;i++){sent_token=NULL;session_post(&lan);assert(status==200&&owner==1);}
 sent_token=second;assert(shared_access_allow(&lan,false));
 sent_code="1";lan.uri="/strum/start";assert(shared_access_register_control((void *)2,&guarded_route)==ESP_OK);lan.user_ctx=last_route.user_ctx;
 int commands=forwarded;last_route.handler(&lan);assert(status==403&&forwarded==commands);
 sent_code="0";
 // Campus firmware upload is protected by ownership and holds the control lock.
 httpd_uri_t upload_route={.uri="/firmware/update",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&upload_route)==ESP_OK);lan.uri=upload_route.uri;lan.user_ctx=last_route.user_ctx;lan.content_len=1202144;
 sent_token=NULL;int before_upload=forwarded;last_route.handler(&lan);assert(status==403&&forwarded==before_upload);
 sent_token=second;sent_marker=NULL;last_route.handler(&lan);assert(status==403&&forwarded==before_upload);
 sent_marker="1";last_route.handler(&lan);assert(forwarded==before_upload+1);
 lan.content_len=0;
 // Arm and keepalive need the same channel header as single-servo writes.
 for(unsigned i=0;i<2;i++){
  httpd_uri_t lease_route={.uri=i?"/strum/keepalive":"/strum/arm",.method=HTTP_POST,.handler=command};
  assert(shared_access_register_control((void *)2,&lease_route)==ESP_OK);lan.uri=lease_route.uri;lan.user_ctx=last_route.user_ctx;
  sent_code=NULL;int before=forwarded;last_route.handler(&lan);assert(status==403&&forwarded==before);
  sent_code="0";lan.content_len=1;last_route.handler(&lan);assert(status==403&&forwarded==before);
  lan.content_len=0;last_route.handler(&lan);assert(forwarded==before+1);
 }
 // Live music changes use the same owner lock; observers and body-bearing
 // requests cannot alter another player's delay.
 httpd_uri_t delay_route={.uri="/music/delay",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&delay_route)==ESP_OK);lan.uri=delay_route.uri;lan.user_ctx=last_route.user_ctx;
 int before_delay=forwarded;sent_token=NULL;last_route.handler(&lan);assert(status==403&&forwarded==before_delay);
 sent_token=second;lan.content_len=1;last_route.handler(&lan);assert(status==403&&forwarded==before_delay);
 lan.content_len=0;last_route.handler(&lan);assert(forwarded==before_delay+1);
 httpd_uri_t duration_route={.uri="/music/duration",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&duration_route)==ESP_OK);lan.uri=duration_route.uri;lan.user_ctx=last_route.user_ctx;
 int before_duration=forwarded;sent_token=NULL;last_route.handler(&lan);assert(status==403&&forwarded==before_duration);
 sent_token=second;last_route.handler(&lan);assert(forwarded==before_duration+1);
 httpd_uri_t align_route={.uri="/music/alignment",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&align_route)==ESP_OK);lan.uri=align_route.uri;lan.user_ctx=last_route.user_ctx;
 int before_align=forwarded;sent_token=NULL;last_route.handler(&lan);assert(status==403&&forwarded==before_align);
 sent_token=second;last_route.handler(&lan);assert(forwarded==before_align+1);
 httpd_uri_t config_route={.uri="/calibration/data",.method=HTTP_POST,.handler=command};
 assert(shared_access_register_control((void *)2,&config_route)==ESP_OK);
 lan.uri=config_route.uri;lan.user_ctx=last_route.user_ctx;
 int prior=forwarded;last_route.handler(&lan);assert(forwarded==prior+1);
 lan.content_len=2;last_route.handler(&lan);assert(status==403&&forwarded==prior+1);
 lan.content_len=0;sent_token=first;last_route.handler(&lan);assert(status==403&&forwarded==prior+1);
 shared_access_stop_owner();assert(owner==-1);assert(shared_access_allow(&ap,false));
 ap.uri=config_route.uri;ap.user_ctx=last_route.user_ctx;last_route.handler(&ap);
 assert(status==403&&forwarded==prior+1);
 test_now_us+=SESSION_US+1;sent_token=second;assert(!shared_access_allow(&lan,false));assert(shared_access_allow(&lan,true));
 puts("Shared access passed: automatic unique sessions, exclusive ownership, unregistered observer Stop, lease expiry, release, guarded dispatch and expired-token rejection.");return 0;
}
