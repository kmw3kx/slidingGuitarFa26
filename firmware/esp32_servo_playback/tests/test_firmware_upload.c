#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
int64_t test_now_us;int fake_task_ok=1;
#include "../main/firmware_upload.c"
static esp_app_desc_t current;
static uint8_t payload[8192];static size_t cursor,written;
static int status,prepared,began,ended,aborted,selected,restarted,fail_step,truncate_at,expired;
static const char *marker,*type,*expected;static char response[1024];
static const esp_partition_t slot={.size=16384};
const esp_app_desc_t *esp_app_get_description(void){return &current;}
const esp_partition_t *esp_ota_get_next_update_partition(const void *p){(void)p;return &slot;}
uint32_t esp_get_free_heap_size(void){return 100000;}
int esp_reset_reason(void){return 1;}
void esp_restart(void){++restarted;assert(selected);}
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *req,const char *key,char *out,size_t n){(void)req;const char *v=!strcmp(key,"X-Setup-Request")?marker:!strcmp(key,"Content-Type")?type:expected;if(!v||strlen(v)>=n)return ESP_FAIL;strcpy(out,v);return ESP_OK;}
int httpd_req_recv(httpd_req_t *req,char *out,size_t n){assert(prepared);if(truncate_at>0&&cursor>=(size_t)truncate_at)return -1;if(n>73)n=73;if(n>req->content_len-cursor)n=req->content_len-cursor;memcpy(out,payload+cursor,n);cursor+=n;if(expired)test_now_us+=121000000;return (int)n;}
esp_err_t httpd_resp_set_type(httpd_req_t *req,const char *s){(void)req;(void)s;return ESP_OK;}
esp_err_t httpd_resp_set_hdr(httpd_req_t *req,const char *k,const char *v){(void)req;(void)k;(void)v;return ESP_OK;}
esp_err_t httpd_resp_set_status(httpd_req_t *req,const char *s){(void)req;status=atoi(s);return ESP_OK;}
esp_err_t httpd_resp_sendstr(httpd_req_t *req,const char *s){(void)req;snprintf(response,sizeof(response),"%s",s);return ESP_OK;}
esp_err_t httpd_resp_send_err(httpd_req_t *req,int code,const char *s){status=code;return httpd_resp_sendstr(req,s);}
esp_err_t httpd_register_uri_handler(httpd_handle_t s,const httpd_uri_t *u){assert(s&&u->uri&&u->handler);return ESP_OK;}
esp_err_t shared_access_register_control(httpd_handle_t s,const httpd_uri_t *u){assert(s&&u->method==HTTP_POST&&!strcmp(u->uri,"/firmware/update"));return ESP_OK;}
esp_err_t esp_ota_begin(const esp_partition_t *p,size_t n,esp_ota_handle_t *h){assert(prepared&&p==&slot&&n<=slot.size);++began;*h=1;return fail_step==1?ESP_FAIL:ESP_OK;}
esp_err_t esp_ota_write(esp_ota_handle_t h,const void *b,size_t n){assert(h==1&&began&&!ended&&b);written+=n;return fail_step==2?ESP_FAIL:ESP_OK;}
esp_err_t esp_ota_end(esp_ota_handle_t h){assert(h==1&&began&&!ended);++ended;return fail_step==3?ESP_FAIL:ESP_OK;}
esp_err_t esp_ota_abort(esp_ota_handle_t h){assert(h==1&&began&&!ended);++aborted;return ESP_OK;}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p){assert(p==&slot&&ended&&written==sizeof(payload));if(fail_step==4)return ESP_FAIL;++selected;return ESP_OK;}
static esp_err_t prepare(void){++prepared;return fail_step==5?ESP_FAIL:ESP_OK;}
static httpd_req_t reset(void){
 memset(&current,0,sizeof(current));current.magic_word=ESP_APP_DESC_MAGIC_WORD;strcpy(current.project_name,"esp32_ota");strcpy(current.version,"1.0.26-servo");
 memset(payload,0,sizeof(payload));esp_image_header_t *h=(void *)payload;h->magic=ESP_IMAGE_HEADER_MAGIC;h->chip_id=ESP_CHIP_ID_ESP32;
 esp_app_desc_t next=current;strcpy(next.version,"1.0.27-servo");memcpy(payload+32,&next,sizeof(next));
 cursor=written=0;status=200;prepared=began=ended=aborted=selected=restarted=fail_step=truncate_at=expired=0;test_now_us=0;response[0]=0;
 marker="1";type="application/octet-stream";expected=current.version;prepare_update=prepare;
 return (httpd_req_t){.content_len=sizeof(payload),.user_ctx=(void *)1};
}
int main(void){
 assert(sizeof(esp_image_header_t)==24&&sizeof(esp_app_desc_t)==256);
 httpd_req_t req=reset();assert(firmware_upload_register((void *)1,prepare)==ESP_OK);upload_post(&req);assert(status==200&&prepared==1&&began==1&&selected==1&&restarted==1&&!aborted);assert(strstr(response,"1.0.27-servo"));
 req=reset();marker=NULL;upload_post(&req);assert(status==403&&!prepared&&!began);
 req=reset();type="text/plain";upload_post(&req);assert(status==400&&!began);
 req=reset();expected="stale";upload_post(&req);assert(status==409&&!began);
 req=reset();req.content_len=20000;upload_post(&req);assert(status==400&&!began);
 req=reset();req.content_len=16;upload_post(&req);assert(status==400&&!began);
 for(unsigned variant=0;variant<4;++variant){req=reset();if(variant==0)payload[0]=0;else if(variant==1)payload[12]=9;else if(variant==2)payload[80]='x';else payload[48]='"';upload_post(&req);assert(status==500&&!began&&!selected&&!restarted);}
 for(int step=1;step<=5;++step){req=reset();fail_step=step;upload_post(&req);assert(status==500&&!selected&&!restarted);assert(aborted==(step==2));}
 req=reset();truncate_at=500;upload_post(&req);assert(status==500&&aborted&&!selected);
 req=reset();expired=1;upload_post(&req);assert(status==500&&!began&&!selected);
 req=reset();firmware_info_get(&req);assert(strstr(response,"\"upload_supported\":true"));req.user_ctx=NULL;firmware_info_get(&req);assert(strstr(response,"\"upload_supported\":false"));
 puts("Wi-Fi upload passed: fragmented transfer, metadata and bounds, stopped preparation, stale version, interrupted/failed writes, validation before boot selection and read-only diagnostics metadata.");return 0;
}
