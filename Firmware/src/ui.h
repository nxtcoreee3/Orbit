#pragma once
#include "hw.h"
struct V3 { float x, y, z; };
struct Face { int16_t p[4][3], n[3]; uint32_t c; };  // corners in 1/4096, unit normal in 1/16384, layer in the top byte of c
struct Mesh {
  std::vector<Face> f;
  uint8_t layer = 0;  // 1 = detail stuck on the front, always painted over layer 0 when seen from the front
  bool glass = false;  // faces added while true are drawn semi-transparent, so solid parts behind show through
  void quad(V3 a, V3 b, V3 c, V3 d, V3 from, Col col);
  void box(float cx, float cy, float cz, float sx, float sy, float sz, Col c, float rotZ = 0);
  void cyl(V3 a, V3 b, float ra, float rb, int n, Col c, Col cap);
  void blob(V3 c, V3 r, int nu, int nv, Col top, Col bot, float rz = 0, float ry = 0);
  void ball(V3 c, float r, int nu, int nv, Col top, Col bot);
  void rbox(float cx, float cy, float cz, float sx, float sy, float sz, float r, Col c, float rotZ = 0, float bevel = .05f);
  void torus(V3 c, float R, float r, int n, int m, Col a, Col b, float from = 0, float to = 6.2832f, bool flat = false);
};
struct App {
  const char *name, *tag;
  Col col;
  const char *what, *how, *tip;
  void (*icon)(Mesh&);
  void (*run)();
  Mesh mesh;
};
extern App apps[];
extern const int appCount;
// The menu shows categories first. Each one lists its programs by their run function, so the order of apps[] can stay as it is.
struct Group {
  const char *name, *tag;
  Col col;
  void (*icon)(Mesh&);
  void (*run[8])();
  Mesh mesh;
};
extern Group groups[];
extern const int groupCount;             // the last one is Beta Projects, shown only with Developer Options on

namespace ui {
extern const Col BG, PANEL, LINE, TXT, DIM, GOOD, WARN, BAD;
extern App* cur;
extern float t;    // seconds
extern float dt;   // length of the last frame, so motion runs at the same speed at any frame rate
extern float fps;
float ease(float k);   // share of the way to a target this frame (k = share per 1/50 s)
float fade(float k);   // the matching multiplier for something that dies away
// Decoration goes through these, so static mode (Settings) can hold it still. Live data should not use them.
inline float anim(float live, float rest = 0) { return hw::cfg.still ? rest : live; }
inline float glide(float k) { return hw::cfg.still ? 1 : ease(k); }  // like ease(), for lists and cards that slide
float sway(float amount = .6f);                // yaw for a model that gently looks left and right
float ripple(float speed, int i, int n);       // 0..1: how far ring i of n has travelled outward
void glow(Col c, float lo, float hi, float speed);  // a soft wave around the light ring
void draw3d(const Mesh& m, float cx, float cy, float size, float yaw, float pitch, float roll = 0, float light = 1);
void backdrop(Col accent, float drift);
bool frame(In& in, const char* hint);   // false when the user leaves the program. Hint: "Turn: choose    Press: open"
In input();                             // for programs that draw the whole screen themselves instead of calling frame()
void hintLine(const char* hint, int y = 159);
void present();
void text(int x, int y, const char* s, Col c, const lgfx::IFont* f, lgfx::textdatum_t d = lgfx::top_left);
void textf(int x, int y, Col c, const lgfx::IFont* f, lgfx::textdatum_t d, const char* fmt, ...);
void clipText(int x, int y, int w, const String& s, Col c, const lgfx::IFont* f);
void bar(int x, int y, int w, int h, float v, Col c);
void panel(int x, int y, int w, int h, Col c);
void message(const char* title, const char* body, Col c);  // centred notice inside a frame. With BAD it is the error screen: something does not work
int paragraph(int x, int y, int w, const char* s, Col c, const lgfx::IFont* f = &fonts::DejaVu12, int step = 15);  // returns the y below it
App* find(void (*run)());  // the program behind a run function
bool card(App& a, const char* press, const char* corner = nullptr);  // description card; true = dial pressed
void launch(App& a);
void home();
void splash();
void tutorial();
void spinner(int x, int y, Col c);
int chooseMenu(const char* title, const char* const* items, int n, Col accent);  // vertical dial menu; -1 if cancelled
enum : uint8_t { TYPE_MESSAGE = 1, TYPE_PASSWORD, TYPE_TOWN, TYPE_NAME };  // what is being typed; Orbit Link shows a fitting field
bool keyboard(const char* title, char* buf, int maxlen, uint8_t kind);     // false when cancelled, buf (maxlen + 1 bytes) is then unchanged
void nameEditor(char* buf, int maxlen, Col accent);                        // the keyboard for a name, edits buf in place
// Light ring effects, shared by Light Show and the always-on ambient light.
extern const char* const lightName[];
extern const int lightCount;
Col lightColor(int mode, int i, float hue);  // colour for LED i of an effect, animated by t
void ambientLeds();                           // paints the kept effect (cfg.lightFx) onto the ring; nothing if 0
}
extern const lgfx::GFXfont BIG56, BIG40, BOLD18;  // digits only (BIG56 has A to G and # too), in bigfonts.cpp
#define F_S (&fonts::DejaVu9)
#define F_M (&fonts::DejaVu12)
#define F_L (&fonts::DejaVu18)
#define F_B (&fonts::FreeSansBold9pt7b)
#define F_BB (&fonts::FreeSansBold12pt7b)
