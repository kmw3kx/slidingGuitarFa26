#include "firmware_upload.h"
#include "shared_access.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define UPLOAD_CHUNK 4096
#define UPLOAD_TIMEOUT_US 120000000LL
static esp_err_t (*prepare_update)(void);
static void elf_hash(const esp_app_desc_t *app, char out[65]) {
    static const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i) { out[2*i]=hex[app->app_elf_sha256[i]>>4]; out[2*i+1]=hex[app->app_elf_sha256[i]&15]; }
    out[64]=0;
}
static bool version_text(const char *s,size_t capacity) {
    size_t n=0;
    while(n<capacity && s[n]) {
        unsigned char c=(unsigned char)s[n++];
        if(!isalnum(c)&&c!='.'&&c!='-'&&c!='_')return false;
    }
    return n>0&&n<capacity;
}
esp_err_t firmware_info_get(httpd_req_t *req) {
    const esp_app_desc_t *app=esp_app_get_description();
    const esp_partition_t *next=esp_ota_get_next_update_partition(NULL);
    char sha[65], body[512];elf_hash(app,sha);
    snprintf(body,sizeof(body),"{\"upload_supported\":%s,\"control_session_required\":%s,\"version\":\"%.32s\",\"project\":\"%.32s\",\"elf_sha256\":\"%s\",\"max_bytes\":%lu,\"free_heap\":%lu,\"uptime_ms\":%lld,\"reset_reason\":%d,\"wifi_clients_max\":2}",
        req->user_ctx ? "true" : "false",req->user_ctx ? "true" : "false",app->version,app->project_name,sha,(unsigned long)(next?next->size:0),(unsigned long)esp_get_free_heap_size(),
        (long long)(esp_timer_get_time()/1000),(int)esp_reset_reason());
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
static esp_err_t upload_post(httpd_req_t *req) {
    char marker[8], type[48], expected[33];
    if(httpd_req_get_hdr_value_str(req,"X-Setup-Request",marker,sizeof(marker))!=ESP_OK || strcmp(marker,"1"))
        return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the PowerShell Wi-Fi updater.");
    if(httpd_req_get_hdr_value_str(req,"Content-Type",type,sizeof(type))!=ESP_OK || strcmp(type,"application/octet-stream"))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Send the application .bin as application/octet-stream.");
    const esp_app_desc_t *current=esp_app_get_description();
    if(httpd_req_get_hdr_value_str(req,"X-Expected-Version",expected,sizeof(expected))!=ESP_OK || strcmp(expected,current->version)) {
        httpd_resp_set_status(req,"409 Conflict");return httpd_resp_sendstr(req,"Running version changed; check the device again before updating.");
    }
    const esp_partition_t *next=esp_ota_get_next_update_partition(NULL);
    const size_t prefix=sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t)+sizeof(esp_app_desc_t);
    if(!next || req->content_len<prefix || req->content_len>next->size)
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Image length does not fit the inactive application slot.");
    uint8_t *buffer=malloc(UPLOAD_CHUNK);
    if(!buffer)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Not enough memory for an update.");
    // Stops every owner and persists startup motion OFF before touching flash.
    esp_err_t err=prepare_update ? prepare_update() : ESP_ERR_INVALID_STATE;
    if(err!=ESP_OK) { free(buffer);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Could not stop outputs and save stopped startup mode."); }
    esp_ota_handle_t handle=0;bool opened=false;size_t received=0,first=0;
    const char *failure="Update failed; the existing boot image is retained.";
    const int64_t deadline=esp_timer_get_time()+UPLOAD_TIMEOUT_US;
    esp_app_desc_t offered={0};
    // Read the metadata before erasing an OTA slot. Reject wrong targets/projects.
    while(first<prefix) {
        int got=httpd_req_recv(req,(char *)buffer+first,prefix-first);
        if(got<=0 || esp_timer_get_time()>deadline) {err=ESP_FAIL;failure="Upload interrupted before image metadata arrived.";goto cleanup;}
        first+=(size_t)got;
    }
    const esp_image_header_t *header=(const esp_image_header_t *)buffer;
    memcpy(&offered,buffer+sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t),sizeof(offered));
    if(header->magic!=ESP_IMAGE_HEADER_MAGIC || header->chip_id!=ESP_CHIP_ID_ESP32 || offered.magic_word!=ESP_APP_DESC_MAGIC_WORD ||
        memcmp(offered.project_name,current->project_name,sizeof(offered.project_name)) || !version_text(offered.version,sizeof(offered.version))) {
        err=ESP_FAIL;failure="Wrong or malformed application image. Expected this ESP32 project.";goto cleanup;
    }
    err=esp_ota_begin(next,req->content_len,&handle);
    if(err!=ESP_OK)goto cleanup;
    opened=true;err=esp_ota_write(handle,buffer,first);received=first;
    while(err==ESP_OK && received<req->content_len) {
        if(esp_timer_get_time()>deadline) {err=ESP_ERR_TIMEOUT;break;}
        size_t count=req->content_len-received;if(count>UPLOAD_CHUNK)count=UPLOAD_CHUNK;
        int got=httpd_req_recv(req,(char *)buffer,count);
        if(got<=0) {err=ESP_FAIL;failure="Upload interrupted. Existing firmware remains selected; retry after reconnecting.";break;}
        err=esp_ota_write(handle,buffer,(size_t)got);received+=(size_t)got;
    }
    if(err!=ESP_OK)goto cleanup;
    err=esp_ota_end(handle);opened=false; // End frees the handle, including validation failure.
    if(err!=ESP_OK) {failure="Image validation failed. Existing firmware remains selected.";goto cleanup;}
    err=esp_ota_set_boot_partition(next);
    if(err!=ESP_OK)goto cleanup;
    free(buffer);
    char sha[65],body[192];elf_hash(&offered,sha);
    snprintf(body,sizeof(body),"{\"installed\":true,\"version\":\"%.32s\",\"elf_sha256\":\"%s\",\"restarting\":true}",offered.version,sha);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_sendstr(req,body);
    vTaskDelay(pdMS_TO_TICKS(1500));esp_restart();return ESP_OK;
cleanup:
    if(opened)esp_ota_abort(handle);
    free(buffer);
    return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,failure);
}
esp_err_t firmware_upload_register(httpd_handle_t server,esp_err_t (*prepare)(void)) {
    prepare_update=prepare;
    const httpd_uri_t info={.uri="/firmware/info",.method=HTTP_GET,.handler=firmware_info_get,.user_ctx=(void *)1};
    const httpd_uri_t upload={.uri="/firmware/update",.method=HTTP_POST,.handler=upload_post};
    esp_err_t err=httpd_register_uri_handler(server,&info);
    // Keep the existing control mutex for the complete stopped update transaction.
    return err==ESP_OK ? shared_access_register_control(server,&upload) : err;
}
