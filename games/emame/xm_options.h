
const char *xm_opt_sect[] = {
  "Digital sound",
  "Sound mixer",
  "Video",
  "Vector Games",
  "X11",
  "X11-input",
  "Sound",
  "Input",
  "File Input/Output",
  "Mame"
};

static struct optterm optlst[] = {
{"dp", "dsp-plugin", BY_VALUE, 0,
 "Select which plugin to use for digital sound "},
{"ti", "timer", YES_NO, 0,
 "Use / don't use timer based audio (normally it " \
 "will be used automagically when nescesarry)"},
{"smp", "sound-mixer-plugin", BY_VALUE, 1,
 "Select which plugin to use for the sound mixer"},
{"b", "bpp", BY_VALUE, 2,
 "Specify the colordepth the core should render, " \
 "one of: auto(0), 8, 16"},
{"hs", "heightscale", BY_VALUE, 2,
 "Set Y-Scale aspect ratio "},
{"ws", "widthscale", BY_VALUE, 2,
 "Set X-Scale aspect ratio "},
{"s", "scale", BY_VALUE, 2,
 "Set X-Y Scale to the same aspect ratio. For " \
 "vector games scale (and also width- and" \
 "heightscale) may have value's like 1.5 and even" \
 "0.5. For scaling of regular games this will be" \
 "rounded to an int"},
{"adb", "autodouble", YES_NO, 2,
 "Enable/disable automatic scale doubling for 1:2 " \
 "pixel aspect ratio games"},
{"dt", "dirty", YES_NO, 2,
 "Enable/disable use of dirty rectangles "},
{"sl", "scanlines", YES_NO, 2,
 "Enable/disable displaying simulated scanlines "},
{"a", "artwork", YES_NO, 2,
 "Use/don't use artwork if available "},
{"fsr", "frameskipper", BY_VALUE, 2,
 "Select which autoframeskip and throttle " \
 "routines to use. Available choices are:" \
 "0 Dos frameskip code" \
 "1 Enhanced frameskip code by William A. Barath"},
{"th", "throttle", YES_NO, 2,
 "Enable/disable throttle "},
{"si", "sleepidle", YES_NO, 2,
 "Enable/disable sleep during idle "},
{"afs", "autoframeskip", YES_NO, 2,
 "Enable/disable autoframeskip "},
{"mafs", "maxautoframeskip", BY_VALUE, 2,
 "Set highest allowed frameskip for autoframeskip"},
{"fs", "frameskip", BY_VALUE, 2,
 "Set frameskip when not using autoframeskip "},
{"brt", "brightness", BY_VALUE, 2,
 "Set the brightness (0-100%%) "},
{"gc", "gamma-correction", BY_VALUE, 2,
 "Set the gamma-correction (0.5-2.0)"},
{"nr", "norotate", ENABLE, 2,
 "Disable rotation "},
{"rr", "ror", ENABLE, 2,
 "Rotate display 90 degrees rigth "},
{"rl", "rol", ENABLE, 2,
 "Rotate display 90 degrees left "},
{"fx", "flipx", ENABLE, 2,
 "Flip X axis "},
{"fy", "flipy", ENABLE, 2,
 "Flip Y axis "},
{"vres", "vectorres", BY_VALUE, 3,
 "Always scale vectorgames to XresxYres, keeping " \
 "their aspect ratio. This overrides the scale" \
 "options"},
{"B", "beam", BY_VALUE, 3,
 "Set the beam size for vector games "},
{"f", "flicker", BY_VALUE, 3,
 "Set the flicker for vector games "},
{"aa", "antialias", YES_NO, 3,
 "Enable/disable antialiasing "},
{"t", "translucency", YES_NO, 3,
 "Enable/disable tranlucency "},
{"x11", "x11-mode", BY_VALUE, 4,
 "Select x11 video mode: (if compiled in) " \
 "0 Normal window (hotkey left-alt + insert)" \
 "1 Fullscreen DGA (hotkey left-alt + home)"},
{"cu", "cursor", YES_NO, 4,
 "Show/ don't show the cursor "},
{"ms", "mitshm", YES_NO, 4,
 "Use / don't use MIT Shared Mem (if available " \
 "and compiled in)"},
{"xs", "xsync", YES_NO, 4,
 "Use / don't use XSync instead of XFlush as " \
 "screen refresh method"},
{"p", "privatecmap", YES_NO, 4,
 "Enable/disable use of private color map "},
{"x", "xil", YES_NO, 4,
 "Enable/disable use of XIL for scaling (if " \
 "available and compiled in)"},
{"mtx", "mtxil", YES_NO, 4,
 "Enable/disable multi threading of XIL "},
{"geo", "geometry", BY_VALUE, 4,
 "Specify the location of the window "},
{"gm", "grabmouse", YES_NO, 5,
 "Enable/disable mousegrabbing (also alt + " \
 "pagedown)"},
{"wk", "winkeys", YES_NO, 5,
 "Enable/disable mapping of windowskeys under X "},
{"mk", "mapkey", BY_VALUE, 5,
 "Set a specific key mapping, see xmamerc.dist "},
{"snd", "sound", YES_NO, 6,
 "Enable/disable sound (if available) "},
{"sam", "samples", YES_NO, 6,
 "Use/don't use samples (if available) "},
{"fsnd", "fakesound", ENABLE, 6,
 "Generate sound even when sound is disabled, " \
 "this is needed for some games which won't run" \
 "without sound"},
{"sf", "samplefreq", BY_VALUE, 6,
 "Set the playback sample-frequency/rate "},
{"bs", "bufsize", BY_VALUE, 6,
 "Number of frames of sound to buffer "},
{"v", "volume", BY_VALUE, 6,
 "Set volume to <int> db, (-32 (soft) - 0(loud) ) "},
{"ad", "audiodevice", BY_VALUE, 6,
 "Use an alternative audiodevice "},
{"md", "mixerdevice", BY_VALUE, 6,
 "Use an alternative mixerdevice "},
{"jt", "joytype", BY_VALUE, 7,
 "Select type of joystick support to use: " \
 "0 No joystick" \
 "1 i386 style joystick driver (if compiled in)" \
 "2 Fm Town Pad support (if compiled in)" \
 "3 X11 input extension joystick (if compiled in)" \
 "4 new i386 linux 1.x.x joystick driver(if" \
 "compiled in)" \
 "5 NetBSD USB joystick driver (if compiled in)"},
{"as", "analogstick", YES_NO, 7,
 "Use Joystick as analog for analog controls "},
{"jdev", "joydevname", BY_VALUE, 7,
 "Joystick device prefix (defaults to /dev/js) "},
{"m", "mouse", YES_NO, 7,
 "Enable/disable mouse (if supported) "},
{"hr", "hotrod", ENABLE, 7,
 "Enable HotRod joystick support "},
{"hr", "hotrodse", ENABLE, 7,
 "Select HotRod SE joystick support "},
{"rp", "rompath", BY_VALUE, 8,
 "Set the rom search path "},
{"sd", "spooldir", BY_VALUE, 8,
 "Set highscore spooldir "},
{"ssd", "screenshotdir", BY_VALUE, 8,
 "Set dir to store screenshots in "},
{"cf", "cheatfile", BY_VALUE, 8,
 "Set the file to use as cheat database "},
{"hif", "hiscorefile", BY_VALUE, 8,
 "Set the file to use as high score database "},
{"hf", "historyfile", BY_VALUE, 8,
 "Set the file to use as history database "},
{"mf", "mameinfofile", BY_VALUE, 8,
 "Set the file to use as mameinfo database "},
{"rec", "record", BY_VALUE, 8,
 "Set a file to record keypresses into "},
{"pb", "playback", BY_VALUE, 8,
 "Set a file to playback keypresses from "},
{"L", "log", BY_VALUE, 8,
 "Set a file to log debug info to "},
{"c", "cheat", YES_NO, 9,
   "Enable/disable cheat subsystem"}
};

#define NOPT (int)(sizeof(optlst)/sizeof(struct optterm))
