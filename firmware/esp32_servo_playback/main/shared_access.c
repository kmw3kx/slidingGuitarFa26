#include "servo_channel.h"
#include "shared_access.h"
#include "motor_control.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#define CLIENTS 8
#define OWNER_US 3000000LL
#define SESSION_US 86400000000LL
typedef struct { char token[33]; int64_t until; } client_t;
static client_t clients[CLIENTS];
static SemaphoreHandle_t lock;
static httpd_handle_t setup_server;
static int owner=-1;
static int64_t owner_until;
static esp_timer_handle_t watchdog;
static bool equal_secret(const char *a,const char *b,size_t length) {
    unsigned diff=0;for(size_t i=0;i<length;i++)diff|=(unsigned char)a[i]^(unsigned char)b[i];return diff==0;
}
static bool request_marker(httpd_req_t *r) {
    char value[4];return httpd_req_get_hdr_value_str(r,"X-Setup-Request",value,sizeof(value))==ESP_OK&&!strcmp(value,"1");
}
static bool marker(httpd_req_t *r) {
    return r->content_len==0&&request_marker(r);
}
static int client(httpd_req_t *r,int64_t now) {
    char value[33]={0};
    if(httpd_req_get_hdr_value_str(r,"X-Control-Token",value,sizeof(value))!=ESP_OK||strlen(value)!=32)return -1;
    for(int i=0;i<CLIENTS;i++)if(clients[i].until>now&&equal_secret(value,clients[i].token,32))return i;
    return -1;
}
static void expire_locked(int64_t now) {
    if(owner>=0&&now>=owner_until){motor_control_stop();owner=-1;owner_until=0;}
}
static void timer_tick(void *unused) {
    (void)unused;xSemaphoreTakeRecursive(lock,portMAX_DELAY);expire_locked(esp_timer_get_time());xSemaphoreGiveRecursive(lock);
}
static esp_err_t reply(httpd_req_t *r,const char *body,const char *status) {
    httpd_resp_set_status(r,status);httpd_resp_set_type(r,"application/json");httpd_resp_set_hdr(r,"Cache-Control","no-store");return httpd_resp_sendstr(r,body);
}
static esp_err_t state_get(httpd_req_t *r) {
    char body[160];int64_t now=esp_timer_get_time();xSemaphoreTakeRecursive(lock,portMAX_DELAY);expire_locked(now);int id=client(r,now);
    snprintf(body,sizeof(body),"{\"setup\":%s,\"paired\":%s,\"owns_control\":%s,\"occupied\":%s}",r->handle==setup_server?"true":"false",id>=0?"true":"false",id>=0&&id==owner?"true":"false",owner>=0?"true":"false");
    xSemaphoreGiveRecursive(lock);return reply(r,body,"200 OK");
}
static esp_err_t session_post(httpd_req_t *r) {
    if(!marker(r))return reply(r,"{\"error\":\"Use the control page.\"}","403 Forbidden");
    int64_t now=esp_timer_get_time();xSemaphoreTakeRecursive(lock,portMAX_DELAY);expire_locked(now);
    int id=client(r,now);
    if(id<0)for(int i=0;i<CLIENTS;i++)if(clients[i].until<=now&&i!=owner){id=i;break;}
    if(id<0){
        // Recycle the oldest inactive browser session; never evict the operator.
        for(int i=0;i<CLIENTS;i++)if(i!=owner&&(id<0||clients[i].until<clients[id].until))id=i;
        clients[id].until=0;
    }
    if(clients[id].until<=now){uint32_t bytes[4];esp_fill_random(bytes,sizeof(bytes));snprintf(clients[id].token,sizeof(clients[id].token),"%08" PRIx32 "%08" PRIx32 "%08" PRIx32 "%08" PRIx32,bytes[0],bytes[1],bytes[2],bytes[3]);}
    clients[id].until=now+SESSION_US;char body[56];snprintf(body,sizeof(body),"{\"token\":\"%s\"}",clients[id].token);
    xSemaphoreGiveRecursive(lock);return reply(r,body,"200 OK");
}
static esp_err_t control_post(httpd_req_t *r) {
    if(!marker(r))return reply(r,"{\"error\":\"Use the control page.\"}","403 Forbidden");
    int64_t now=esp_timer_get_time();xSemaphoreTakeRecursive(lock,portMAX_DELAY);expire_locked(now);int id=client(r,now);
    if(id<0){xSemaphoreGiveRecursive(lock);return reply(r,"{\"error\":\"Browser session expired. Reload the page.\"}","403 Forbidden");}
    bool release=!strcmp(r->uri,"/access/release"),claim=!strcmp(r->uri,"/access/claim");
    if(release){if(owner==id){motor_control_stop();owner=-1;owner_until=0;}}
    else if(owner>=0&&owner!=id){xSemaphoreGiveRecursive(lock);return reply(r,"{\"error\":\"Another page is using the controls. Stop motion before switching operators.\"}","409 Conflict");}
    else if(owner<0&&!claim){xSemaphoreGiveRecursive(lock);return reply(r,"{\"error\":\"Control connection expired. Try the action again.\"}","409 Conflict");}
    else {
        if(owner!=id&&motor_control_stop()!=ESP_OK){xSemaphoreGiveRecursive(lock);return reply(r,"{\"error\":\"Unable to stop outputs.\"}","409 Conflict");}
        owner=id;owner_until=now+OWNER_US;clients[id].until=now+SESSION_US;
    }
    xSemaphoreGiveRecursive(lock);return state_get(r);
}
bool shared_access_allow(httpd_req_t *r,bool stop) {
    if(!lock)return false;
    int64_t now=esp_timer_get_time();xSemaphoreTakeRecursive(lock,portMAX_DELAY);expire_locked(now);int id=client(r,now);
    // Private AP compatibility keeps the existing PowerShell retry workflow usable while idle.
    bool trusted=r->handle==setup_server;
    bool allowed=stop ? true : (id>=0&&owner==id)||(trusted&&owner<0);
    if(allowed&&id>=0)clients[id].until=now+SESSION_US;
    xSemaphoreGiveRecursive(lock);return allowed;
}
void shared_access_stop_owner(void) {
    if(!lock)return;
    xSemaphoreTakeRecursive(lock,portMAX_DELAY);motor_control_stop();owner=-1;owner_until=0;xSemaphoreGiveRecursive(lock);
}
bool shared_access_has_owner(void) {
    if(!lock)return false;
    xSemaphoreTakeRecursive(lock,portMAX_DELAY);bool active=owner>=0;xSemaphoreGiveRecursive(lock);return active;
}
esp_err_t shared_access_init(void) {
    lock=xSemaphoreCreateRecursiveMutex();if(!lock)return ESP_ERR_NO_MEM;
    const esp_timer_create_args_t args={.callback=timer_tick,.name="control_access"};
    esp_err_t err=esp_timer_create(&args,&watchdog);if(err==ESP_OK)err=esp_timer_start_periodic(watchdog,100000);return err;
}
esp_err_t shared_access_register(httpd_handle_t server,bool setup) {
    if(setup)setup_server=server;
    const httpd_uri_t routes[]={
        {.uri="/access/state",.method=HTTP_GET,.handler=state_get},
        {.uri="/access/session",.method=HTTP_POST,.handler=session_post},
        {.uri="/access/claim",.method=HTTP_POST,.handler=control_post},
        {.uri="/access/keepalive",.method=HTTP_POST,.handler=control_post},
        {.uri="/access/release",.method=HTTP_POST,.handler=control_post}};
    for(unsigned i=0;i<sizeof(routes)/sizeof(routes[0]);i++){esp_err_t err=httpd_register_uri_handler(server,&routes[i]);if(err!=ESP_OK)return err;}return ESP_OK;
}

typedef struct { esp_err_t (*handler)(httpd_req_t *); bool write; } guarded_route_t;
static guarded_route_t guarded[80];
static unsigned guarded_count;
static esp_err_t dispatch_control(httpd_req_t *r) {
    guarded_route_t *route=r->user_ctx;
    xSemaphoreTakeRecursive(lock,portMAX_DELAY);
    // Firmware upload is the only control request with a binary body.
    bool marked=!strcmp(r->uri,"/firmware/update")?request_marker(r):marker(r);
    bool allowed=!route->write||(marked&&shared_access_allow(r,!strcmp(r->uri,"/motor/stop")));
    // Unlike the AP retry route, replacing all calibration always requires a live owner.
    if (allowed && route->write && !strcmp(r->uri, "/calibration/data"))
        allowed = owner >= 0 && client(r, esp_timer_get_time()) == owner;
    if(allowed&&route->write&&!strncmp(r->uri,"/strum/",7)&&strcmp(r->uri,"/strum/select")){
        char channel[3]={0};
        allowed=httpd_req_get_hdr_value_str(r,"X-Servo-Channel",channel,sizeof(channel))==ESP_OK&&
            channel[0]>='0'&&channel[0]<'0'+SERVO_CHANNEL_COUNT&&channel[1]=='\0'&&
            (unsigned)(channel[0]-'0')==servo_channel_get();
    }
    esp_err_t result=allowed?route->handler(r):reply(r,"{\"error\":\"Another page is using the controls, or the connection expired. Try again.\"}","403 Forbidden");
    if(allowed&&!strcmp(r->uri,"/motor/stop")){owner=-1;owner_until=0;}
    xSemaphoreGiveRecursive(lock);return result;
}
esp_err_t shared_access_register_control(httpd_handle_t server,const httpd_uri_t *route) {
    if(route->method!=HTTP_POST&&strncmp(route->uri,"/strum/",7)&&strcmp(route->uri,"/calibration/data"))return httpd_register_uri_handler(server,route);
    if(guarded_count>=80)return ESP_ERR_NO_MEM;
    guarded_route_t *entry=&guarded[guarded_count++];entry->handler=route->handler;entry->write=route->method==HTTP_POST;
    httpd_uri_t wrapped=*route;wrapped.handler=dispatch_control;wrapped.user_ctx=entry;
    return httpd_register_uri_handler(server,&wrapped);
}
