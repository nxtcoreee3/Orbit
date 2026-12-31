#include "apps.h"
#include "phone.h"
#include "ui.h"
SET_LOOP_TASK_STACK_SIZE(20 * 1024);

static const Col K = 0x232B42, G = 0x5B6788, WH = 0xEEF2FA, GOLD = 0xFFC145;
static void iWaves(Mesh& m) { static const float h[] = {.5f, 1.1f, 1.7f, .9f, 1.35f}; m.box(0, .95f, 0, 2.1f, .14f, .8f, K); for (int i = 0; i < 5; i++) m.box(-.8f + i * .4f, .88f - h[i] / 2, 0, .28f, h[i], .4f, mix(0xFF7A45, GOLD, h[i] / 1.7f)); }
static void iListen(Mesh& m) { m.torus({0, 0, 0}, .82f, .10f, 14, 6, 0x36D6C3, 0x2AB3A3, 3.1416f, 6.2832f); for (int s = -1; s <= 1; s += 2) { m.cyl({s * .98f, .25f, 0}, {s * .66f, .25f, 0}, .36f, .42f, 12, K, 0x36D6C3); m.cyl({s * .66f, .25f, 0}, {s * .52f, .25f, 0}, .38f, .34f, 12, WH, WH); } }
static void iRec(Mesh& m) { m.box(0, 0, 0, 1.1f, 1.75f, .42f, 0xC43B4E); m.layer = 1; m.box(0, .1f, -.23f, .86f, 1.2f, .06f, K); m.layer = 2; for (int i = 0; i < 4; i++) m.cyl({(i & 1 ? .21f : -.21f), (i & 2 ? .38f : -.12f), -.24f}, {(i & 1 ? .21f : -.21f), (i & 2 ? .38f : -.12f), -.38f}, .16f, .14f, 10, WH, i == 0 ? 0x4ADE80 : WH); m.layer = 0; m.torus({0, -1.02f, 0}, .2f, .06f, 10, 5, GOLD, GOLD); m.layer = 1; m.box(0, -.68f, -.23f, .18f, .1f, .08f, GOLD); }
static void i24(Mesh& m) { m.cyl({0, 1, 0}, {0, -.55f, 0}, .16f, .07f, 8, WH, WH); m.cyl({0, 1.05f, 0}, {0, .88f, 0}, .6f, .5f, 12, K, G); m.ball({0, -.7f, 0}, .2f, 8, 6, 0xB18CFF, 0x9B70F5); for (int i = 0; i < 2; i++) for (int s = 0; s < 2; s++) { float a = s ? 3.1416f : 0; m.torus({0, -.7f, 0}, .5f + i * .35f, .06f, 6, 5, 0xB18CFF, 0x8E63EE, a - .75f, a + .75f); } }
static void iWifi(Mesh& m) { m.ball({0, .72f, 0}, .2f, 10, 6, WH, 0xD5E4FF); for (int i = 0; i < 3; i++) m.torus({0, .72f, 0}, .55f + i * .45f, .12f, 9, 6, 0x3DA9FC, 0x2C8BDB, 3.93f, 5.5f); }
static void iAir(Mesh& m) { m.box(0, .95f, 0, 2.2f, .12f, .5f, K); static const Col c[] = {0x7DD3FC, 0x38BDF8, 0x0EA5E9}; for (int i = 0; i < 3; i++) m.torus({-.6f + i * .6f, .9f, (i - 1) * .24f}, .62f + (i == 1) * .5f, .08f, 12, 5, c[i], mix(c[i], 0, .2f), 3.1416f, 6.2832f); }
static void iBle(Mesh& m) { m.cyl({0, 0, .16f}, {0, 0, -.16f}, 1.05f, 1.05f, 20, 0x2A54C8, 0x4C7DFF); m.layer = 1; auto b = [&](float x0, float y0, float x1, float y1) { float dx = x1 - x0, dy = y1 - y0; m.box((x0 + x1) / 2, (y0 + y1) / 2, -.2f, sqrtf(dx * dx + dy * dy) + .1f, .12f, .12f, WH, atan2f(dy, dx)); }; b(0, -.68f, 0, .68f); b(0, -.68f, .36f, -.34f); b(.36f, -.34f, -.36f, .32f); b(0, .68f, .36f, .34f); b(.36f, .34f, -.36f, -.32f); }
static void iMedia(Mesh& m) { m.cyl({0, 0, .3f}, {0, 0, -.2f}, 1, .95f, 22, K, 0x2C3550); m.torus({0, 0, -.2f}, .8f, .1f, 20, 5, 0xF472B6, 0xDB4F9B); m.layer = 1; for (int i = 0; i < 2; i++) m.box(-.17f + i * .34f, 0, -.26f, .18f, .62f, .14f, WH); }
static void iSpeed(Mesh& m) { static const Col c[] = {0x36E0B0, 0x36E0B0, 0xA6E05A, GOLD, 0xFF8A3D, 0xFF4D4D}; for (int i = 0; i < 6; i++) m.torus({0, .25f, 0}, .95f, .15f, 2, 6, c[i], c[i], 2.75f + i * .62f, 2.75f + i * .62f + .56f); m.layer = 1; m.cyl({0, .25f, .1f}, {0, .25f, -.2f}, .2f, .16f, 12, G, WH); m.box(.28f, -.03f, -.1f, .8f, .1f, .08f, 0xFF4D4D, -.78f); }
static void iGps(Mesh& m) { m.ball({0, 0, 0}, .72f, 14, 9, 0x2F9E6E, 0x2F7BE8); m.torus({0, 0, 0}, 1.12f, .04f, 24, 4, GOLD, GOLD, 0, 6.2832f, true); m.box(1.12f, 0, 0, .24f, .24f, .24f, WH); m.box(1.12f, 0, .32f, .2f, .04f, .34f, 0x3DA9FC); m.box(1.12f, 0, -.32f, .2f, .04f, .34f, 0x3DA9FC); }
static void iNfc(Mesh& m) { m.box(0, 0, 0, 1.9f, 1.2f, .1f, 0x34C98E); m.layer = 1; m.box(0, -.32f, -.07f, 1.9f, .2f, .04f, 0x1C7A56); m.box(-.55f, .14f, -.08f, .4f, .32f, .06f, GOLD); m.box(.4f, .34f, -.07f, .7f, .08f, .04f, WH); }
static void iIr(Mesh& m) { m.box(0, .1f, 0, .82f, 1.8f, .34f, K); m.cyl({0, -.8f, 0}, {0, -1, 0}, .2f, .12f, 10, 0xFF4D6D, 0xFF8FA3); m.layer = 1; static const Col c[] = {0xFF4D6D, WH, WH, WH, GOLD, 0x3DA9FC}; for (int i = 0; i < 6; i++) { float x = i & 1 ? .19f : -.19f, y = -.42f + (i / 2) * .42f; m.cyl({x, y, -.16f}, {x, y, -.28f}, .14f, .12f, 8, c[i], c[i]); } }
static void iSound(Mesh& m) { m.ball({0, -.45f, 0}, .52f, 12, 8, 0xC9D3EA, 0x8E9BBD); m.cyl({0, -.05f, 0}, {0, .1f, 0}, .5f, .4f, 12, GOLD, GOLD); m.cyl({0, .1f, 0}, {0, 1.1f, 0}, .34f, .2f, 12, 0xE879F9, K); }
static void iLight(Mesh& m) { for (int i = 0; i < 8; i++) { float a = i * .7854f; m.ball({cosf(a) * .85f, sinf(a) * .85f, 0}, .25f, 8, 5, hsv(i / 8.f, .8f, 1), hsv(i / 8.f, .6f, 1)); } m.torus({0, 0, .1f}, .85f, .09f, 16, 4, K, G); }
static void iCheck(Mesh& m) { m.box(0, 0, 0, 1.4f, 1.4f, .3f, K); m.layer = 1; m.box(-.24f, .16f, -.2f, .5f, .17f, .12f, 0x4ADE80, .8f); m.box(.2f, -.02f, -.2f, .9f, .17f, .12f, 0x4ADE80, -.9f); m.layer = 0; for (int i = 0; i < 4; i++) { float p = -.45f + i * .3f; m.box(p, -.82f, 0, .1f, .22f, .1f, GOLD); m.box(p, .82f, 0, .1f, .22f, .1f, GOLD); m.box(-.82f, p, 0, .22f, .1f, .1f, GOLD); m.box(.82f, p, 0, .22f, .1f, .1f, GOLD); } }
static void iSet(Mesh& m) { for (int i = 0; i < 8; i++) { float a = i * .7854f; m.box(cosf(a) * .92f, sinf(a) * .92f, 0, .34f, .32f, .34f, 0xAAB6D3, a); } m.torus({0, 0, 0}, .62f, .22f, 16, 6, 0xAAB6D3, 0x95A2C2); }

static void iLib(Mesh& m) { static const Col c[] = {0xFF5C7A, 0xFFC145, 0x36D6C3, 0x5B8CFF}; m.box(0, .98f, 0, 2.1f, .14f, .9f, K); for (int i = 0; i < 4; i++) { float h = 1.5f - (i & 1) * .22f, x = -.72f + i * .42f, r = i == 3 ? -.2f : 0; m.layer = 0; m.box(x + (i == 3 ? .1f : 0), .9f - h / 2, 0, .34f, h, .74f, c[i], r); } m.layer = 1; for (int i = 0; i < 3; i++) { float h = 1.5f - (i & 1) * .22f; m.box(-.72f + i * .42f, 1.2f - h, -.39f, .2f, .12f, .03f, WH); } }
static void iPhone(Mesh& m) { m.box(-.25f, 0, 0, 1.05f, 1.95f, .2f, 0x8FA3D6); m.layer = 1; m.box(-.25f, 0, -.12f, .88f, 1.7f, .04f, 0x10162A); m.layer = 2; for (int i = 0; i < 4; i++) m.box(-.45f + (i & 1) * .4f, -.4f + (i / 2) * .4f, -.15f, .26f, .26f, .03f, i == 0 ? 0x4ADE80 : i == 1 ? 0x5B8CFF : i == 2 ? GOLD : 0xFF6B7F); m.layer = 0; for (int i = 0; i < 2; i++) m.torus({.2f, -.3f, 0}, .75f + i * .32f, .06f, 6, 5, 0x4ADE80, 0x36B868, -.75f, .75f); }
static void iMotion(Mesh& m) { m.torus({0, 0, 0}, 1.05f, .08f, 24, 5, 0x7DD3FC, 0x38BDF8); m.torus({0, 0, 0}, .82f, .07f, 22, 5, GOLD, 0xFF8A3D, 0, 6.2832f, true); m.ball({0, 0, 0}, .42f, 12, 8, 0xFF6B7F, 0xD94F66); m.box(0, 0, 0, .1f, 2.0f, .1f, WH); }

static void iPlush(Mesh& m) { buildPlush(m); }
static void iTrack(Mesh& m) { m.cyl({0, 0, .12f}, {0, 0, -.12f}, .9f, .9f, 20, 0xE6EAF2, 0xC2C9D8); m.layer = 1; m.torus({0, .5f, -.13f}, .18f, .05f, 12, 4, 0x2B3450, 0x2B3450); m.ball({0, -.1f, -.14f}, .2f, 8, 5, 0x3DA9FC, 0x2C8BDB); }
static void iNet(Mesh& m) { for (int s = -1; s <= 1; s += 2) { m.cyl({s * .72f, -.7f, 0}, {s * .72f, .5f, 0}, .12f, .08f, 8, 0x2B3450, 0x5B8CFF); m.ball({s * .72f, .62f, 0}, .14f, 8, 5, 0xFFC145, 0xFF8A3D); } for (int i = 0; i < 3; i++) m.torus({0, .3f, 0}, .45f + i * .3f, .05f, 12, 4, 0x36D6C3, 0x2AB3A3, 3.6f, 5.82f); }
static void iEmu(Mesh& m) { m.box(0, 0, 0, 1.8f, 1.15f, .12f, 0x7C5CFF); m.layer = 1; m.box(-.52f, .1f, -.08f, .42f, .32f, .05f, 0xFFC145); for (int i = 0; i < 3; i++) m.torus({.5f, 0, -.09f}, .2f + i * .18f, .04f, 10, 4, 0xFFFFFF, 0xDDE6FF, 5.0f, 6.9f); }
static void iWeb(Mesh& m) { m.box(0, -.18f, 0, 1.7f, 1.0f, .12f, 0x1C2634); m.layer = 1; m.box(0, -.18f, -.07f, 1.42f, .76f, .04f, 0x0E1621); for (int i = 0; i < 3; i++) m.torus({0, .12f, -.1f}, .16f + i * .2f, .045f, 12, 4, 0x36C6FF, 0x2AA9E0, 3.93f, 5.5f); m.ball({0, .12f, -.11f}, .08f, 6, 4, 0x36C6FF, 0x2AA9E0); }
static void iFreq(Mesh& m) { m.cyl({0, 0, .14f}, {0, 0, -.16f}, .55f, .5f, 20, 0x2A3550, 0xFFB13D); m.layer = 1; m.box(0, .34f, -.17f, .08f, .3f, .05f, 0xFFB13D); m.layer = 0; for (int i = 0; i < 3; i++) m.torus({0, 0, 0}, .74f + i * .22f, .05f, 14, 4, 0xFFC145, 0xFF8A3D, 3.93f, 5.5f); }

App apps[] = {
  {"My Library", "Your remotes and files from the SD card", 0xFFC145,
   "Opens the Flipper folders on your SD card: remotes for TVs and fans, Sub-GHz signals, saved cards, and WiFi and Bluetooth files.",
   "Pick a folder, then a file. In a remote, turn to a button and press to send it. In a universal remote, press and Orbit tries every brand: press again when your device reacts.",
   "Open Infrared, Flipper catalog, tv. Point at your TV and press Power. Files on the card are never changed.", iLib, appLibrary},
  {"Phone Link", "Use your phone's GPS and sensors", 0x4ADE80,
   "Connects an iPhone or Android phone over Bluetooth and gives Orbit what this board does not have: GPS, compass, motion sensors, air pressure and the time.",
   "Install Orbit Link on your phone, open it and tap Connect. The link keeps running while you use other programs, and your phone can stay in your pocket.",
   "Connect once, then open Speedometer. It uses the phone by itself.", iPhone, appPhone},
  {"Radio Waves", "See the invisible signals around you", 0xFF8A4C,
   "Draws the Sub-GHz radio signals near you. Car keys, doorbells, weather stations and garage doors all talk on these frequencies.",
   "Turn the dial to pick a band. Tall bars are strong signals and the yellow dots remember the highest. Press to listen to the strongest one.",
   "Choose 433 remotes, then press a car key or a wireless doorbell and watch the bar jump.", iWaves, appSpectrum},
  {"Live Listen", "Hear radio signals as they happen", 0x36D6C3,
   "Turns Sub-GHz radio signals into sound, live. Remotes buzz and sensors chirp. FM mode can pick up walkie-talkies, but voices sound rough because this chip is made for data, not speech.",
   "Press to move between Tune, Preset, Mode, Squelch and Volume. Turn to change the lit one. Squelch mutes the hiss: the sound opens when the bar passes the yellow mark.",
   "Stay on 433.92 and press a wireless doorbell. Listening rules differ by country, so check yours.", iListen, appListen},
  {"Signal Recorder", "Record and replay your own remotes", 0xFF6B7F,
   "Records the signal of a simple remote and sends it again. Recordings go to the SD card as .sub files that other radio tools can open.",
   "Pick the frequency (often written on the back of the remote), press, then press your remote. Choose Send or Save.",
   "Try a wireless plug or doorbell you own. Modern car keys change their code every time, so a replay will not work on them.", iRec, appRecorder},
  {"2.4 GHz Radar", "How busy is the air around you?", 0xB18CFF,
   "Shows how crowded the 2.4 GHz band is. WiFi, Bluetooth, wireless mice and microwaves all share it.",
   "Tall bars mean busy. Turn to move the white marker and read one frequency. It needs the nRF24 module of the Plus.",
   "Start a microwave oven nearby and watch the band fill up.", i24, app24},
  {"WiFi Scout", "Find networks and how safe they are", 0x3DA9FC,
   "Lists the WiFi networks around you with their strength and how well they are protected.",
   "Turn to choose a network and press for details in plain words. Press again to hunt it down with a warmer or colder meter.",
   "Check your own home network. If it says Open, WEP or WPA, change it in your router.", iWifi, appWifi},
  {"WiFi Channels", "Find the clearest channel at home", 0x38BDF8,
   "Draws every nearby network as a hill on the channel it uses. Overlapping hills slow each other down.",
   "Turn to inspect a channel. The green number is the clearest choice for your router.",
   "Slow WiFi? Set your router's 2.4 GHz channel to the green number.", iAir, appAir},
  {"Bluetooth Radar", "Spot gadgets and find lost ones", 0x5B8CFF,
   "Shows Bluetooth gadgets around you, such as earbuds, watches, trackers and TVs. Closer ones sit nearer the middle. The direction is only for looks.",
   "Turn to choose a device and press to find it. The beeps speed up when you get closer.",
   "Hide your earbuds with the case open and track them down.", iBle, appBle},
  {"Media Remote", "Control music on your phone", 0xF472B6,
   "Turns the T-Embed into a Bluetooth volume knob for a phone, tablet or computer.",
   "Pair with \"Orbit\" in your Bluetooth settings. Turn for volume and press to play or pause. Press twice quickly to switch to tracks or brightness.",
   "Start a song and use the dial from across the room.", iMedia, appRemote},
  {"Speedometer", "How fast are you moving?", 0x36E0B0,
   "A big live speedometer that uses GPS satellites. It also keeps your top speed, trip distance and heading.",
   "Uses your phone through Phone Link, or a GPS module on the side port (TX to pin 44, RX to 43). Turn for km/h or mph, press to reset the top speed.",
   "Take it on a bike ride. If you are driving, let a passenger hold it.", iSpeed, appSpeed},
  {"GPS Explorer", "Satellites, position and trip", 0x5EC8A0,
   "Shows the satellites above you, where you are on Earth, and statistics for your trip.",
   "Uses your phone through Phone Link, or a GPS module. Turn to move between the sky map, position and trip pages.",
   "Leave it by a window and count how many satellites it finds.", iGps, appGps},
  {"Motion Lab", "Move your phone, watch it here", 0x7DD3FC,
   "Shows your phone's motion sensors live: a 3D phone that copies yours, a spirit level, a g-force meter and a compass.",
   "Connect with Phone Link first. Turn to change the page. On the 3D page, press to make the phone face forward.",
   "Take the g-force meter on a swing or in a lift.", iMotion, appMotion},
  {"NFC Reader", "What is inside that card?", 0x34C98E,
   "Reads NFC cards and tags, tells you what kind they are and shows links or text stored on them. You can clone a card's ID and save it to replay later in NFC Emulate.",
   "Hold a card flat against the back until it beeps. Then press to Save it (name it letter by letter) or scan another. Only the public ID is cloned, never a card's protected contents.",
   "Scan a transit card, save it, then present its ID from NFC Emulate.", iNfc, appNfc},
  {"Infrared Remote", "Teach it your TV remote", 0xFF5C7A,
   "Learns buttons from any infrared remote and plays them back: TVs, lamps, fans and air conditioners.",
   "Press an empty button, point your remote at the device and press the key you want. After that, press to send it. Buttons are saved on the SD card.",
   "Teach it the power and volume keys of your TV.", iIr, appIr},
  {"Sound Lab", "See sound and tune instruments", 0xE879F9,
   "Uses the microphone to draw live sound. Includes a tuner that names the note you play. Nothing is recorded.",
   "Turn to switch between bars, tuner and wave.",
   "Whistle one steady note in the tuner and try to keep it green.", iSound, appSound},
  {"Light Show", "Play with the light ring", 0xFFB13D,
   "Colour effects for the light ring around the dial: rainbow, campfire, ocean, a reading lamp and more.",
   "Turn to change the effect. Hold the dial to switch the lights off or on, here or on any screen. In Colour picker, press and turn to choose your own.",
   "Put it on your desk as a campfire.", iLight, appLight},
  {"Plush", "Orbit's seal, and your little pet", 0x8FD4FF,
   "Meet Plush, Orbit's mascot seal. He is also a tiny pet: keep him fed, happy and rested. His needs drop slowly over real time, even while the device is off, so look in now and then.",
   "Turn to choose Feed, Play, Nap or Pet, and press to do it. The bars on the right show how he feels. He remembers his mood between uses.",
   "Feed him, then give him a pet and watch the hearts.", iPlush, appPlush},
  {"Tracker Finder", "Spot hidden AirTags and tags", 0x8B5CF6,
   "Looks for the Bluetooth beacons that lost-item trackers send out (Apple Find My, Samsung SmartTag, Tile, Google) and lists the ones near you, so you can check whether an unknown tracker is travelling with you.",
   "Turn to choose a tracker and press to hunt it with a warmer/colder meter. A tracker seen for several minutes is flagged. This is a detector only: a single antenna cannot point a direction.",
   "If one says \"following?\", move to another room and see if it stays with you.", iTrack, appTrackers},
  {"Frequencies", "Save and name your radio channels", 0xFFB13D,
   "Your own list of radio frequencies, kept between reboots. Save the ones you use, give each a name, and pick one as the active channel. Orbit Network's push-to-talk sends on whichever one you choose here.",
   "Turn to a saved frequency and press for Use/Listen, Rename or Delete. Use tunes the radio and shows the signal. Pick \"Add a frequency\" to set a new one: turn to tune, press to save, then name it letter by letter.",
   "Add 433.92 and name it \"Garage\", then choose it before opening Orbit Network.", iFreq, appFreqs},
  {"Orbit Network", "Push-to-talk to other Orbits", 0x36D6C3,
   "An experimental push-to-talk between Orbits over the Sub-GHz radio, with no WiFi or internet. It sends on the frequency you picked in Frequencies, so set both Orbits to the same channel. Short range and slow. Transmitting on these bands has local rules, so check yours.",
   "Turn to the frequency row at the top and press to step through your saved channels. Turn to a message and press to send it. Messages from other Orbits appear in the list with their sender number.",
   "Save a channel in Frequencies, set two Orbits to it, and send \"Ping\" from one.", iNet, appOrbitNet},
  {"NFC Emulate", "Pretend to be a simple tag", 0x7C5CFF,
   "Experimental. Makes the NFC chip act like a tag so a phone or reader detects a card. Present a random UID, or a card you cloned and saved in NFC Reader. It is limited: the tag is seen, but it does not serve any stored data.",
   "Turn to choose the source: a random UID or one of your saved cloned cards. Press to re-arm, or for a new random UID. Hold a phone or reader against the back to see it react.",
   "Clone a card in NFC Reader, then come here and turn to it.", iEmu, appNfcEmu},
  {"Web Control", "A control panel in your browser", 0x36C6FF,
   "Turns the T-Embed into its own WiFi hotspot with a small website: check the battery and memory, change the light ring and screen saver, and play HTML games served straight off the SD card. Copy a games pack into a folder called /games on the card first.",
   "Join the Orbit-Setup WiFi on your phone (password orbit1234), then open the web address it shows. The top button stops the hotspot.",
   "Drop a pile of HTML games into /games and open the arcade on your phone.", iWeb, appWeb},
  {"Device Check", "Is everything working?", 0x4ADE80,
   "Tests each part of the T-Embed and tells you what is connected.",
   "It starts by itself. Green is working, grey is an optional part that is not plugged in, red is a problem.",
   "Run it after you plug in a module or an SD card.", iCheck, appCheck},
  {"Settings", "Brightness, sound, back to Launcher", 0xAAB6D3,
   "Change brightness, volume, the light ring and speed units. You can also go back to the Launcher or put the device to sleep.",
   "Turn to choose a line and press to change it.",
   "Lower the brightness to make the battery last longer.", iSet, appSettings},
};
const int appCount = sizeof(apps) / sizeof(apps[0]);

void setup() {
  hw::begin();
  for (int i = 0; i < appCount; i++) apps[i].icon(apps[i].mesh);
  ui::splash();
  phone::restore();
  if (!hw::cfg.onboarded) ui::tutorial();
}
void loop() { ui::home(); }
