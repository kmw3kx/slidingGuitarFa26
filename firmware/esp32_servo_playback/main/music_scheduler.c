#include "music_scheduler.h"

static unsigned scheduler_rank(const music_scheduler_t *s,unsigned channel,unsigned turn){
    bool descending=s->state.order==MUSIC_ORDER_DESCENDING||
        (s->state.order==MUSIC_ORDER_ALTERNATE&&(turn&1U));
    return descending?SERVO_CHANNEL_COUNT-1-channel:channel;
}
static bool timing_fits(const music_scheduler_t *s,int64_t first,unsigned delay){
    if(s->state.pattern!=MUSIC_PATTERN_SEQUENTIAL||!s->state.strokes)return true;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)
        if(first+(int64_t)scheduler_rank(s,i,s->state.strokes)*delay*1000<s->ready_at[i])return false;
    return true;
}
// Shortest repeat interval includes the loop boundary. No motion or state writes.
unsigned music_pick_duration_limit(const music_pick_config_t *pick,unsigned bpm){
    if(!pick||bpm<40||bpm>120||pick->accents>255)return 0;
    unsigned mask=0,spacing=8;
    for(unsigned step=0;step<8;step++){
        if(pick->steps[step]>SERVO_CHANNEL_MASK)return 0;
        mask|=pick->steps[step];
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(pick->steps[step]&(1U<<i))
            for(unsigned distance=1;distance<=8;distance++)if(pick->steps[(step+distance)%8]&(1U<<i)){
                if(distance<spacing)spacing=distance;
                break;
            }
    }
    if(!mask)return 0;
    unsigned limit=(unsigned)((240000000LL/bpm)*spacing/8/1000)-24;
    return limit>500?500:limit;
}
static void reschedule(music_scheduler_t *s,int64_t now,bool force){
    if(s->state.pattern==MUSIC_PATTERN_PICKING){
        s->state.next_us=s->state.start_us+(int64_t)s->state.strokes*s->state.bar_us/8+(int64_t)s->state.offset_ms*1000;
        s->next.delay_ms=0;s->next.alignment_pct=0;s->next.duration_ms=s->state.duration_ms;
        return;
    }
    int64_t beat=s->state.start_us+(int64_t)s->state.strokes*s->state.bar_us*s->state.beats_per_stroke/4+(int64_t)s->state.offset_ms*1000;
    unsigned alignment=s->state.pattern==MUSIC_PATTERN_SEQUENTIAL?s->state.alignment_pct:0;
    unsigned delay=s->state.delay_ms;
    int64_t first=beat-(int64_t)5*delay*1000*alignment/100;
    bool fits=timing_fits(s,first,delay);
    if(!fits){
        // A large live edit plus reversed string order can shorten the return
        // interval. Approach the requested timing over successive events,
        // without moving the musical clock or interrupting an arm's sweep.
        for(int percent=99;percent>=0;--percent){
            delay=(unsigned)((int)s->state.active_delay_ms+((int)s->state.delay_ms-(int)s->state.active_delay_ms)*percent/100);
            alignment=(unsigned)((int)s->state.active_alignment_pct+((int)s->state.alignment_pct-(int)s->state.active_alignment_pct)*percent/100);
            first=beat-(int64_t)5*delay*1000*alignment/100;
            if(timing_fits(s,first,delay)){fits=true;break;}
        }
    }
    if(fits&&(force||(now<s->state.next_us&&first>=now+2000))){
        s->state.next_us=first;s->next.delay_ms=delay;
        s->next.duration_ms=s->state.duration_ms;s->next.alignment_pct=alignment;
    }
}

bool music_config_valid(const music_config_t *c){
    if(!c||c->order>MUSIC_ORDER_ALTERNATE||c->alignment_pct>100||c->delay_ms>80||c->pattern>MUSIC_PATTERN_PICKING||
       ((c->pattern==MUSIC_PATTERN_ALTERNATING||c->pattern==MUSIC_PATTERN_SEQUENTIAL)&&c->mask!=SERVO_CHANNEL_MASK)||
       (c->beats_per_stroke!=2&&c->beats_per_stroke!=4)||!c->mask||c->mask>SERVO_CHANNEL_MASK||
       c->bpm<40||c->bpm>120||c->duration_ms<100||c->duration_ms>500||c->offset_ms< -500||c->offset_ms>500)return false;
    if(c->pattern==MUSIC_PATTERN_PICKING){
        unsigned limit=music_pick_duration_limit(&c->pick,c->bpm),used=0;
        if(!limit||c->duration_ms>limit)return false;
        for(unsigned i=0;i<8;i++)used|=c->pick.steps[i];
        if(used!=c->mask)return false;
    }
    return true;
}
bool music_scheduler_start(music_scheduler_t *s,const music_config_t *c,int64_t now){
    if(!s||!music_config_valid(c))return false;
    *s=(music_scheduler_t){0};
    s->state=(music_state_t){.active=true,.mask=c->mask,.bpm=c->bpm,.beats_per_stroke=c->beats_per_stroke,
        .pattern=c->pattern,.order=c->order,.delay_ms=c->delay_ms,.active_delay_ms=c->delay_ms,
        .duration_ms=c->duration_ms,.active_duration_ms=c->duration_ms,.alignment_pct=c->alignment_pct,
        .active_alignment_pct=c->pattern==MUSIC_PATTERN_SEQUENTIAL?c->alignment_pct:0,.offset_ms=c->offset_ms,
        .bar_us=240000000LL/c->bpm,.message="Preparing arms, then four-beat count-in."};
    s->state.pick_duration_limit=c->pattern==MUSIC_PATTERN_PICKING?music_pick_duration_limit(&c->pick,c->bpm):500;
    if(c->pattern==MUSIC_PATTERN_PICKING)s->state.pick=c->pick;
    s->state.start_us=now+s->state.bar_us+s->state.bar_us/4;
    reschedule(s,now,true);
    return true;
}
void music_scheduler_stop(music_scheduler_t *s,const char *message){
    s->state.active=false;s->state.message=message;
}
void music_scheduler_next_event(music_scheduler_t *s,int64_t now,pluck_event_t *event){
    music_state_t *m=&s->state;
    m->active_delay_ms=s->next.delay_ms;m->active_duration_ms=s->next.duration_ms;
    m->active_alignment_pct=s->next.alignment_pct;
    m->active_order=scheduler_rank(s,0,m->strokes)?MUSIC_ORDER_DESCENDING:MUSIC_ORDER_ASCENDING;
    unsigned group=m->mask;
    bool picking=m->pattern==MUSIC_PATTERN_PICKING;
    bool sequential=m->pattern==MUSIC_PATTERN_SEQUENTIAL;
    if(picking){
        m->active_step=m->strokes%8;group=m->pick.steps[m->active_step];
        if(m->pick.accents&(1U<<m->active_step)){
            m->active_duration_ms=m->active_duration_ms*3/4;
            if(m->active_duration_ms<100)m->active_duration_ms=100;
        }
    }
    if(m->pattern==MUSIC_PATTERN_ALTERNATING)group=(m->strokes&1U)?0x2aU:0x15U;
    *event=(pluck_event_t){.mask=group,.duration_ms=m->active_duration_ms};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(group&(1U<<i)){
        event->at_us[i]=m->next_us+(sequential?(int64_t)scheduler_rank(s,i,m->strokes)*m->active_delay_ms*1000:0);
        if(sequential||picking)s->ready_at[i]=event->at_us[i]+(int64_t)m->active_duration_ms*1000+24000;
    }
    m->last_group_mask=group;++m->strokes;reschedule(s,now,true);
    m->message=picking?(group?"Playing picking pattern.":"Rest."):sequential?
        (m->active_order==MUSIC_ORDER_DESCENDING?"Strumming 6 to 1.":"Strumming 1 to 6."):
        m->pattern==MUSIC_PATTERN_ALTERNATING?
        (group==0x15U?"Last stroke: servos 1, 3 and 5.":"Last stroke: servos 2, 4 and 6."):
        m->beats_per_stroke==2?"Playing on beats 1 and 3.":"Playing on beat 1 of each bar.";
}
bool music_scheduler_set_delay(music_scheduler_t *s,unsigned value,int64_t now){
    if(!s->state.active||s->state.pattern!=MUSIC_PATTERN_SEQUENTIAL||value>80)return false;
    s->state.delay_ms=value;reschedule(s,now,false);return true;
}
bool music_scheduler_set_duration(music_scheduler_t *s,unsigned value,int64_t now){
    if(!s->state.active||value<100||value>500||
       (s->state.pattern==MUSIC_PATTERN_PICKING&&value>s->state.pick_duration_limit))return false;
    s->state.duration_ms=value;reschedule(s,now,false);return true;
}
bool music_scheduler_set_alignment(music_scheduler_t *s,unsigned value,int64_t now){
    if(!s->state.active||s->state.pattern!=MUSIC_PATTERN_SEQUENTIAL||value>100)return false;
    s->state.alignment_pct=value;reschedule(s,now,false);return true;
}
