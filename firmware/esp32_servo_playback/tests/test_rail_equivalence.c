// One harness against frozen .49 and .50, including identical baseline assertions.
#define main existing_motor_tests
#ifdef TRACE_BASELINE
#include "../../esp32_servo_scheduler/tests/test_motor.c"
#define AX axis
#define RAW raw_count
#else
#include "test_motor.c"
#define AX rail.axis
#define RAW rail.raw_count
#endif
#undef main
#include <inttypes.h>
static uint64_t digest;
static void add(uint64_t n){for(unsigned i=0;i<8;i++){digest^=(n>>(8*i))&255;digest*=1099511628211ULL;}}
static void sample(void)
{
    motor_state_t s=motor_control_state();
    const int64_t values[]={test_now,s.running,s.faulted,s.busy,s.encoder_ok,s.calibrated,s.centering,
        s.position_warning,s.correction_attempts,s.velocity_cps,s.direction,s.encoder_a,s.encoder_b,
        s.cooldown_ms,s.boot_calibration_ms,s.recoverable,s.position_counts,s.max_counts,s.target,
        s.mode,s.axis_fault,s.fault_mode,s.fault_position_valid,s.fault_position,
        actual[0],actual[1],requested[0],requested[1],stops,writes,active_ticket,lease_until,hold_until};
    for(unsigned i=0;i<sizeof(values)/sizeof(values[0]);i++)add((uint64_t)values[i]);
}
int main(int argc,char **argv)
{
    assert(argc==2);assert(existing_motor_tests()==0);
    FILE *out=fopen(argv[1],"w");assert(out);
    for(unsigned scenario=0;scenario<48;scenario++){
        unsigned kind=scenario%12;int sign=(scenario/12)%2?-1:1;
        int speed=scenario/24?3:1; uint32_t ticket=0;
        fail_set=encoder_failure=0;faulted=false;test_now=1000000;
        motor_control_stop();cooldown_until=0;boot_cal_due=0;previous_ticket=0;
        axis_init(&AX);test_raw=RAW=sign*1000;
        actual[0]=actual[1]=requested[0]=requested[1]=stops=writes=0;
        if(kind>=6){AX.calibrated=true;AX.mode=AXIS_READY;AX.sign=sign;AX.zero_raw=0;AX.max_counts=2300;AX.target=1000;}
        control_tick(NULL);digest=1469598103934665603ULL;
        if(kind==3)motor_control_schedule_calibration();
        else {
            add(motor_control_arm(&ticket));
            if(kind<3)add(motor_control_calibrate(ticket));
            else if(kind<8)add(motor_control_hold(ticket,1));
            else add(motor_control_move(ticket,1700));
        }
        unsigned corrections=0;bool overshot=false;
        for(unsigned tick=0;tick<9000;tick++){
            test_now+=2000;
            if(kind==2 && tick==50)encoder_failure=1;
            if(kind==3 && tick==2400)add(motor_control_stop());
            if(kind==11 && tick==40){if(scenario/24)encoder_failure=1;else fail_set=1;}
            if(kind>=4 && kind<8 && tick%50==0)add(motor_control_hold(ticket,1));
            int direction=actual[0]?1:actual[1]?-1:0;
            bool frozen=kind==1 || kind==5 || kind==10;
            if(direction && !frozen){
                test_raw+=direction*sign*speed*(kind==6?-1:1);
                // Physical end stops for calibration, but not the maximum-hold case.
                if(kind<4){if(test_raw*sign<0)test_raw=0;if(test_raw*sign>2300)test_raw=2300*sign;}
                if(kind==9 && !overshot && test_raw*sign>=1685){test_raw=1745*sign;overshot=true;}
            }
            control_tick(NULL);sample();
            if(AX.correction_attempts>corrections)corrections=AX.correction_attempts;
            if(tick==8900){add(motor_control_stop());sample();}
        }
        add(motor_control_recover());sample();
        fprintf(out,"%u,%u,%d,%d,%08x%08x,%u\n",scenario,kind,sign,speed,(unsigned)(digest>>32),(unsigned)digest,corrections);
    }
    fclose(out);return 0;
}
