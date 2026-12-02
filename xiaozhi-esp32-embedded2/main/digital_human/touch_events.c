#include "touch_events.h"
#include <string.h>
static TouchZone zone(unsigned mask){unsigned ears=mask&6;return (TouchZone)(ears?ears:1);}
static void emit(TouchEventController *s,TouchEventType t,int64_t now,TouchZone z){TouchEvent e={t,z,s->session,now,s->started,s->simulated};if(s->emit)s->emit(&e,s->context);}
void touch_events_init(TouchEventController *s,TouchEmit e,void *ctx){memset(s,0,sizeof(*s));s->emit=e;s->context=ctx;}
void touch_events_cancel(TouchEventController *s){TouchEmit e=s->emit;void *ctx=s->context;uint32_t n=s->session;touch_events_init(s,e,ctx);s->session=n;}
void touch_events_feed(TouchEventController *s,unsigned mask,int64_t now,bool simulated){
 mask&=7;
 if(s->pending&&now-s->pending_at>TOUCH_DOUBLE_MAX_GAP_US){emit(s,TE_SHORT,now,s->pending_zone);s->pending=false;}
 if(mask&&!s->mask){
  TouchZone z=zone(mask);int64_t gap=now-s->pending_at;
  s->double_candidate=s->pending&&z==s->pending_zone&&gap>=TOUCH_DOUBLE_MIN_GAP_US&&gap<=TOUCH_DOUBLE_MAX_GAP_US;
  if(s->pending&&!s->double_candidate){emit(s,TE_SHORT,now,s->pending_zone);s->pending=false;}
  if(s->double_candidate)s->pending=false;
  s->session++;s->zone=z;s->started=now;s->hold_at=now;s->long_sent=s->continuous_sent=false;s->simulated=simulated;emit(s,TE_DOWN,now,z);
 }
 if(mask&&s->mask&&zone(mask)!=s->zone){s->zone=zone(mask);emit(s,TE_HOLD,now,s->zone);}
 if(mask){
  int64_t duration=now-s->started;
  if(!s->long_sent&&duration>=800000){s->long_sent=true;s->double_candidate=false;emit(s,TE_LONG,now,s->zone);}
  if(!s->continuous_sent&&duration>=1200000){s->continuous_sent=true;emit(s,TE_CONTINUOUS,now,s->zone);}
  if(now-s->hold_at>=250000){emit(s,TE_HOLD,now,s->zone);s->hold_at=now;}
 }
 if(!mask&&s->mask){
  int64_t duration=now-s->started;emit(s,TE_UP,now,s->zone);
  if(!s->long_sent&&duration>=50000&&duration<=700000){if(s->double_candidate){emit(s,TE_DOUBLE,now,s->zone);s->double_candidate=false;}else{s->pending=true;s->pending_zone=s->zone;s->pending_at=now;}}
  // 701-799ms is an explicit unclassified interval, not a second short.
 }
 s->mask=mask;
}
