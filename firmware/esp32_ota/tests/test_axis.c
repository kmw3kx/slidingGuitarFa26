#include "axis_control.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int scenarios;
static void simulate(int width, int start, int polarity)
{
    axis_t a; double physical = start; int64_t now = 0;
    axis_calibrate(&a, polarity * physical, now);
    bool saw_center = false;
    for (; now < 30000 && axis_busy(&a); now += 2) {
        int direction = axis_update(&a, polarity * physical, now);
        if (a.centering) saw_center = true;
        physical += direction * 4.0 * a.duty / AXIS_MAX_DUTY;
        if (physical < 0) physical = 0;
        if (physical > width) physical = width;
    }
    assert(a.mode == AXIS_READY && a.calibrated && !a.centering && !a.drive);
    assert(saw_center && a.max_counts == width && a.target == width / 2);
    assert(abs((int)physical - width / 2) <= 10);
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
        assert(a.mode == AXIS_READY && abs((int)physical - targets[i]) <= 10);
    }
    ++scenarios;
}
static axis_t reach_center_phase(axis_mode_t desired_phase)
{
    axis_t a; int physical = 1000;
    axis_calibrate(&a, physical, 0);
    for (int64_t now = 0; now < 15000; now += 2) {
        int direction = axis_update(&a, physical, now);
        if (a.centering && a.mode == desired_phase) return a;
        physical += direction * 4;
        if (physical < 0) physical = 0;
        if (physical > 2327) physical = 2327;
    }
    assert(!"centering phase not reached"); return a;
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
    assert(previous < AXIS_MAX_DUTY && previous >= 115);
    assert(axis_update(&a, 990, 990) == 0 && a.duty == 0);
    assert(axis_update(&a, 1000, 1100) == 0);
    assert(axis_update(&a, 1000, 1250) == 0 && a.mode == AXIS_READY);
    // An overshoot must never start the old correction-pulse/reversal train.
    a = ready_axis(); assert(axis_move(&a, 1000, 0, 0));
    assert(axis_update(&a, 990, 100) == 0);
    assert(axis_update(&a, 1020, 200) == 0);
    assert(axis_update(&a, 1020, 400) == 0 && a.fault == AXIS_NOT_SETTLED);
    assert(axis_update(&a, 1020, 500) == 0 && a.duty == 0);
    a = ready_axis(); assert(axis_move(&a, 1000, 0, 0));
    axis_stop(&a); assert(a.duty == 0 && !axis_busy(&a));
    a = ready_axis(); assert(axis_move(&a, 1000, 0, 0));
    assert(axis_update(&a, -17, 20) == 0 && a.fault == AXIS_OUT_OF_RANGE);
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
            assert(!saw_off && drive == direction); // Single continuous approach.
            if (a.duty < AXIS_MAX_DUTY) saw_reduced = true;
        } else saw_off = true;
        double desired = drive * 1600.0 * a.duty / AXIS_MAX_DUTY;
        velocity += (desired - velocity) * 2.0 / tau_ms;
        position += velocity * .002;
    }
    assert(saw_reduced && saw_off && !a.drive && !a.duty);
    if (tau_ms <= 15) assert(a.mode == AXIS_READY && abs((int)(position+.5)-target) <= 10);
    else assert(a.mode == AXIS_READY || a.fault == AXIS_NOT_SETTLED);
    if (a.mode == AXIS_READY) assert(abs((int)(position+.5)-target) <= 10);
}
int main(void)
{
    approach_checks();
    for (int d = -1; d <= 1; d += 2) { coast_model(d, 10); coast_model(d, 15); coast_model(d, 40); }
    int widths[] = {64, 2320, 2327, 5000};
    for (unsigned i = 0; i < sizeof(widths)/sizeof(widths[0]); ++i)
        for (int side = 0; side < 3; ++side)
            for (int sign = -1; sign <= 1; sign += 2)
                simulate(widths[i], side == 0 ? 0 : side == 1 ? widths[i]/2 : widths[i], sign);
    axis_t a = reach_center_phase(AXIS_CENTER_PAUSE);
    axis_stop(&a);
    assert(!a.centering && !axis_busy(&a) && a.drive == 0);
    assert(axis_update(&a, 2327, 100000) == 0 && a.mode == AXIS_READY);
    a = reach_center_phase(AXIS_MOVING);
    axis_stop(&a);
    assert(!a.centering && !axis_busy(&a));
    a = reach_center_phase(AXIS_MOVING);
    assert(axis_update(&a, a.phase_raw, a.move_start + 301) == 0);
    assert(a.mode == AXIS_FAULT && !a.centering && !a.calibrated);
    a = reach_center_phase(AXIS_MOVING);
    assert(axis_update(&a, a.phase_raw, a.move_start + 8000) == 0 && a.fault == AXIS_TIMEOUT);
    axis_calibrate(&a, 12, 0);
    for (int64_t now = 0; now < 10000 && axis_busy(&a); now += 2) axis_update(&a, 12, now);
    assert(a.mode == AXIS_FAULT && !a.calibrated && !a.centering);
    printf("Axis: %d travel/start/polarity scenarios plus continuous-duty, coast, no-hunting, cancellation, stall, timeout and missing-encoder checks passed.\n", scenarios);
}
