#include <assert.h>
#include <stdio.h>
#include "rail_controller.h"

int main(void)
{
    rail_controller_t first, second;
    rail_controller_init(&first); rail_controller_init(&second);
    assert(!rail_controller_state(&first).encoder_ok);
    rail_controller_observe(&first,true,400,1,0);
    rail_controller_observe(&second,true,-700,0,1);
    rail_controller_calibrate(&first,1234567);
    rail_status_t snapshot=rail_controller_state(&first);
    assert(snapshot.busy && snapshot.mode==AXIS_FIND_MAX);
    assert(rail_controller_state(&second).mode==AXIS_UNCALIBRATED);
    assert(!rail_controller_move(&second,200,1234567));
    rail_controller_observe(&first,false,99999,0,0);
    assert(!rail_controller_state(&first).encoder_ok);
    assert(rail_controller_state(&first).raw_count==400);
    assert(snapshot.encoder_ok && snapshot.encoder_a==1); // Value snapshot remains stable.
    rail_controller_trip(&first,AXIS_ENCODER_ERROR);
    rail_controller_stop(&first);
    assert(rail_controller_state(&first).mode==AXIS_FAULT);
    assert(rail_controller_recover(&first));
    assert(!rail_controller_busy(&first));
    assert(rail_controller_state(&second).raw_count==-700);

    // Jog progress threshold and deadline, independent of encoder count direction.
    for(int sign=-1;sign<=1;sign+=2){
        rail_controller_init(&first);
        first.axis.calibrated=true;first.axis.mode=AXIS_READY;first.axis.sign=sign;
        first.axis.max_counts=2400;
        rail_controller_observe(&first,true,0,0,1);
        rail_controller_hold_begin(&first,1000000);
        rail_controller_observe(&first,true,sign,1,1);
        assert(!rail_controller_hold_check(&first,1,1299999));
        assert(rail_controller_hold_check(&first,1,1300000));
        rail_controller_hold_begin(&first,2000000);
        rail_controller_observe(&first,true,3*sign,1,0);
        assert(!rail_controller_hold_check(&first,1,2299999));
        assert(!rail_controller_hold_check(&first,1,2599998));
        assert(rail_controller_hold_check(&first,1,2599999));
        rail_controller_hold_begin(&first,3000000);
        rail_controller_observe(&first,true,-14*sign,0,0);
        assert(rail_controller_hold_check(&first,1,3002000));
        assert(rail_controller_state(&first).fault==AXIS_WRONG_DIRECTION);
    }
    // Interface timestamps stay in microseconds; the unchanged axis uses milliseconds.
    rail_controller_init(&first);
    first.axis.calibrated=true;first.axis.mode=AXIS_READY;first.axis.sign=1;
    first.axis.max_counts=2400;
    rail_controller_observe(&first,true,1000,0,1);
    assert(rail_controller_move(&first,1600,2000123));
    assert(first.axis.move_start==2000);
    rail_drive_t drive=rail_controller_tick(&first,2002123);
    assert(drive.direction==1 && drive.duty>0 && drive.duty<=AXIS_MAX_DUTY);
    rail_controller_stop(&first);
    drive=rail_controller_tick(&first,2004123);
    assert(drive.direction==0 && drive.duty==0);
    puts("Rail interface: independent instances, stable snapshots, invalid reads, Stop/recovery, jog thresholds and time units passed.");
    return 0;
}
