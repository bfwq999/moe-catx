// PAOPAO Sleep OS - local animation engine for the 360x360 white-noise dials.
//
// Each frame: every rectangle an effect touches (now or in the previous frame) is first restored
// from the untouched scene picture ("base", RGB565), then the effects are composited in a fixed
// order (environment first, cat last) into the frame the display shows ("fb"). Only these
// rectangles are pushed to the panel. Everything is a pure function of the time since the dial
// was shown, so pause / single-step / scrubbing in the preview show exactly the device frames.
//
// Nothing here depends on ESP-IDF or LVGL: the file is compiled on the Mac for the parity test,
// and preview/sleep_fx.js is a line-by-line port (bit-exact, see sleep-os/tools/parity_test.sh).
// Integer math only (no float, no libm) so C and JavaScript give identical pixels.

#ifndef SLEEP_FX_H
#define SLEEP_FX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SFX_W 360
#define SFX_H 360
#define SFX_MAX_EFFECTS 16
#define SFX_MAX_RECTS 48
#define SFX_MAX_CHUNKS 32

typedef enum {
    SFX_FIRE = 1,     // firebox: flame layer advected over a flame-free plate, embers, sparks
    SFX_GLOW,         // candle / lamp halo flicker (brightness only, radial falloff)
    SFX_BREATH,       // back and tail rise and fall, anchored on the floor; intro breaths
    SFX_BEND,         // ear twitch: bend around the ear base, stronger towards the tip
    SFX_FACE,         // aligned face patches (eyes / mouth) following a keyframe timeline
    SFX_SKY,          // twinkling stars and an occasional meteor, only on sky pixels
    SFX_FLOOR,        // warm floor reflections following the fire
    SFX_LAMP,         // kerosene-lamp flame sway and halo
    SFX_WATER,        // sea surface: ripples by depth, waves moving to the shore, moonlight breaking up
    SFX_SURF,         // shore foam: forms, runs up, spreads, draws back and dissolves
    SFX_SWAY,         // plants in the wind: stems fixed, tips move
    SFX_CURTAIN,      // curtain hem sways, top fixed, objects in front stay put
    SFX_HALO,         // slow light change around a lamp, the lamp itself unchanged
    SFX_CLOUD,        // existing clouds drift slowly in front of the night sky
    SFX_PURR,         // tiny chest movement following the purr's loudness envelope
    SFX_PERSON,       // a blurred background person nods / turns the head / moves the shoulders, with pauses
    SFX_STEAM,        // steam from a cup: rises, bends, fades and dissolves
    SFX_WIND,         // plants sway left and right (weight 0 at stems / roots)
    SFX_FIREFLY,      // fireflies wander and blink irregularly (painted ones erased)
    SFX_RAIN,         // raindrops run down the window glass, refracting the view behind them
    SFX_WASH,         // waves wash up the beach as a foam line and draw back
    SFX_VEIL,         // a small cloud drifts across the moon, hiding it for a while
    SFX_LIGHTS,       // distant city lights (and their reflections) twinkle
    SFX_SHEET,        // the sheet next to the cat gives a little with its breathing
    SFX_TRAIL,        // the drops painted on the glass slide slowly down, trail by trail
    SFX_FLASH,        // lightning outside the window at a fixed rhythm
} sfx_type_t;

typedef struct {
    int16_t x0, y0, x1, y1;   // rectangle, x1/y1 exclusive
} sfx_rect_t;

typedef struct {
    int16_t x, y;
    uint16_t period_ms;
    uint16_t phase_ms;
    uint8_t peak;             // 0..255 brightness added at the top of a twinkle
} sfx_star_t;

typedef struct {
    uint32_t t_ms;            // from this time on ...
    uint8_t eye;              // ... show eye patch EYE<n> (0 = the picture's own closed eyes)
    uint8_t mouth;            // ... and mouth patch MOU<n> (0 = the picture's own mouth)
} sfx_key_t;

typedef struct {
    sfx_type_t type;
    sfx_rect_t rect;
    int32_t p[16];            // type specific, see sleep_fx.c
    const sfx_star_t* stars;  // SFX_SKY
    int star_count;
    const sfx_key_t* keys;    // SFX_FACE
    int key_count;
} sfx_effect_t;

typedef struct {
    const char* id;           // "fireplace", ...
    int effect_count;
    sfx_effect_t effects[SFX_MAX_EFFECTS];
} sfx_scene_t;

// Pixel resources of a scene (sleep_<id>.fx in the assets, built by tools/fx/make_*_fx.py)
enum { SFX_RES_RGB888 = 1, SFX_RES_U8 = 2, SFX_RES_PATCH = 3 };
typedef struct {
    char tag[4];
    int16_t x, y, w, h;
    uint8_t kind;
    const uint8_t* data;      // RGB888: w*h*3; U8: w*h; PATCH: w*h mask then w*h RGB565 (LE)
    uint32_t size;
} sfx_chunk_t;

typedef struct {
    int count;
    sfx_chunk_t chunks[SFX_MAX_CHUNKS];
} sfx_res_t;

// Runtime state of one dial
typedef struct {
    const sfx_scene_t* scene;
    const sfx_res_t* res;
    uint32_t enabled_mask;        // bit i = effect i is running
    uint32_t was_active_mask;     // effects that drew something last frame (must be restored)
    uint32_t force_t[SFX_MAX_EFFECTS];  // start time of a forced event + 1 (0 = none)
    int32_t audio_ms;             // position in the playing loop for SFX_PURR, -1 = follow the dial clock
} sfx_state_t;

typedef struct {
    int count;
    sfx_rect_t rects[SFX_MAX_RECTS];
    uint32_t pixels;              // total pixels touched (= pixels sent to the panel)
} sfx_dirty_t;

// Parse a resource blob ("SFXR" ...). The blob must stay in memory. Returns 0 on success.
int sfx_res_parse(sfx_res_t* res, const uint8_t* blob, uint32_t size);
const sfx_chunk_t* sfx_res_get(const sfx_res_t* res, const char* tag);

void sfx_init(sfx_state_t* st, const sfx_scene_t* scene, const sfx_res_t* res);

// Render the frame for time t_ms (since the dial was shown). base and fb are SFX_W x SFX_H RGB565,
// fb must start as a copy of base. Returns the rectangles that changed.
void sfx_render(sfx_state_t* st, const uint16_t* base, uint16_t* fb, uint32_t t_ms, sfx_dirty_t* dirty);

// Start the event of an effect right now (ear twitch, meteor) for testing.
void sfx_trigger(sfx_state_t* st, int effect_index, uint32_t t_ms);

// Index of the nth effect of a type, -1 if the scene has none
int sfx_find(const sfx_scene_t* scene, sfx_type_t type, int nth);

// Built-in scene descriptions (coordinates measured on the 360x360 artwork)
const sfx_scene_t* sfx_scene_fireplace(void);
const sfx_scene_t* sfx_scene_ocean(void);
const sfx_scene_t* sfx_scene_purr(void);
const sfx_scene_t* sfx_scene_cafe(void);
const sfx_scene_t* sfx_scene_forest(void);
const sfx_scene_t* sfx_scene_rain(void);

#ifdef __cplusplus
}
#endif

#endif  // SLEEP_FX_H
