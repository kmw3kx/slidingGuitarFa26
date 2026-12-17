// Request checks, ticket parsing and replies shared by the HTTP handlers.
#include "web/web_internal.h"


bool motor_request_allowed(httpd_req_t *req)
{
    char marker[8];
    return req->content_len == 0 &&
        httpd_req_get_hdr_value_str(req, "X-Setup-Request", marker, sizeof(marker)) == ESP_OK &&
        strcmp(marker, "1") == 0 && shared_access_allow(req, strcmp(req->uri,"/motor/stop")==0);
}

esp_err_t motor_reply(httpd_req_t *req, esp_err_t err)
{
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (err == ESP_ERR_INVALID_STATE) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Hold ended or drive unavailable. Release, wait briefly, and press again.");
    }
    if (err != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Motor command failed. Drive is off.");
    return httpd_resp_sendstr(req, "OK");
}

bool request_named_ticket(httpd_req_t *req, const char *header, uint32_t *ticket)
{
    char text[9];
    if (httpd_req_get_hdr_value_str(req, header, text, sizeof(text)) != ESP_OK || strlen(text) != 8) return false;
    for (int i = 0; i < 8; ++i) if (!isxdigit((unsigned char)text[i])) return false;
    *ticket = (uint32_t)strtoul(text, NULL, 16);
    return *ticket != 0;
}

bool request_ticket(httpd_req_t *req, uint32_t *ticket)
{
    return request_named_ticket(req, "X-Motor-Ticket", ticket);
}
bool request_saved_slot(httpd_req_t *req, unsigned *slot)
{
    char text[2];
    if (httpd_req_get_hdr_value_str(req, "X-Note-Slot", text, sizeof(text)) != ESP_OK ||
        (text[0] < '1' || text[0] >= '1' + CHORD_SLOT_COUNT || text[1] != '\0')) return false;
    *slot = (unsigned)(text[0] - '1');
    return true;
}

bool strum_numbers(httpd_req_t *req,const char *header,unsigned *values,unsigned count) {
    char text[160];
    if(httpd_req_get_hdr_value_str(req,header,text,sizeof(text))!=ESP_OK) return false;
    char *next=text;
    for(unsigned i=0;i<count;++i) {
        if(!isdigit((unsigned char)*next)) return false;
        char *end; unsigned long value=strtoul(next,&end,10);
        if(value>UINT32_MAX || (i+1<count ? *end!=',' : *end!='\0')) return false;
        values[i]=(unsigned)value; next=end+1;
    }
    return true;
}
esp_err_t strum_result(httpd_req_t *req,esp_err_t err) {
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(err!=ESP_OK) {
        httpd_resp_set_status(req,err==ESP_ERR_INVALID_ARG ? "400 Bad Request" : "409 Conflict");
        return httpd_resp_sendstr(req,err==ESP_ERR_INVALID_ARG ?
            "Check the region boundaries and limits. Prepare the selected start before strumming." :
            "Tuning session stopped, busy, or unavailable. Check servo status, then enable tuning again.");
    }
    return httpd_resp_sendstr(req,"OK");
}
