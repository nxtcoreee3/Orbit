#pragma once
void appSpectrum(); void appListen(); void appRecorder(); void app24();
void appWifi(); void appAir(); void appBle(); void appRemote();
void appSpeed(); void appGps();
void appNfc(); void appIr(); void appSound(); void appLight();
void appLibrary(); void appPhone(); void appMotion();
void appCheck(); void appSettings();
void appPlush();
void appTrackers(); void appOrbitNet(); void appNfcEmu(); void appWeb(); void appFreqs();
bool nrfPresent();
struct Mesh;
void buildTembed(Mesh& m);   // a little 3D T-Embed CC1101 Plus, used by Device Check
void buildPlush(Mesh& m);    // Plush the seal, used by his program and as an easter egg
// Using Orbit, and doing things on it, feeds Plush. Any program can thank him; his program spends it.
namespace plush { void reward(float pts); }
