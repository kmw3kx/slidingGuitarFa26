#include "axis_control.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>


static axis_t ready_axis(int polarity)
{
    axis_t a; axis_init(&a); a.mode = AXIS_READY;
    a.calibrated = true; a.sign = polarity; a.zero_raw = 5000; a.max_counts = 2327;
    return a;
}
static int raw_position(const axis_t *a, int position) { return a->zero_raw + a->sign * position; }

static void response_checks(void)
{
    for (int direction = -1; direction <= 1; direction += 2)
    for (int polarity = -1; polarity <= 1; polarity += 2) {
        axis_t fast = ready_axis(polarity), slow = ready_axis(polarity);
        int start = 1100 - direction * 300, target = 1100 + direction * 400;
        assert(axis_move(&fast, target, raw_position(&fast, start), 0));
        assert(axis_move(&slow, target, raw_position(&slow, start), 0));
        // Same position error; fast approach should receive less power.
        for (int t = 2; t <= 200; t += 2)
            axis_update(&fast, raw_position(&fast, start + direction * t), t);
        for (int t = 2; t <= 400; t += 2)
            axis_update(&slow, raw_position(&slow, start + direction * t / 2), t);
        assert(fast.drive == direction && slow.drive == direction);
        assert(fast.duty < slow.duty && fast.duty >= 179 && slow.duty <= 204);
        assert(fast.velocity_cps * direction > slow.velocity_cps * direction);
        unsigned moving_duty = fast.duty;
        // Slower motion permits more effort, without dropping below proven torque.
        for (int t = 202; t <= 400; t += 2) {
            axis_update(&fast, raw_position(&fast, start + direction * 200), t);
            assert(fast.duty >= 179 && fast.duty <= 204 && fast.drive == direction);
        }
        assert(fast.duty > moving_duty);
        axis_stop(&fast);
        assert(!fast.drive && !fast.duty && !axis_busy(&fast));
        assert(axis_update(&fast, raw_position(&fast, 1000), 1000) == 0);
        assert(axis_move(&fast, 1500, raw_position(&fast, 1000), 1002));
        assert(fast.velocity_cps == 0); // No stale derivative on a new move.
        axis_update(&fast, raw_position(&fast, 1020), 1022);
        assert(fast.velocity_cps > 0);
        axis_update(&fast, raw_position(&fast, 1040), 1100);
        assert(fast.velocity_cps == 0); // Delayed tick invalidates stale speed.
        assert(fast.duty >= 179 && fast.duty <= 204);
    }
}


static void correction_checks(void){
    for(int polarity=-1;polarity<=1;polarity+=2)for(int direction=-1;direction<=1;direction+=2){
        axis_t a=ready_axis(polarity);int target=1072,position=target-direction*32;
        assert(axis_move(&a,target,raw_position(&a,target-direction*400),0));
        axis_update(&a,raw_position(&a,target-direction*10),100);
        axis_update(&a,raw_position(&a,position),200);
        axis_update(&a,raw_position(&a,position),400);
        assert(a.mode==AXIS_CORRECTING&&a.drive==direction&&a.correction_attempts==1&&a.calibrated);
        for(int t=402;t<1500&&axis_busy(&a);t+=2){
            position+=a.drive;axis_update(&a,raw_position(&a,position),t);
            assert(a.duty<=204);
        }
        assert(a.mode==AXIS_READY&&!a.position_warning&&abs(target-position)<=30&&a.calibrated);
        // Stop cancels an in-flight correction and prevents a delayed retry.
        a=ready_axis(polarity);assert(axis_move(&a,target,raw_position(&a,target-400),0));
        axis_update(&a,raw_position(&a,target-10),100);axis_update(&a,raw_position(&a,target+40),200);
        axis_update(&a,raw_position(&a,target+40),400);assert(a.mode==AXIS_CORRECTING);
        axis_stop(&a);for(int t=402;t<2000;t+=2)assert(axis_update(&a,raw_position(&a,target+40),t)==0);
    }
    // Moving but nonconverging corrections become a warning, never endless hunting.
    axis_t a=ready_axis(1);int position=1040,target=1072;
    assert(axis_move(&a,target,raw_position(&a,700),0));
    axis_update(&a,raw_position(&a,1062),100);axis_update(&a,raw_position(&a,position),200);
    unsigned last_attempt=0;int64_t last_off=200;
    for(int t=400;t<3000&&axis_busy(&a);t+=2){
        axis_update(&a,raw_position(&a,position),t);
        if(a.correction_attempts!=last_attempt){
            assert(t-last_off>=150);
            last_attempt=a.correction_attempts;
            position=position==1040?1104:1040; // deliberately excessive response in both directions
        }
        if(!a.drive&&a.mode==AXIS_SETTLING&&a.phase_start>last_off)last_off=a.phase_start;
    }
    assert(a.mode==AXIS_READY&&a.position_warning&&a.calibrated&&a.fault==AXIS_OK&&a.correction_attempts==4);
    assert(!a.drive&&!a.duty);
    assert(axis_move(&a,1400,raw_position(&a,position),4000));assert(!a.position_warning&&a.correction_attempts==0);
    // No counts in two corrections is an actual stall, with outputs off.
    a=ready_axis(1);assert(axis_move(&a,target,raw_position(&a,700),0));
    axis_update(&a,raw_position(&a,1062),100);axis_update(&a,raw_position(&a,1040),200);
    for(int t=400;t<2000&&axis_busy(&a);t+=2)axis_update(&a,raw_position(&a,1040),t);
    assert(a.mode==AXIS_FAULT&&a.fault==AXIS_NO_COUNTS&&!a.drive);
}
int main(void){response_checks();correction_checks();puts("Speed feedback/correction passed: reused damping response, both polarities/directions, stale-speed reset, 32-count recovery, quiet reversal, bounded attempts, residual warning, next move, Stop and real stall.");return 0;}
