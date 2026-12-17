// HTTP handlers: servo test, Strum lab, pair and chord strumming.
#include "web/web_internal.h"


static esp_err_t servo_reply(httpd_req_t *req, esp_err_t err)
{
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (err == ESP_ERR_INVALID_ARG)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose different endpoints within the saved servo travel limits.");
    if (err != ESP_OK) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Servo test unavailable or canceled. Check servo status, then enable the servo test again.");
    }
    return httpd_resp_sendstr(req, "OK");
}

esp_err_t servo_arm_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    esp_err_t err = motor_control_servo_arm(&ticket);
    if (err != ESP_OK) return servo_reply(req, err);
    char body[64];
    snprintf(body, sizeof(body), "{\"ticket\":\"%08" PRIx32 "\"}", ticket);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}
esp_err_t servo_test_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket; char a[5], b[5]; unsigned a_us,b_us;
    if (!request_named_ticket(req, "X-Servo-Ticket", &ticket) ||
        httpd_req_get_hdr_value_str(req, "X-Servo-A", a, sizeof(a)) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "X-Servo-B", b, sizeof(b)) != ESP_OK || !servo_pulse_parse(a,&a_us) || !servo_pulse_parse(b,&b_us))
        return servo_reply(req, ESP_ERR_INVALID_ARG);
    return servo_reply(req, motor_control_servo_test(ticket, a_us, b_us));
}
esp_err_t servo_retry_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the control page.");
    esp_err_t err = motor_control_stop();
    if (err == ESP_OK) err = excitation_retry();
    return strum_result(req, err);
}
static bool strum_config_request(httpd_req_t *req,strum_settings_t *value) {
    unsigned v[11]; if(!strum_numbers(req,"X-Strum-Config",v,11)) return false;
    *value=(strum_settings_t){.schema=STRUM_SCHEMA,.low_a=v[0],.low_b=v[1],.high_a=v[2],.high_b=v[3],
        .profile=v[4],.duration_ms=v[5],.dwell_ms=v[6],.pause_ms=v[7],.repeats=v[8],.reverse=v[9],.target=v[10]};
    return strum_settings_fit(value,servo_travel_get());
}
esp_err_t strum_settings_get(httpd_req_t *req) {
    strum_settings_t s=strum_settings_saved(); servo_travel_limits_t limits=servo_travel_get();
    servo_angle_reference_t angles=servo_angles_get(); char body[768];
    snprintf(body,sizeof(body),"{\"channel\":%u,\"valid\":%s,\"low\":[%u,%u],\"high\":[%u,%u],\"profile\":%u,\"duration_ms\":%u,\"dwell_ms\":%u,\"pause_ms\":%u,\"repeats\":%u,\"reverse\":%u,\"target\":%u,\"travel_min_us\":%u,\"travel_max_us\":%u,\"travel_saved\":%s,\"angle_zero_us\":%u,\"angle_180_us\":%u,\"angles_saved\":%s}",
        servo_channel_get(),strum_settings_fit(&s,limits) ? "true":"false",(unsigned)s.low_a,(unsigned)s.low_b,(unsigned)s.high_a,(unsigned)s.high_b,
        (unsigned)s.profile,(unsigned)s.duration_ms,(unsigned)s.dwell_ms,(unsigned)s.pause_ms,(unsigned)s.repeats,(unsigned)s.reverse,(unsigned)s.target,
        (unsigned)limits.min_us,(unsigned)limits.max_us,servo_travel_is_saved() ? "true":"false",
        (unsigned)angles.zero_us,(unsigned)angles.half_turn_us,servo_angles_is_saved() ? "true":"false");
    httpd_resp_set_type(req,"application/json"); httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
esp_err_t strum_select_post(httpd_req_t *req) {
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    unsigned channel;
    if(!strum_numbers(req,"X-Servo-Channel",&channel,1)||channel>=SERVO_CHANNEL_COUNT)return strum_result(req,ESP_ERR_INVALID_ARG);
    esp_err_t err=motor_control_stop();if(err!=ESP_OK)return strum_result(req,err);
    unsigned old=servo_channel_get();servo_channel_select(channel);
    esp_err_t travel=servo_travel_load(),angles=servo_angles_load(),arc=strum_settings_load();
    if(travel!=ESP_OK||angles!=ESP_OK||arc!=ESP_OK){
        servo_channel_select(old);servo_travel_load();servo_angles_load();strum_settings_load();
        return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Could not load this servo's saved settings. Outputs remain off.");
    }
    return strum_settings_get(req);
}
esp_err_t strum_state_get(httpd_req_t *req) {
    strum_runtime_t run=motor_control_strum_state(); excitation_state_t servo=excitation_state(); char body[1024];
    int64_t remaining=run.plan.deadline_us-esp_timer_get_time();
    snprintf(body,sizeof(body),"{\"channel\":%u,\"session\":%s,\"phase\":\"%s\",\"command_us\":%u,\"stroke\":%u,\"count\":%u,\"available\":%s,\"enabled\":%s,\"pending\":%s,\"error\":%d,\"error_name\":\"%s\",\"error_stage\":\"%s\",\"recovering\":%s,\"failures\":%u,\"retries\":%u,\"first_error\":%d,\"first_error_stage\":\"%s\",\"remaining_ms\":%lld,\"pair_mask\":%u,\"pair_ready\":%s,\"pair_commands\":[%u,%u,%u,%u,%u,%u],\"chord_active\":%s,\"chord_phase\":\"%s\",\"chord_message\":\"%s\"}",
        servo_channel_get(),run.session ? "true":"false",strum_phase_name(run.plan.phase),run.plan.command_us,run.plan.stroke,run.plan.count,
        servo.available ? "true":"false",servo.enabled ? "true":"false",servo.pending ? "true":"false",(int)servo.error,
        esp_err_to_name(servo.error),servo.error_stage ? servo.error_stage : "none",
        servo.recovering ? "true":"false",servo.failures,servo.retries,
        (int)servo.first_error,servo.first_error_stage ? servo.first_error_stage : "none",
        (long long)(remaining>0 ? remaining/1000 : 0),run.pair_mask,run.pair_ready?"true":"false",run.pair_commands[0],run.pair_commands[1],run.pair_commands[2],run.pair_commands[3],run.pair_commands[4],run.pair_commands[5],run.chord_active?"true":"false",run.chord_phase,run.chord_message);
    httpd_resp_set_type(req,"application/json"); httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
esp_err_t pair_settings_get(httpd_req_t *req){
    char body[1536];size_t used=(size_t)snprintf(body,sizeof(body),"{\"servos\":[");
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
        strum_settings_t settings;servo_travel_limits_t limits;servo_angle_reference_t angles;unsigned start=0,end=0;
        esp_err_t a=strum_settings_read(i,&settings),b=servo_travel_read(i,&limits),c=servo_angles_read(i,&angles);
        bool valid=a==ESP_OK&&b==ESP_OK&&c==ESP_OK&&strum_settings_fit(&settings,limits)&&strum_region(&settings,&start,&end);
        used+=(size_t)snprintf(body+used,sizeof(body)-used,"%s{\"channel\":%u,\"valid\":%s,\"start_us\":%u,\"end_us\":%u,\"angle_zero_us\":%u,\"angle_180_us\":%u}",i?",":"",i,valid?"true":"false",start,end,(unsigned)angles.zero_us,(unsigned)angles.half_turn_us);
    }
    snprintf(body+used,sizeof(body)-used,"]}");httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");return httpd_resp_sendstr(req,body);
}
esp_err_t pair_prepare_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    unsigned config[2];uint32_t ticket;
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket)||!strum_numbers(req,"X-Pair-Config",config,2)||!servo_pair_mask_valid(config[0]))return strum_result(req,ESP_ERR_INVALID_ARG);
    strum_settings_t settings[SERVO_CHANNEL_COUNT]={0};servo_travel_limits_t limits[SERVO_CHANNEL_COUNT]={0};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(config[0]&(1U<<i)){
        if(strum_settings_read(i,&settings[i])!=ESP_OK||servo_travel_read(i,&limits[i])!=ESP_OK||!strum_settings_fit(&settings[i],limits[i]))
            return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Save a valid arc for each selected servo first.");
    }
    return strum_result(req,motor_control_pair_prepare(ticket,config[0],settings,limits,config[1]));
}
esp_err_t pair_start_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;
    // Missing count keeps the .32 single-sweep request compatible.
    unsigned count=1;
    if(httpd_req_get_hdr_value_len(req,"X-Strum-Count")&&(!strum_numbers(req,"X-Strum-Count",&count,1)||count>1))return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,request_named_ticket(req,"X-Strum-Ticket",&ticket)?motor_control_pair_start(ticket,count):ESP_ERR_INVALID_STATE);
}

esp_err_t strum_arm_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket; esp_err_t err=motor_control_strum_arm(&ticket);
    if(err!=ESP_OK) return strum_result(req,err);
    char body[48]; snprintf(body,sizeof(body),"{\"ticket\":\"%08" PRIx32 "\"}",ticket);
    httpd_resp_set_type(req,"application/json"); httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
esp_err_t strum_keepalive_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;
    return strum_result(req,request_named_ticket(req,"X-Strum-Ticket",&ticket) ? motor_control_strum_keepalive(ticket) : ESP_ERR_INVALID_STATE);
}
esp_err_t strum_position_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket; unsigned p[3];
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket) || !strum_numbers(req,"X-Strum-Position",p,3)) return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_strum_position(ticket,p[0],p[1],p[2]));
}
esp_err_t strum_nudge_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket; unsigned p[3];
    // magnitude, direction (0=lower,1=higher), explicit exploration (0/1).
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket) || !strum_numbers(req,"X-Strum-Nudge",p,3) ||
        (p[0]!=5 && p[0]!=25) || p[1]>1 || p[2]>1) return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_strum_nudge(ticket,p[1] ? (int)p[0] : -(int)p[0],p[2]!=0));
}
esp_err_t strum_travel_post(httpd_req_t *req) {
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Travel restrictions were removed. Reload the page and set your Sweep arc directly.");
}
esp_err_t strum_angles_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    unsigned p[2];
    if(!strum_numbers(req,"X-Servo-Angles",p,2)) return strum_result(req,ESP_ERR_INVALID_ARG);
    servo_angle_reference_t angles={p[0],p[1]};
    if(!servo_angles_valid(angles)) return strum_result(req,ESP_ERR_INVALID_ARG);
    esp_err_t err=motor_control_stop();
    if(err==ESP_OK) err=servo_angles_save(angles);
    if(err!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Angle references were not saved. Existing references remain active.");
    return strum_settings_get(req);
}
esp_err_t strum_start_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket; strum_settings_t s; unsigned count;
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket) || !strum_config_request(req,&s) || !strum_numbers(req,"X-Strum-Count",&count,1)) return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_strum_start(ticket,&s,count));
}
esp_err_t strum_save_post(httpd_req_t *req) {
    if(!motor_request_allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    strum_settings_t s;
    if(!strum_config_request(req,&s)) return strum_result(req,ESP_ERR_INVALID_ARG);
    esp_err_t err=motor_control_stop();
    if(err==ESP_OK) err=strum_settings_save(&s);
    if(err!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Could not save tuning settings. Output is stopped; retry saving.");
    return strum_settings_get(req);
}


esp_err_t chord_pair_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    unsigned slot,config[2];uint32_t ticket;
    if(!request_saved_slot(req,&slot)||!request_ticket(req,&ticket)||!strum_numbers(req,"X-Pair-Config",config,2)||!servo_pair_mask_valid(config[0]))
        return strum_result(req,ESP_ERR_INVALID_ARG);
    strum_settings_t settings[SERVO_CHANNEL_COUNT]={0};servo_travel_limits_t limits[SERVO_CHANNEL_COUNT]={0};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(config[0]&(1U<<i)){
        if(strum_settings_read(i,&settings[i])!=ESP_OK||servo_travel_read(i,&limits[i])!=ESP_OK||!strum_settings_fit(&settings[i],limits[i]))
            return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Save a valid arc for each selected servo first.");
    }
    esp_err_t err=motor_control_chord_pair(ticket,saved_position_get(slot),config[0],settings,limits,config[1]);
    if(err!=ESP_OK){
        httpd_resp_set_hdr(req,"Cache-Control","no-store");
        httpd_resp_set_status(req,err==ESP_ERR_INVALID_ARG?"400 Bad Request":"409 Conflict");
        return httpd_resp_sendstr(req,err==ESP_ERR_INVALID_ARG?
            "Check the selected pair, saved arcs and sweep time.":
            "Sequence unavailable. Calibrate the rail, clear faults and choose a saved chord inside its travel. Stop other motion and try again.");
    }
    char body[48];snprintf(body,sizeof(body),"{\"ticket\":\"%08" PRIx32 "\"}",ticket);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}

esp_err_t music_state_get(httpd_req_t *req){
    music_state_t s=motor_control_music_state();excitation_state_t servo=excitation_state();char body[768];
    snprintf(body,sizeof(body),"{\"active\":%s,\"mask\":%u,\"bpm\":%u,\"strokes\":%u,\"beats_per_stroke\":%u,\"pattern\":%u,\"last_group_mask\":%u,\"delay_ms\":%u,\"active_delay_ms\":%u,\"duration_ms\":%u,\"active_duration_ms\":%u,\"alignment_pct\":%u,\"active_alignment_pct\":%u,\"order\":%u,\"active_order\":%u,\"active_step\":%u,\"pick_duration_limit\":%u,\"offset_ms\":%d,\"clock_us\":%lld,\"start_us\":%lld,\"bar_us\":%lld,\"available\":%s,\"message\":\"%s\"}",
        s.active?"true":"false",s.mask,s.bpm,s.strokes,s.beats_per_stroke,s.pattern,s.last_group_mask,s.delay_ms,s.active_delay_ms,s.duration_ms,s.active_duration_ms,s.alignment_pct,s.active_alignment_pct,s.order,s.active_order,s.active_step,s.pick_duration_limit,s.offset_ms,(long long)s.clock_us,(long long)s.start_us,(long long)s.bar_us,
        servo.available&&servo.error==ESP_OK?"true":"false",s.message);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");return httpd_resp_sendstr(req,body);
}
esp_err_t music_start_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;unsigned v[4],beats=4,pattern=MUSIC_PATTERN_TOGETHER,delay_ms=30,alignment_pct=0,order=MUSIC_ORDER_ASCENDING;
    if(httpd_req_get_hdr_value_len(req,"X-Music-Order") &&
       (!strum_numbers(req,"X-Music-Order",&order,1)||order>MUSIC_ORDER_ALTERNATE))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(httpd_req_get_hdr_value_len(req,"X-Music-Pattern") &&
       (!strum_numbers(req,"X-Music-Pattern",&pattern,1)||pattern>MUSIC_PATTERN_PICKING))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(httpd_req_get_hdr_value_len(req,"X-Music-Delay") &&
       (!strum_numbers(req,"X-Music-Delay",&delay_ms,1)||delay_ms>80))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(httpd_req_get_hdr_value_len(req,"X-Music-Alignment") &&
       (!strum_numbers(req,"X-Music-Alignment",&alignment_pct,1)||alignment_pct>100))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(httpd_req_get_hdr_value_len(req,"X-Music-Beats") &&
       (!strum_numbers(req,"X-Music-Beats",&beats,1)||(beats!=2&&beats!=4)))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket)||!strum_numbers(req,"X-Music-Config",v,4)||!v[0]||v[0]>SERVO_CHANNEL_MASK||v[3]>1000)
        return strum_result(req,ESP_ERR_INVALID_ARG);
    music_pick_config_t pick={0};
    if(pattern==MUSIC_PATTERN_PICKING&&(!strum_numbers(req,"X-Music-Steps",pick.steps,8)||
       !strum_numbers(req,"X-Music-Accents",&pick.accents,1)))return strum_result(req,ESP_ERR_INVALID_ARG);
    if(pattern==MUSIC_PATTERN_PICKING){
        unsigned limit=motor_control_pick_duration_limit(&pick,v[1]),used=0;
        for(unsigned step=0;step<8;step++)used|=pick.steps[step];
        if(!limit||used!=v[0])return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Choose valid strings for the eight-step pattern.");
        if(v[2]>limit)return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Shorten sweep time so each arm can finish before its next note.");
    }
    strum_settings_t settings[SERVO_CHANNEL_COUNT]={0};servo_travel_limits_t limits[SERVO_CHANNEL_COUNT]={0};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(v[0]&(1U<<i)){
        if(strum_settings_read(i,&settings[i])!=ESP_OK||servo_travel_read(i,&limits[i])!=ESP_OK||!strum_settings_fit(&settings[i],limits[i]))
            return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Save a valid arc for each selected servo first.");
    }
    return strum_result(req,motor_control_music_start(ticket,v[0],v[1],v[2],(int)v[3]-500,settings,limits,beats,pattern,delay_ms,alignment_pct,order,&pick));
}

esp_err_t music_delay_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;unsigned delay_ms;
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket)||!strum_numbers(req,"X-Music-Delay",&delay_ms,1))
        return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_music_delay(ticket,delay_ms));
}

esp_err_t music_duration_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;unsigned duration_ms;
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket)||!strum_numbers(req,"X-Music-Duration",&duration_ms,1))
        return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_music_duration(ticket,duration_ms));
}

esp_err_t music_alignment_post(httpd_req_t *req){
    if(!motor_request_allowed(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use the control page.");
    uint32_t ticket;unsigned alignment;
    if(!request_named_ticket(req,"X-Strum-Ticket",&ticket)||!strum_numbers(req,"X-Music-Alignment",&alignment,1))
        return strum_result(req,ESP_ERR_INVALID_ARG);
    return strum_result(req,motor_control_music_alignment(ticket,alignment));
}
