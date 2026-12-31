#pragma once
void appSpectrum(); void appListen(); void appRecorder(); void app24();
void appWifi(); void appAir(); void appBle(); void appRemote();
void appSpeed(); void appGps();
void appNfc(); void appIr(); void appSound(); void appLight();
void appLibrary(); void appPhone(); void appMotion();
void appCheck(); void appSettings();
void appPlush();
void appTrackers(); void appOrbitNet(); void appNfcEmu(); void appWeb(); void appFreqs();
void appStopwatch(); void appTimer(); void appCounter(); void appWeather(); void appAlarm();
void appCamera(); void appMirror(); void appIpod(); void appSpotify(); void appCompass(); void appSense();  // Beta Projects
bool heldOnce();             // true once when the dial has been held for a moment; needs hw::ownDial
bool nrfPresent();
struct Mesh;
void buildTembed(Mesh& m);   // a little 3D T-Embed CC1101 Plus, used by Device Check
void buildPlush(Mesh& m);    // Plush the seal, used by his program and as an easter egg
void buildOrbit(Mesh& m);    // the planet logo
// Menu icons, in models.cpp
void iWaves(Mesh& m); void iListen(Mesh& m); void iRec(Mesh& m); void i24(Mesh& m); void iWifi(Mesh& m); void iAir(Mesh& m); void iBle(Mesh& m); void iMedia(Mesh& m); void iSpeed(Mesh& m); void iGps(Mesh& m); void iNfc(Mesh& m); void iIr(Mesh& m); void iSound(Mesh& m); void iLight(Mesh& m); void iCheck(Mesh& m); void iSet(Mesh& m);
void iLib(Mesh& m); void iPhone(Mesh& m); void iMotion(Mesh& m); void iPlush(Mesh& m); void iTrack(Mesh& m); void iNet(Mesh& m); void iEmu(Mesh& m); void iWeb(Mesh& m); void iFreq(Mesh& m); void gRadio(Mesh& m); void gCards(Mesh& m); void gPlace(Mesh& m);
void iStop(Mesh& m); void iTimer(Mesh& m); void iCount(Mesh& m); void iWeather(Mesh& m); void iAlarm(Mesh& m); void gTools(Mesh& m);
void iCam(Mesh& m); void iMirror(Mesh& m); void iPod(Mesh& m); void iSpot(Mesh& m); void iCompass(Mesh& m); void iSense(Mesh& m); void gBeta(Mesh& m);
void buildSky(Mesh& m, int kind, bool day);  // a weather::Kind
// Using Orbit, and doing things on it, feeds Plush. Any program can thank him; his program spends it.
namespace plush { void reward(float pts); }
