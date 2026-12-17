// Run the real MIDI task and motor controller together. UART/GPIO/time are simulated.
// This proves bounded service work and controller behavior, not electrical behavior.
#include <assert.h>
#include <stdint.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "encoder.h"
int64_t test_now_us;
unsigned test_pwm_duty[2];
int test_pwm_error;
static int test_count;
esp_err_t encoder_read(int *count,int *a,int *b) {*count=test_count;*a=0;*b=1;return ESP_OK;}
#include "../main/motor_control.c"
#include "../main/midi_link.c"
static jmp_buf task_exit;
static int passes_left, storm, events_this_pass, max_events, rx_idle_high;
static void (*task_entry)(void *);
static unsigned char incoming[128], outgoing[4096];
static unsigned incoming_size, outgoing_size;
static int uart_configured;
int midi_protocol_self_test(void) { return 0; } // Protocol exhaustive suite runs separately.
esp_err_t gpio_set_pull_mode(int pin,int mode) {assert(pin==16 && mode==GPIO_PULLUP_ONLY);rx_idle_high=1;return ESP_OK;}
esp_err_t uart_param_config(int port,const uart_config_t *c) {assert(port==2 && c->baud_rate==31250 && c->data_bits==8 && !c->flow_ctrl);uart_configured=1;return ESP_OK;}
esp_err_t uart_set_pin(int p,int tx,int rx,int rts,int cts) {assert(p==2&&tx==17&&rx==16&&rts==-1&&cts==-1);return ESP_OK;}
esp_err_t uart_driver_install(int p,int rx,int tx,int events,QueueHandle_t *q,int flags) {(void)flags;assert(p==2&&rx==512&&tx==256&&events==16);*q=(void *)2;return ESP_OK;}
esp_err_t uart_driver_delete(int p) {(void)p;return ESP_OK;}
esp_err_t uart_set_rx_timeout(int p,int t) {assert(p==2&&t==2);return ESP_OK;}
esp_err_t uart_flush_input(int p) {assert(p==2);incoming_size=0;return ESP_OK;}
int uart_read_bytes(int p,void *buf,unsigned n,unsigned wait) {assert(p==2&&!wait);if(n>incoming_size)n=incoming_size;memcpy(buf,incoming,n);incoming_size=0;return (int)n;}
int uart_write_bytes(int p,const void *data,unsigned n) {assert(p==2 && outgoing_size+n<=sizeof(outgoing));memcpy(outgoing+outgoing_size,data,n);outgoing_size+=n;return (int)n;}
int xQueueReceive(QueueHandle_t q,void *item,unsigned wait) {
 assert(q==(void *)2&&!wait);
 if(!storm)return 0;
 // A real ISR may refill the queue while the task drains it. Simulate that condition.
 if(++events_this_pass>200)longjmp(task_exit,2);
 ((uart_event_t *)item)->type=UART_FRAME_ERR;return pdTRUE;
}
int xQueueReset(QueueHandle_t q) {assert(q==(void *)2);return pdTRUE;}
int xTaskCreate(void (*task)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle) {(void)name;(void)stack;(void)arg;(void)priority;(void)handle;task_entry=task;return pdPASS;}
void vTaskDelay(unsigned ticks) {
 assert(ticks>0);
 if(events_this_pass>max_events)max_events=events_this_pass;
 events_this_pass=0;
 // Model five 2ms motor ticks during a 10ms MIDI service sleep.
 for(unsigned i=0;i<ticks*5;i++) {
  test_now_us+=2000;
  if(test_pwm_duty[0])test_count+=4;
  if(test_pwm_duty[1])test_count-=4;
  control_tick(NULL);
 }
 if(--passes_left==0)longjmp(task_exit,1);
}
static void service(unsigned passes) {
 passes_left=passes;events_this_pass=0;
 int result=setjmp(task_exit);
 if(!result)task_entry(NULL);
 if(result==2){puts("FAIL: continuous UART events prevent the MIDI task from yielding.");exit(2);}
 assert(result==1);
}
static uint32_t arm(void) {uint32_t ticket=0;assert(motor_control_arm(&ticket)==ESP_OK);return ticket;}
static void cooldown(void) {test_now_us+=600000;control_tick(NULL);}
int main(int argc,char **argv) {
 (void)argv;
 assert(motor_control_init()==ESP_OK);control_tick(NULL);
 assert(midi_link_init()==ESP_OK && uart_configured && task_entry);
 if(argc==1 && !rx_idle_high){puts("FAIL: MIDI RX has no configured idle-high bias when Daisy is disconnected.");return 1;}
 // Calibration stays active despite repeated receive errors in Phone mode.
 assert(motor_control_calibrate(arm())==ESP_OK);control_tick(NULL);
 storm=1;service(10);
 assert(axis_busy(&rail.axis) && running && test_count>0 && !midi_enabled && !faulted);
 assert(max_events<=16);
 assert(motor_control_stop()==ESP_OK);cooldown();
 for(int dir=-1;dir<=1;dir+=2) {
  int before=test_count;
  assert(motor_control_hold(arm(),dir)==ESP_OK);
  service(5);assert(running && (test_count-before)*dir>0);
  assert(motor_control_stop()==ESP_OK);cooldown();
 }
 // Establish a calibrated fixture, enable MIDI, and send exactly one target.
 storm=0;test_count=1000;rail.raw_count=1000;
 axis_init(&rail.axis);rail.axis.calibrated=true;rail.axis.mode=AXIS_READY;rail.axis.sign=1;
 rail.axis.max_counts=2300;rail.axis.zero_raw=0;rail.axis.observed_raw=1000;rail.axis.target=1000;
 assert(midi_link_enable_motion(arm())==ESP_OK);
 const unsigned char target[]={0xe0,92,11}; // 1500 counts
 memcpy(incoming,target,sizeof(target));incoming_size=sizeof(target);
 service(60);
 assert(midi_enabled && rail.axis.mode==AXIS_READY && rail.axis.target==1500 && !running);
 assert(test_count>=1470 && test_count<=1530);
 midi_parser_t feedback; midi_parser_reset(&feedback);uint16_t value=0;uint8_t channel=99;unsigned positions=0;
 for(unsigned i=0;i<outgoing_size;i++)positions+=midi_parser_feed(&feedback,outgoing[i],&channel,&value);
 assert(positions>0 && channel==0 && value==(unsigned)test_count);
 service(100);assert(midi_enabled && !running); // No heartbeat required.
 storm=1;service(1);assert(!midi_enabled && !running); // UART fault still stops MIDI.
 cooldown();assert(motor_control_hold(arm(),1)==ESP_OK);service(5);assert(running);
 puts("MIDI service integration passed: idle-high RX, bounded event storm, phone calibration/jog, one-shot MIDI movement, feedback, and return to Phone.");
 return 0;
}
