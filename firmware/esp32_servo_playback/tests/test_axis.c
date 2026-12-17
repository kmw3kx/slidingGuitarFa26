#include "axis_control.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int scenarios;
static void simulate(int width, int start, int polarity)
{
    axis_t a; double physical = start; int64_t now = 0;
    axis_calibrate(&a, polarity * physical, now);
    for (; now < 30000 && axis_busy(&a); now += 2) {
        int direction = axis_update(&a, polarity * physical, now);
        physical += direction * 4.0 * a.duty / AXIS_MAX_DUTY;
        if (physical < 0) physical = 0;
        if (physical > width) physical = width;
    }
    assert(a.mode == AXIS_READY && a.calibrated && !a.centering && !a.drive);
    assert(a.max_counts == width && a.target == 0 && (int)physical == 0);
    assert(axis_position(&a, 0) == 0 && axis_position(&a, polarity * width) == width);
    // Successful calibration must stay idle at the second end, even with no counts.
    for (int wait = 0; wait < 10000; wait += 2) {
        now += 2;
        assert(axis_update(&a, polarity * physical, now) == 0);
        assert(a.mode == AXIS_READY && a.calibrated && a.fault == AXIS_OK);
    }
    int targets[] = {0, width / 4, width * 3 / 4, width / 2, width};
    for (unsigned i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        assert(axis_move(&a, targets[i], polarity * physical, now));
        int64_t end = now + 10000;
        for (; now < end && axis_busy(&a); now += 2) {
            int direction = axis_update(&a, polarity * physical, now);
            physical += direction * 4.0 * a.duty / AXIS_MAX_DUTY;
            if (physical < 0) physical = 0;
            if (physical > width) physical = width;
        }
        assert(a.mode == AXIS_READY && abs((int)physical - targets[i]) <= 30);
    }
    ++scenarios;
}
static axis_t ready_axis(void)
{
    axis_t a; axis_init(&a); a.mode = AXIS_READY;
    a.calibrated = true; a.sign = 1; a.max_counts = 2327;
    return a;
}
static void approach_checks(void)
{
    axis_t a = ready_axis();
    assert(axis_move(&a, 1000, 0, 0));
    unsigned previous = a.duty;
    assert(previous == AXIS_MAX_DUTY);
    for (int pos = 10; pos < 990; pos += 10) {
        assert(axis_update(&a, pos, pos) == 1);
        assert(a.duty > 0 && a.duty <= previous);
        previous = a.duty;
    }
    assert(previous < AXIS_MAX_DUTY && previous >= 178);
    assert(axis_update(&a, 990, 990) == 0 && a.duty == 0);
    assert(axis_update(&a, 1000, 1100) == 0);
    assert(axis_update(&a, 1000, 1250) == 0 && a.mode == AXIS_READY);
    // An accepted 20-count coast does not need any correction.
    a = ready_axis(); assert(axis_move(&a, 1000, 0, 0));
    assert(axis_update(&a, 990, 100) == 0);
    assert(axis_update(&a, 1020, 200) == 0);
    assert(axis_update(&a, 1020, 400) == 0 && a.mode == AXIS_READY && a.calibrated);
    assert(axis_update(&a, 1020, 500) == 0 && a.duty == 0);
    a = ready_axis(); assert(axis_move(&a, 1000, 0, 0));
    axis_stop(&a); assert(a.duty == 0 && !axis_busy(&a));
    a = ready_axis(); assert(axis_move(&a, 1000, -17, 0));
    assert(axis_update(&a, -15, 20) == 1 && a.fault == AXIS_OK);
    a = ready_axis(); assert(axis_move(&a, 1000, 2340, 0));
    assert(axis_update(&a, 2338, 20) == -1 && a.fault == AXIS_OK);
    a = ready_axis(); assert(axis_move(&a, 1000, 500, 0));
    assert(axis_update(&a, 480, 20) == 0 && a.fault == AXIS_WRONG_DIRECTION);
    a = ready_axis(); assert(!axis_move(&a, 2328, 0, 0));
    assert(!axis_busy(&a) && a.duty == 0);
}
// A simple viscous/coasting model exercises duty-dependent motion, not just an
// ideal direction follower. This is a regression fixture, not measured mechanics.
static void coast_model(int direction, double tau_ms)
{
    axis_t a = ready_axis(); double position = direction > 0 ? 300 : 1900;
    int target = direction > 0 ? 1900 : 300; double velocity = 0;
    assert(axis_move(&a, target, (int)position, 0));
    bool saw_reduced = false, saw_off = false;
    for (int64_t now = 0; now < 9000 && axis_busy(&a); now += 2) {
        int drive = axis_update(&a, (int)(position + .5), now);
        if (drive) {
            assert(a.duty<=AXIS_MAX_DUTY);
            if(saw_off)assert(a.correction_attempts>0); // Re-drive is restricted to bounded trims.
            if (a.duty < AXIS_MAX_DUTY) saw_reduced = true;
        } else saw_off = true;
        double desired = drive * 1600.0 * a.duty / AXIS_MAX_DUTY;
        velocity += (desired - velocity) * 2.0 / tau_ms;
        position += velocity * .002;
    }
    assert(saw_reduced && saw_off && !a.drive && !a.duty);
    if (tau_ms <= 15) assert(a.mode == AXIS_READY && abs((int)(position+.5)-target) <= 10);
    else assert(a.mode == AXIS_READY);
    if (a.mode == AXIS_READY && !a.position_warning) assert(abs((int)(position+.5)-target) <= 30);
}
// Illustrative friction load, not a measured motor model: below 65% there is
// no movement. The old 45% floor stalls before the target in this fixture.
static void friction_approach(int start, int target)
{
    axis_t a = ready_axis(); double position = start;
    assert(axis_move(&a, target, start, 0));
    bool saw_slowdown = false;
    for (int64_t now = 0; now < 8000 && axis_busy(&a); now += 2) {
        int drive = axis_update(&a, (int32_t)(position + .5), now);
        if (drive) {
            assert(drive == (target > start ? 1 : -1));
            assert(a.duty > 0 && a.duty <= AXIS_MAX_DUTY);
            if (a.duty < AXIS_MAX_DUTY) saw_slowdown = true;
            double effective = (double)a.duty / 255.0 - .65;
            if (effective > 0) position += drive * effective * 5000.0 * .002;
        }
    }
    assert(saw_slowdown && a.mode == AXIS_READY && a.calibrated && !a.drive);
    assert(abs((int)(position + .5) - target) <= 10);
}

static void demo_arrival_checks(void)
{
    // The reported 1.0.12 failure is an accepted stop in either direction.
    for (int direction=-1; direction<=1; direction+=2) {
        axis_t a=ready_axis(); int target=1201;
        assert(axis_move(&a,target,direction>0?0:2327,0));
        assert(axis_update(&a,target-direction*10,100)==0 && a.mode==AXIS_SETTLING);
        assert(axis_update(&a,target+direction*17,200)==0);
        assert(axis_update(&a,target+direction*17,400)==0);
        assert(a.mode==AXIS_READY && a.calibrated && a.fault==AXIS_OK);
        assert(axis_move(&a,direction>0?0:2327,target+direction*17,500));
        assert(a.mode==AXIS_MOVING); // Next chord needs no clear or recalibration.
    }
    // The acceptance boundary is exactly 30; larger measured misses retain reference.
    for (int direction=-1; direction<=1; direction+=2) for(int miss=30;miss<=31;miss++) {
        axis_t a=ready_axis(); a.zero_raw=5000; a.sign=-1;
        int start=1000, target=1201, stop=target+direction*miss;
        assert(axis_move(&a,target,5000-start,0));
        axis_update(&a,5000-(target-10),100);
        axis_update(&a,5000-stop,200);axis_update(&a,5000-stop,400);
        assert(a.calibrated);
        if(miss==30) assert(a.mode==AXIS_READY && a.fault==AXIS_OK);
        else {
            assert(a.mode==AXIS_CORRECTING && a.correction_attempts==1);
            assert(a.drive==-direction && a.duty<=AXIS_MAX_DUTY);
            int position=stop;
            for(int now=402;now<2000&&axis_busy(&a);now+=2){
                position+=a.drive*2;
                axis_update(&a,5000-position,now);
            }
            assert(a.mode==AXIS_READY&&!a.position_warning&&abs(position-target)<=30);
            assert(a.zero_raw==5000&&a.sign==-1&&a.max_counts==2327);
            assert(axis_move(&a,600,5000-position,2002));
        }
    }
    // A near-target static-friction stop is accepted; a distant stall is still stopped.
    axis_t a=ready_axis();assert(axis_move(&a,1201,0,0));
    assert(axis_update(&a,1184,100)==1);
    assert(axis_update(&a,1184,700)==0 && a.mode==AXIS_SETTLING);
    assert(axis_update(&a,1184,900)==0 && a.mode==AXIS_READY && a.calibrated);
    a=ready_axis();assert(axis_move(&a,1201,0,0));
    axis_update(&a,1000,100);axis_update(&a,1000,700);
    assert(a.fault==AXIS_NO_COUNTS && !a.calibrated && !a.drive);
    assert(axis_clear_fault(&a) && a.mode==AXIS_UNCALIBRATED && !a.drive);
    assert(!axis_move(&a,1201,1000,900));
}

int main(void)
{
    demo_arrival_checks();
    friction_approach(2327, 1201);
    friction_approach(0, 1201);
    friction_approach(1405, 1201);
    friction_approach(1240, 1201);
    friction_approach(1162, 1201);
    approach_checks();
    // Restore the smooth 1.0.8 taper: quiet counts do not trigger a power surge.
    axis_t smooth = ready_axis();
    assert(axis_move(&smooth, 1000, 950, 0));
    unsigned initial = smooth.duty;
    assert(initial >= 178 && initial < AXIS_MAX_DUTY);
    for (int now = 2; now <= 598; now += 2) {
        assert(axis_update(&smooth, 950, now) == 1);
        assert(smooth.duty == initial);
    }
    assert(axis_update(&smooth, 950, 600) == 0 && smooth.fault == AXIS_NO_COUNTS);
    assert(!smooth.calibrated && !smooth.duty);
    // Quantized counts keep the velocity-controlled approach inside its effort bounds.
    smooth = ready_axis(); assert(axis_move(&smooth, 1000, 900, 0));
    unsigned previous = smooth.duty;
    assert(axis_update(&smooth, 899, 20) == 1 && smooth.duty >=179 && smooth.duty<=204);
    assert(axis_update(&smooth, 920, 40) == 1 && smooth.duty < previous);
    previous = smooth.duty;
    assert(axis_update(&smooth, 919, 60) == 1 && smooth.duty>=179 && smooth.duty<=204);
    assert(axis_update(&smooth, 990, 80) == 0 && smooth.mode == AXIS_SETTLING);
    assert(axis_update(&smooth, 995, 300) == 0);
    assert(axis_update(&smooth, 995, 400) == 0 && smooth.mode == AXIS_READY);
    for (int d = -1; d <= 1; d += 2) { coast_model(d, 10); coast_model(d, 15); coast_model(d, 40); }
    int widths[] = {64, 2320, 2327, 5000};
    for (unsigned i = 0; i < sizeof(widths)/sizeof(widths[0]); ++i)
        for (int side = 0; side < 3; ++side)
            for (int sign = -1; sign <= 1; sign += 2)
                simulate(widths[i], side == 0 ? 0 : side == 1 ? widths[i]/2 : widths[i], sign);
    axis_t a; axis_calibrate(&a, 1000, 0);
    assert(axis_update(&a, 1000, 2) == 1); axis_stop(&a);
    assert(!a.calibrated && a.mode == AXIS_UNCALIBRATED && !a.drive);
    assert(axis_update(&a, 1000, 100000) == 0);
    a = ready_axis(); assert(axis_move(&a, 1000, 1500, 0));
    assert(axis_update(&a, 1500, 8000) == 0 && a.fault == AXIS_TIMEOUT);
    // Failure details must retain the calibrated coordinate, including reversed encoders.
    a = ready_axis(); a.sign = -1; a.zero_raw = 5000;
    assert(axis_move(&a, 1163, 3800, 0));
    assert(axis_update(&a, 3800, 600) == 0 && a.fault == AXIS_NO_COUNTS);
    assert(a.fault_position_valid && a.fault_position == 1200 && a.target == 1163);
    assert(a.fault_mode == AXIS_MOVING && !a.calibrated && !a.drive);
    axis_stop(&a); assert(a.fault_position == 1200);
    axis_init(&a); assert(!a.fault_position_valid);
    axis_calibrate(&a, 12, 0);
    for (int64_t now = 0; now < 10000 && axis_busy(&a); now += 2) axis_update(&a, 12, now);
    assert(a.mode == AXIS_FAULT && !a.calibrated && !a.centering);
    printf("Axis: %d travel/start/polarity scenarios plus continuous-duty, friction-load approach, coast, no-hunting, endpoint-idle, cancellation, stall snapshots, timeout and missing-encoder checks passed.\n", scenarios);
    return 0;
}
