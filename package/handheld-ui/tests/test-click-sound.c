#include "click-sound.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static void delay_ms(int ms) { struct timespec t={ms/1000,(ms%1000)*1000000L}; nanosleep(&t,NULL); }
static int count_lines(void)
{
 FILE *f=fopen(getenv("CLICK_TEST_LOG"),"r");int c,n=0;if(!f)return 0;
 while((c=fgetc(f))!=EOF)if(c=='\n')n++;
 fclose(f);return n;
}
static void await_count(int count)
{ for(int i=0;i<200 && count_lines()<count;i++)delay_ms(10);assert(count_lines()>=count); }
int main(void)
{
 if (getenv("CLICK_TEST_MISSING")) {
  click_sound_init();click_sound_set_volume(40);click_sound_set_enabled(true);
  click_sound_play();delay_ms(100);click_sound_shutdown();
  puts("sound: missing player does not block shutdown");return 0;
 }
 click_sound_init();click_sound_set_volume(40);click_sound_play();delay_ms(100);assert(count_lines()==0);
 click_sound_set_enabled(true);click_sound_set_volume(0);click_sound_play();delay_ms(100);assert(count_lines()==0);
 click_sound_set_volume(40);click_sound_play();await_count(1);
 click_sound_set_enabled(false);click_sound_play();delay_ms(100);assert(count_lines()==1);
 click_sound_set_enabled(true);click_sound_play();await_count(2);
 /* A stuck player is terminated and one pending click is eventually handled. */
 click_sound_play();await_count(3);
 click_sound_set_enabled(false);click_sound_shutdown();
 puts("sound: default off, mute, disable, busy timeout, pending request and shutdown passed");return 0;
}
