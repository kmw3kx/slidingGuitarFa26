#include "strum_tuning.h"
static unsigned lo(unsigned a, unsigned b) { return a < b ? a : b; }
static unsigned hi(unsigned a, unsigned b) { return a > b ? a : b; }
static bool pulse_valid(unsigned p) { return p >= STRUM_MIN_US && p <= STRUM_MAX_US; }
strum_settings_t strum_defaults(void) {
    return (strum_settings_t){.schema=STRUM_SCHEMA,.profile=0,.duration_ms=200,
        .dwell_ms=250,.pause_ms=500,.repeats=5,.target=0};
}
static bool region_valid(unsigned a,unsigned b) { return pulse_valid(a) && pulse_valid(b) && a!=b; }
bool strum_settings_valid(const strum_settings_t *s) {
    if (!s || s->schema!=STRUM_SCHEMA || s->profile>2 || s->duration_ms<20 || s->duration_ms>2000 ||
        s->dwell_ms<100 || s->dwell_ms>2000 || s->pause_ms>5000 || s->repeats<1 || s->repeats>20 ||
        s->reverse>1 || s->target>2) return false;
    bool first=region_valid(s->low_a,s->low_b), second=region_valid(s->high_a,s->high_b);
    if ((!first && (s->low_a || s->low_b)) || (!second && (s->high_a || s->high_b))) return false;
    if ((s->target==0 && !first) || (s->target==1 && !second) || (s->target==2 && (!first || !second))) return false;
    return !first || !second || hi(s->low_a,s->low_b)<lo(s->high_a,s->high_b) || hi(s->high_a,s->high_b)<lo(s->low_a,s->low_b);
}
bool strum_settings_fit(const strum_settings_t *s, servo_travel_limits_t limits) {
    return strum_settings_valid(s) &&
        (!s->low_a || (servo_travel_contains(limits,s->low_a) && servo_travel_contains(limits,s->low_b))) &&
        (!s->high_a || (servo_travel_contains(limits,s->high_a) && servo_travel_contains(limits,s->high_b)));
}
bool strum_region(const strum_settings_t *s, unsigned *start, unsigned *end) {
    if (!strum_settings_valid(s) || !start || !end) return false;
    unsigned a=s->target==1 ? lo(s->high_a,s->high_b) : lo(s->low_a,s->low_b);
    unsigned b=s->target==1 ? hi(s->high_a,s->high_b) : hi(s->low_a,s->low_b);
    if(s->target==2) { a=lo(a,lo(s->high_a,s->high_b)); b=hi(b,hi(s->high_a,s->high_b)); }
    *start=s->reverse ? b : a; *end=s->reverse ? a : b; return true;
}
void strum_plan_stop(strum_plan_t *p) { *p=(strum_plan_t){0}; }
bool strum_plan_position(strum_plan_t *p,unsigned target,unsigned duration,unsigned profile,int64_t now) {
    if(!pulse_valid(target) || profile>2 || duration<20 || duration>2000) return false;
    unsigned from=p->command_us;
    // After output was disabled the shaft position is unknown: first positioning is direct.
    if(p->phase!=STRUM_HOLD || !pulse_valid(from)) from=target;
    *p=(strum_plan_t){.phase=STRUM_MOVING,.command_us=from,.from_us=from,.to_us=target,
        .duration_ms=duration,.profile=profile,.phase_us=now,.next_us=now,.deadline_us=now+30000000};
    return true;
}
bool strum_plan_start(strum_plan_t *p,const strum_settings_t *s,unsigned count,int64_t now) {
    unsigned start,end;
    if(!strum_region(s,&start,&end) || count>20 || p->phase!=STRUM_HOLD || p->command_us!=start) return false;
    int64_t total=count ? (int64_t)count*((s->profile ? s->duration_ms : 0)+s->dwell_ms)+(int64_t)(count-1)*s->pause_ms : 0;
    if(total>120000) return false;
    *p=(strum_plan_t){.phase=STRUM_SWEEP,.command_us=start,.from_us=start,.to_us=end,.stroke=1,.count=count,
        .profile=s->profile,.duration_ms=s->duration_ms,.dwell_ms=s->dwell_ms,.pause_ms=s->pause_ms,
        .phase_us=now,.next_us=now,.deadline_us=count ? now+(total+2000)*1000 : 0};
    return true;
}
bool strum_plan_tick(strum_plan_t *p,int64_t now,unsigned *pulse) {
    if(p->phase==STRUM_OFF || p->phase==STRUM_COMPLETE || p->phase==STRUM_TIMING_FAULT) return false;
    if(p->deadline_us && now>=p->deadline_us) { p->phase=p->phase==STRUM_HOLD ? STRUM_COMPLETE : STRUM_TIMING_FAULT; return false; }
    if(p->phase==STRUM_HOLD) return false;
    if(now<p->next_us) return false;
    if(now-p->next_us>100000) { p->phase=STRUM_TIMING_FAULT; return false; }
    if(p->phase==STRUM_DWELL) {
        if(p->count && p->stroke==p->count) { p->phase=STRUM_COMPLETE; return false; }
        p->phase=STRUM_PAUSE; p->next_us=now+(int64_t)p->pause_ms*1000; return false;
    }
    if(p->phase==STRUM_PAUSE) {
        unsigned swap=p->from_us; p->from_us=p->to_us; p->to_us=swap;
        p->stroke=p->stroke==UINT32_MAX ? 1 : p->stroke+1; p->phase=STRUM_SWEEP; p->phase_us=now;
    }
    int64_t duration=(int64_t)p->duration_ms*1000, elapsed=now-p->phase_us;
    bool done=p->profile==0 || p->from_us==p->to_us || elapsed>=duration;
    unsigned target=p->to_us;
    if(!done) {
        double t=(double)elapsed/(double)duration;
        if(p->profile==2) t=t*t*(3.0-2.0*t);
        target=(unsigned)((double)p->from_us+((double)p->to_us-p->from_us)*t+0.5);
    }
    p->command_us=target; *pulse=target; p->next_us=now+20000;
    if(done) {
        if(p->phase==STRUM_MOVING) { p->phase=STRUM_HOLD; p->next_us=0; }
        else { p->phase=STRUM_DWELL; p->next_us=now+(int64_t)p->dwell_ms*1000; }
    }
    return true;
}
const char *strum_phase_name(strum_phase_t p) {
    switch(p) {
    case STRUM_MOVING:return "positioning"; case STRUM_HOLD:return "holding";
    case STRUM_SWEEP:return "sweeping"; case STRUM_DWELL:return "settling";
    case STRUM_PAUSE:return "pause"; case STRUM_COMPLETE:return "complete";
    case STRUM_TIMING_FAULT:return "timing fault"; default:return "off";
    }
}
