#include "rail_controller.h"

void rail_controller_init(rail_controller_t *rail)
{
    *rail = (rail_controller_t){0};
    axis_init(&rail->axis);
    rail->drive_percent=80;
}

void rail_controller_observe(rail_controller_t *rail, bool valid,
                             int32_t count, int a, int b)
{
    rail->encoder_ok = valid;
    rail->encoder_a = a;
    rail->encoder_b = b;
    // A failed read must not replace the last valid position with garbage.
    if (valid) rail->raw_count = count;
}

rail_status_t rail_controller_state(const rail_controller_t *rail)
{
    const axis_t *a = &rail->axis;
    return (rail_status_t){
        .encoder_ok=rail->encoder_ok, .encoder_a=rail->encoder_a, .encoder_b=rail->encoder_b,
        .raw_count=rail->raw_count, .calibrated=a->calibrated, .busy=axis_busy(a),
        .centering=a->centering, .position_warning=a->position_warning, .sign=a->sign,
        .max_counts=a->max_counts, .target=a->target, .position_counts=axis_position(a,rail->raw_count),
        .mode=a->mode, .fault=a->fault, .fault_mode=a->fault_mode,
        .fault_position=a->fault_position, .fault_position_valid=a->fault_position_valid,
        .correction_attempts=a->correction_attempts, .velocity_cps=a->velocity_cps,
    };
}

bool rail_controller_busy(const rail_controller_t *rail) { return axis_busy(&rail->axis); }
void rail_controller_calibrate(rail_controller_t *rail, int64_t now_us)
{ rail_controller_calibrate_at(rail,now_us,80); }
void rail_controller_calibrate_at(rail_controller_t *rail, int64_t now_us, unsigned percent)
{
    if (percent<10 || percent>80) return;
    rail->drive_percent=percent;
    axis_calibrate(&rail->axis,rail->raw_count,now_us/1000);
}
bool rail_controller_move(rail_controller_t *rail, int32_t target, int64_t now_us)
{ return rail_controller_move_at(rail,target,now_us,80); }
bool rail_controller_move_at(rail_controller_t *rail, int32_t target, int64_t now_us, unsigned percent)
{
    if (percent<10 || percent>80 || !axis_move(&rail->axis,target,rail->raw_count,now_us/1000)) return false;
    rail->drive_percent=percent;
    return true;
}
rail_drive_t rail_controller_tick(rail_controller_t *rail, int64_t now_us)
{
    int direction=axis_update(&rail->axis,rail->raw_count,now_us/1000);
    // Scale after feedback, so a slow setting cannot jump to the old 70% approach floor.
    return (rail_drive_t){direction,(rail->axis.duty*rail->drive_percent+40U)/80U};
}
void rail_controller_stop(rail_controller_t *rail) { axis_stop(&rail->axis); }
void rail_controller_trip(rail_controller_t *rail, axis_fault_t fault) { axis_trip(&rail->axis,fault); }
bool rail_controller_recover(rail_controller_t *rail) { return axis_clear_fault(&rail->axis); }
void rail_controller_hold_begin(rail_controller_t *rail, int64_t now_us)
{
    rail->hold_start_count=rail->raw_count;
    rail->hold_progress_count=rail->raw_count;
    rail->hold_progress_time=now_us;
}
bool rail_controller_hold_check(rail_controller_t *rail, int direction, int64_t now_us)
{
    int64_t delta=(int64_t)rail->raw_count-rail->hold_progress_count;
    if(delta>=2 || delta<=-2){rail->hold_progress_count=rail->raw_count;rail->hold_progress_time=now_us;}
    if(rail->axis.calibrated && ((int64_t)rail->raw_count-rail->hold_start_count)*rail->axis.sign*direction < -16){
        axis_trip(&rail->axis,AXIS_WRONG_DIRECTION);
        return true;
    }
    return now_us-rail->hold_progress_time >= 300000;
}
