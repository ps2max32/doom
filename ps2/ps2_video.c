/* ps2_video.c: the screen, the clock and the pad of PrBoom+ on maxsdk, in
   place of SDL/i_video.c and SDL/i_joy.c. The renderer is PrBoom+'s OpenGL one
   on libgl; the picture the TV's mode. */

#include "config.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <mx/mx.h>
#include <mx/frame.h>
#include <mx/gs.h>
#include <mx/hires.h>
#include <mx/pad.h>
#include <mxgl.h>

#include "doomstat.h"
#include "g_game.h"
#include "doomdef.h"
#include "doomtype.h"
#include "v_video.h"
#include "r_draw.h"
#include "r_main.h"
#include "d_main.h"
#include "d_event.h"
#include "i_video.h"
#include "i_joy.h"
#include "m_argv.h"
#include "m_misc.h"
#include "st_stuff.h"
#include "am_map.h"
#include "lprintf.h"
#include "e6y.h"
#include "gl_struct.h"
#include "gl_intern.h"
#include "runcfg.h"

void ps2_audio_pump(void);
void ps2_audio_report(void);

void mx_exit(int status) __attribute__((noreturn));
void M_ChangeFOV(void);
void R_InitMeltRes(void);
void R_InitSpritesRes(void);
void R_InitPlanesRes(void);
void R_InitVisplanesRes(void);
void deh_changeCompTranslucency(void);

int gl_colorbuffer_bits = 16, gl_depthbuffer_bits = 16;
SDL_Window *sdl_window;
SDL_Renderer *sdl_renderer;
int use_fullscreen = 1, desired_fullscreen = 1, exclusive_fullscreen, render_vsync = 1;
int render_screen_multiply = 1, integer_scaling, vanilla_keymap;
int renderW, renderH, process_affinity_mask, process_priority;
dboolean window_focused = true;
/* General, Screen Resolution: "auto" (the system's mode, MXOS's video.mode)
   and the modes MXOS allows on this TV by name (libgl's mxgl_modes); the
   config keeps the name */
const char *screen_resolutions_list[18] = {"auto", NULL};
const char *screen_resolution = "auto";
int ps2_video_apply; /* General, Apply Screen Resolution (m_menu.c) */
const char *sdl_video_window_pos = "center";

/* ---- the clock: the EE's counter, wrapped into 64 bits ------------------- */

static u64 cycles(void) {
  static u32 last, high;
  u32 c = mx_count();
  if (c < last)
    high++;
  last = c;
  return (u64)high << 32 | c;
}
Uint32 SDL_GetTicks(void) { return (Uint32)(cycles() / (MX_EE_HZ / 1000)); }
void SDL_Delay(Uint32 ms) {
  u64 end = cycles() + (u64)ms * (MX_EE_HZ / 1000);
  while (cycles() < end)
    ;
}

/* ---- the screen ---------------------------------------------------------- */

static int field_rate = 60, mode_cur = -1;

/* the mode of screen_resolution, drawn as the system draws (libgl's
   MXGL_SYSTEM: the shell's beam racing and colour depth); 1 if it changed */
static int start_mode(void) {
  int mode = mxgl_mode_by_label(screen_resolution) | MXGL_SYSTEM;
#if PS2_MODE >= 0
  mode = PS2_MODE;
#endif
  if (mode == mode_cur)
    return 0;
  mode_cur = mode;
  if (mxgl_set_mode(mode) < 0)
    mx_printf("ps2: beam racing: not enough memory\n");
  mx_frame_vsync(1); /* a frame a field */
  field_rate = mxgl_hz();
  return 1;
}

static void modes_list(void) {
  static int list[16];
  int n = mxgl_modes(list, 16);
  for (int i = 0; i < n; i++)
    screen_resolutions_list[i + 1] = mxgl_mode_label(list[i]);
  screen_resolutions_list[n + 1] = NULL;
}

void I_PreInitGraphics(void) {
  mxgl_init();
  mxgl_show_stats = PS2_STATS;
  mxgl_texture_quality(MXGL_TEX_AUTO);
  modes_list();
  start_mode();
}
void I_InitScreenResolution(void) {
  int w, h;
  mxgl_screen(&w, &h);
  V_InitMode(VID_MODEGL);
  SCREENWIDTH = w;
  SCREENHEIGHT = h;
  SCREENPITCH = SCREENWIDTH;
  V_DestroyUnusedTrueColorPalettes();
  V_FreeScreens();
  for (int i = 0; i < 5; i++) {
    if (i == 3)
      continue;
    screens[i].width = SCREENWIDTH;
    screens[i].height = SCREENHEIGHT;
    screens[i].byte_pitch = SCREENPITCH;
    screens[i].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16);
    screens[i].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32);
  }
  R_InitMeltRes();
  R_InitSpritesRes();
  R_InitBuffersRes();
  R_InitPlanesRes();
  R_InitVisplanesRes();
  lprintf(LO_INFO, "I_InitScreenResolution: %dx%d\n", SCREENWIDTH, SCREENHEIGHT);
}
void I_UpdateRenderSize(void) { renderW = SCREENWIDTH, renderH = SCREENHEIGHT; }
video_mode_t I_GetModeFromString(const char *s) { return VID_MODEGL; }
extern int render_aspect;
void I_UpdateVideoMode(void) {
  /* the menu's Screen Resolution: the mode again, the screens at its size */
  if (start_mode())
    I_InitScreenResolution();
  /* the picture's shape: 16:9 in the 720 and 1080 line modes and with the
     system's video.aspect 16:9, else 4:3 (PrBoom's render_aspect 1, 3) */
  render_aspect = mxgl_wide() ? 1 : 3;
  I_UpdateRenderSize();
  R_ExecuteSetViewSize();
  V_SetPalette(0);
  ST_SetResolution();
  AM_SetResolution();
  gld_Init(SCREENWIDTH, SCREENHEIGHT);
  M_ChangeFOV();
  deh_changeCompTranslucency();
}
void I_InitGraphics(void) {
  static int done;
  if (done)
    return;
  done = 1;
  I_UpdateVideoMode();
  mx_pad_init();
}
void I_ShutdownGraphics(void) {}
void I_SetWindowCaption(void) {}
void I_SetWindowIcon(void) {}
void I_SetPalette(int pal) {}
void I_UpdateNoBlit(void) {}
void I_StartFrame(void) {}
void UpdateGrab(void) {}
int I_ScreenShot(const char *fname) { return 0; }
unsigned char *I_GrabScreen(void) { return NULL; }
void I_FinishUpdate(void) { gld_Finish(); }

/* the end of a frame (gld_Finish): frames in each second's fields */
static int frames, sec_frames, fps_min = 1000, dropped;
static u32 sec_at;
void ps2_swap(void) {
  mxgl_end_frame();
  mxgl_frame_done();
  ps2_audio_pump();
  frames++;
  sec_frames++;
  u32 v = mx_gs.vsync;
  if (!sec_at)
    sec_at = v;
  else if (v - sec_at >= (u32)field_rate) {
    int f = sec_frames * field_rate / (int)(v - sec_at);
    mx_printf("ps2: frame %d: %d fps\n", frames, f);
    if (frames > 240) {
      if (f < fps_min)
        fps_min = f;
      dropped += (int)(v - sec_at) - sec_frames;
    }
    sec_at = v;
    sec_frames = 0;
  }
  if (PS2_FRAMES && frames >= PS2_FRAMES) {
    int r = mxgl_screenshot("doom.tga");
    mx_printf("ps2: %d frames, slowest second %d fps, %d fields dropped, picture %d\n", frames, fps_min, dropped, r);
    mx_printf("ps2: GS late %u, EE late %u fields\n", mx_gs.missed, mx_gs.starved);
    if (mxgl_mode_flags() & MXGL_BEAM)
      mx_printf("ps2: beam: %u late, %u held, %u too large, longest %u %u %u %u us\n", mx_hires_stats.late,
                mx_hires_stats.held, mx_hires_stats.rec_full, mx_hires_stats.pass_us[0],
                mx_hires_stats.pass_us[1], mx_hires_stats.pass_us[2], mx_hires_stats.pass_us[3]);
    ps2_audio_report();
    mx_exit(0);
  }
}

int gluBuild2DMipmaps(GLenum target, GLint fmt, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data) {
  glTexImage2D(target, 0, fmt, w, h, 0, format, type, data);
  return 0;
}

/* after the config: what this screen and libgl need */
extern int render_aspect, render_stretch_hud_default, render_stretch_hud, render_wipescreen, gl_skymode;
extern int snd_samplerate, use_experimental_music;
extern const char *snd_midiplayer;

void ps2_defaults(void) {
  render_aspect = mxgl_wide() ? 1 : 3; /* the picture's shape (I_UpdateVideoMode) */
  /* an older config's "640x480": auto */
  if (mxgl_mode_by_label(screen_resolution) == MXGL_SD)
    screen_resolution = "auto";
  render_stretch_hud_default = render_stretch_hud = patch_stretch_full;
  gl_skymode = skytype_skydome;   /* the standard sky is glTexGen, not in libgl */
  render_wipescreen = 0;          /* a copy of the screen: not with beam racing */
  gl_lightmode_default = gl_lightmode_fogbased; /* the GS's fog: distance as in Doom, and free */
  /* the effects are 11025 Hz; the music is the OPL synth, from the WAD's GENMIDI */
  snd_samplerate = 22050;
  use_experimental_music = 1;
  snd_midiplayer = "opl2";
}

/* ---- the pad: keys and the mouse the game knows --------------------------- */

int usejoystick;
int joyleft, joyright, joyup, joydown;
void I_InitJoystick(void) {}
void I_PollJoystick(void) {}

/* The pad as in Quake 1, 2 and 3: the d-pad the arrows, the left stick
   moves (forward and to the side, as far as it is pushed), the right stick
   turns, R1 and R2 fire, X uses (Enter in the menus), O uses (back in the
   menus), square and triangle the next and the previous weapon, L1 the other
   speed (walk, with autorun), START the menu, SELECT the map. The keys are
   the game's bindings, so a changed binding keeps the pad's button. */
enum { PK_KEY, PK_FIRE, PK_USE, PK_NEXT, PK_PREV, PK_SPEED };
static const struct {
  u32 bit;
  int what, key, menu_key; /* menu_key: in the menus, if not 0 */
} pad_keys[] = {
    {MX_PAD_UP, PK_KEY, KEYD_UPARROW, 0},       {MX_PAD_DOWN, PK_KEY, KEYD_DOWNARROW, 0},
    {MX_PAD_LEFT, PK_KEY, KEYD_LEFTARROW, 0},   {MX_PAD_RIGHT, PK_KEY, KEYD_RIGHTARROW, 0},
    {MX_PAD_R1, PK_FIRE, 0, 0},                 {MX_PAD_R2, PK_FIRE, 0, 0},
    {MX_PAD_CROSS, PK_USE, 0, KEYD_ENTER},      {MX_PAD_CIRCLE, PK_USE, 0, KEYD_BACKSPACE},
    {MX_PAD_SQUARE, PK_NEXT, 0, 0},             {MX_PAD_TRIANGLE, PK_PREV, 0, 0},
    {MX_PAD_L1, PK_SPEED, 0, 0},                {MX_PAD_START, PK_KEY, KEYD_ESCAPE, 0},
    {MX_PAD_SELECT, PK_KEY, KEYD_TAB, 0},
};

static void key(int k, int down) {
  event_t e = {0};
  e.type = down ? ev_keydown : ev_keyup;
  e.data1 = k;
  D_PostEvent(&e);
}

static int pad_key(unsigned i) {
  if (pad_keys[i].menu_key && menuactive)
    return pad_keys[i].menu_key;
  switch (pad_keys[i].what) {
  case PK_FIRE: return key_fire;
  case PK_USE: return key_use;
  case PK_NEXT: return key_nextweapon;
  case PK_PREV: return key_prevweapon;
  case PK_SPEED: return key_speed;
  }
  return pad_keys[i].key;
}

/* the keys held by the test script */
static u32 script_buttons(float *turn) {
  *turn = 0;
#if PS2_PLAY == 2
  return frames > 300 && frames % 60 < 8 ? MX_PAD_CROSS : 0;
#elif PS2_PLAY
  int s = frames / 60;
  *turn = (s % 3 == 2) ? ((s / 3) & 1 ? 0.5f : -0.5f) : 0;
  return MX_PAD_UP | (s % 4 == 3 ? MX_PAD_R1 : 0) | (s % 5 == 4 ? MX_PAD_L1 : 0);
#else
  return 0;
#endif
}

/* the sticks: right x, y, left x, y, -1 .. 1, shaped */
static float stick[4];

/* A stick's two axes as a PS4 or PS5 game (and Quake here) takes them: a
   round dead zone dz (0.22 of the reach: drift, also diagonal), the rest
   stretched to 0 .. 1 and raised to the power curve (1: linear; 2: finer
   aim near the middle, full speed at the edge), the direction kept */
static void stick_shape(float *x, float *y, float dz, float curve) {
  float m = sqrtf(*x * *x + *y * *y);
  if (m <= dz || m <= 0) {
    *x = *y = 0;
    return;
  }
  float s = (m - dz) / (1 - dz);
  if (s > 1)
    s = 1;
  s = powf(s, curve);
  *x *= s / m;
  *y *= s / m;
}

/* maxsdk puts a stick's resting middle at 128 (mx_pad_sticks) */
static float stick_raw(u8 v) {
  float f = ((int)v - 128) / 127.0f;
  return f < -1 ? -1 : f > 1 ? 1 : f;
}

void I_StartTic(void) {
  static u32 last;
  static int down_key[sizeof pad_keys / sizeof pad_keys[0]];
  float script_turn;
  u32 held = mx_pad_buttons(0) | script_buttons(&script_turn);
  for (unsigned i = 0; i < sizeof pad_keys / sizeof pad_keys[0]; i++) {
    if (!((held ^ last) & pad_keys[i].bit))
      continue;
    /* the key that went down goes up, also when the menu came or went */
    if (held & pad_keys[i].bit)
      key(down_key[i] = pad_key(i), 1);
    else
      key(down_key[i], 0);
  }
  last = held;
  u8 st[4];
  if (mx_pad_sticks(0, st)) {
    for (int k = 0; k < 4; k++)
      stick[k] = stick_raw(st[k]);
    stick_shape(&stick[0], &stick[1], 0.22f, 2); /* turn */
    stick_shape(&stick[2], &stick[3], 0.22f, 1); /* move */
  } else
    memset(stick, 0, sizeof stick);
  if (script_turn)
    stick[0] = script_turn;
}

/* the sticks' part of a tic's command (G_BuildTiccmd): the move as far as
   the left stick is pushed, at one speed on both axes (the game's forward
   speed, so the move goes where the stick points), and the turn, at full
   reach the game's fast turn of the keys (1280 a tic, about 250 degrees a
   second) */
void I_StickTiccmd(int *forward, int *side, int *turn, int speed) {
  if (menuactive)
    return;
  extern fixed_t forwardmove[2];
  *forward -= (int)(stick[3] * forwardmove[speed]);
  *side += (int)(stick[2] * forwardmove[speed]);
  *turn -= (int)(stick[0] * 1280);
}

/* ---- main ----------------------------------------------------------------- */

int doom_main(int argc, char **argv);

/* -data <dir>: the IWAD's directory (game.ini's data=, {data}: shared
   PS2MAX/DATA/doom): any of the IWADs prboom-plus knows there (doom2.wad,
   doom.wad, freedoom2.wad, ...); prboom-plus.wad and what the game writes
   (its config, saves: HOME) next to the ELF. Without it as before: all of
   it in ./doom, doom2.wad. The program's other arguments go to the game. */
int main(int argc, char **argv) {
  static char line[256] = "doom -nomouse " PS2_ARGS;
  static char *args[32];
  int n = 0;
  for (char *p = strtok(line, " "); p && n < 31; p = strtok(NULL, " "))
    args[n++] = p;
  const char *data = NULL;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-data") && i + 1 < argc)
      data = argv[++i];
    else if (n < 31)
      args[n++] = argv[i];
  }
  if (data) {
    setenv("HOME", "/", 1);
    setenv("DOOMWADDIR", data, 1);
  } else {
    if (n < 30)
      args[n++] = "-iwad", args[n++] = "doom2.wad";
    chdir("/doom");
    setenv("HOME", "/doom", 1);
    setenv("DOOMWADDIR", "/doom", 1);
  }
  return doom_main(n, args);
}

/* what is not here: video capture, UMAPINFO (a C++ parser, for some custom WADs) and GL
   that only optional features call */
#include "i_capture.h"
#include "umapinfo.h"
const char *cap_soundcommand = "", *cap_videocommand = "", *cap_muxcommand = "", *cap_tempfile1 = "", *cap_tempfile2 = "";
int cap_remove_tempfiles, cap_fps, cap_frac, cap_wipescreen, capturing_video;
void I_CapturePrep(const char *fn) {}
void I_CaptureFrame(void) {}
void I_CaptureFinish(void) {}
struct MapList Maps;
int ParseUMapInfo(const unsigned char *lump, size_t size, void (*err)(const char *fmt, ...)) { return 0; }
void *screen;
void glCopyTexSubImage2D(GLenum t, GLint l, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h) {}
void glGetTexImage(GLenum t, GLint l, GLenum f, GLenum ty, void *p) {}
void glGetTexLevelParameteriv(GLenum t, GLint l, GLenum n, GLint *p) { *p = 0; }
void glTexGenf(GLenum c, GLenum n, GLfloat v) {}
void glTexGenfv(GLenum c, GLenum n, const GLfloat *v) {}
