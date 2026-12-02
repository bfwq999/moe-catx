#pragma once
#include <stdint.h>
#include <stdbool.h>
/* User accepted natural double-touch release-to-press window, 2026-10-03. */
#define TOUCH_DOUBLE_MIN_GAP_US INT64_C(80000)
#define TOUCH_DOUBLE_MAX_GAP_US INT64_C(450000)
typedef enum {TE_DOWN,TE_HOLD,TE_UP,TE_SHORT,TE_LONG,TE_DOUBLE,TE_CONTINUOUS} TouchEventType;
typedef enum {TZ_BACK=1,TZ_RIGHT=2,TZ_LEFT=4,TZ_BOTH=6} TouchZone;
typedef struct {TouchEventType type;TouchZone zone;uint32_t session;int64_t time_us,started_us;bool simulated;} TouchEvent;
typedef void (*TouchEmit)(const TouchEvent *,void *);
typedef struct {unsigned mask;TouchZone zone,pending_zone;uint32_t session;int64_t started,hold_at,pending_at;bool long_sent,continuous_sent,double_candidate,pending,simulated;TouchEmit emit;void *context;} TouchEventController;
void touch_events_init(TouchEventController *,TouchEmit,void *);
void touch_events_feed(TouchEventController *,unsigned mask,int64_t now,bool simulated);
void touch_events_cancel(TouchEventController *);
