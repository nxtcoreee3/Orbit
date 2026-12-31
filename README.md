# Orbit
T-Embed CC1101 Firmware for beginners

![The eight categories in Orbit's 3D menu](previews/image-1798665166857.jpg)

Orbit turns the LilyGO T-Embed CC1101 Plus into a friendly toolbox with 25 programs in eight categories, animated 3D icons and a plain-language card for each program that says what it does, how to use it and something to try first.

It starts from [Launcher](https://github.com/bmorcelli/Launcher), next to your other firmware, and does not replace it.

> **Status: early.** Orbit runs on a T-Embed CC1101 Plus. The newest parts (My Library, Phone Link, Motion Lab, sleep), the grouped menu, static mode and the phone apps have so far been tested with simulated hardware only. Please open an issue if something does not work.

## What is in it

| Category | Programs |
|---|---|
| Radio | Radio Waves (live spectrum), Live Listen (hear signals through the speaker), Signal Recorder, Frequencies, Orbit Network (push-to-talk to other Orbits) |
| NFC Cards | NFC Reader, NFC Emulate |
| WiFi | WiFi Scout, WiFi Channels, 2.4 GHz Radar, Web Control |
| Bluetooth | Bluetooth Radar (find lost gadgets), Tracker Finder, Media Remote |
| Remotes | Infrared Remote, My Library (opens Flipper files from your SD card) |
| Phone & GPS | Phone Link, Speedometer, GPS Explorer, Motion Lab |
| Play | Plush the seal, Sound Lab with a tuner, Light Show |
| System | Settings, Device Check |

![Every program](previews/programs.jpg)

![Some of the programs](previews/image-1798665202822.jpg)

## Static mode

If the menus feel slow, turn on **System > Settings > Static mode**. The 3D models hold still, slides and other effects are switched off, and the menu is only drawn again when something changes. Live readings, such as the radio spectrum, keep moving.

## Downloads

Everything is ready to install, so you do not need to build anything.

| Download | For |
|---|---|
| [`Orbit.bin`](Firmware/Orbit.bin) | The firmware for your T-Embed CC1101 Plus |
| [`OrbitLink.apk`](Website/OrbitLink.apk) | The phone app for Android 8 or newer |
| [`OrbitLink.ipa`](Website/OrbitLink.ipa) | The phone app for iPhone, iOS 17 or newer |
| [nxtcoreee3.github.io/Orbit](https://nxtcoreee3.github.io/Orbit/) | The website: connect from Chrome on Android with nothing to install, or get the apps |

## Install the firmware

1. Install [Launcher](https://github.com/bmorcelli/Launcher) on your T-Embed if you do not have it yet.
2. Copy [`Firmware/Orbit.bin`](Firmware/Orbit.bin) to your SD card, or upload it through Launcher's web page (WUI).
3. In Launcher, open **SD**, choose **Orbit.bin** and pick **Install**.

To update later, copy the new file over the old one and pick **Update Orbit** instead of Install.

## Buttons

| Do this | What happens |
|---|---|
| Turn the dial | Choose |
| Press the dial | Open or confirm |
| Hold the dial | Light ring off or on, on any screen |
| Press the top button | Go back. On the categories: explain the programs inside |
| Hold the top button for about 2 seconds | Sleep |

## Use your phone's GPS and sensors

The T-Embed has no GPS or motion sensor. The Orbit Link app sends your phone's position, compass, motion, height, steps and time over Bluetooth. Open **Phone Link** in Orbit, then tap **Connect** in the app.

| Version | How to install | Works in the background |
|---|---|---|
| Android | Open [`OrbitLink.apk`](Website/OrbitLink.apk) on your phone and tap Install | Yes |
| iPhone | Install [`OrbitLink.ipa`](Website/OrbitLink.ipa) with a sideloading tool, see below | Yes, unless you swipe the app away |
| Website | Open [nxtcoreee3.github.io/Orbit](https://nxtcoreee3.github.io/Orbit/) in Chrome on Android | No, keep the page open |

**On iPhone:** the app is not in the App Store, so a sideloading tool signs it with your own Apple Account.

1. On a computer, download `OrbitLink.ipa` and install [Sideloadly](https://sideloadly.io) or [AltStore](https://altstore.io).
2. Connect your iPhone, choose the IPA in the tool and sign in with your Apple Account.
3. If your iPhone asks, turn on **Developer Mode** under Settings, Privacy & Security, and trust your account under Settings, General, VPN & Device Management.

With a free Apple Account, refresh the app in the same tool every 7 days. The website cannot connect from an iPhone, because Safari does not support Bluetooth.

Your data goes straight to your own T-Embed. The apps and the website do not store it or send it anywhere else.

A GPS module also works: connect its TX to pin 44, RX to pin 43, 3.3V and GND. It shares those pins with the 2.4 GHz radio, so only one of them can be used at a time.

![Orbit Link on iPhone](previews/image-1798665620449.png)
![Orbit Link on Android](previews/android.png)

## Build it yourself (optional)

You only need this if you want to change the code.

**Firmware** needs [PlatformIO](https://platformio.org):

```bash
cd Firmware
pio run
```

The result is `.pio/build/orbit/firmware.bin`. Rename it to `Orbit.bin` and install it with Launcher. Do not use `pio run -t upload` if you want to keep Launcher, because that writes over it.

**Android app** needs the Android SDK that comes with Android Studio. The script is written for macOS:

```bash
cd Android-app
./build.sh
```

**iPhone app** needs Xcode. The project file is made from `project.yml` with [XcodeGen](https://github.com/yonaskolb/XcodeGen), which you only need if you add files.

**Website** has no build step. Bluetooth in the browser needs HTTPS or `localhost`. The live site is the `gh-pages` branch, a copy of the `Website` folder. To publish changes:

```bash
git push origin "$(git subtree split --prefix Website main)":refs/heads/gh-pages
```

| Folder | Contents |
|---|---|
| `Firmware` | The T-Embed firmware and the ready-made `Orbit.bin` |
| `Android-app`, `iOS-app` | Source code of the Orbit Link apps |
| `Website` | The website, with the ready-made `OrbitLink.apk` and `OrbitLink.ipa` |
| `previews` | Pictures of the screens |

The messages between phone and T-Embed are defined in `Firmware/src/phonepkt.h`. Each app has its own `Packets` file that writes them.

## Use it responsibly

Use the recorder, remotes and card reader only with things you own or may use. Rules for listening and sending differ by country. Orbit sends only on common remote-control frequencies, only shows saved rolling codes (modern car keys and garage doors) without sending them, and does not copy the data on cards. NFC Emulate only shows a reader a card's ID.

## Credits and licence

Made by [nxtcoreee3](https://github.com/nxtcoreee3) with Claude, Anthropic's AI.

The code is under the [MIT licence](LICENSE). The Claude logo and nxtcoreee3's profile picture in `Firmware/src/pics.h` are not covered by it and belong to their owners. Orbit is not an official product of Anthropic, LilyGO or Flipper Devices.

Orbit is built with these libraries, each under its own licence: [LovyanGFX](https://github.com/lovyan03/LovyanGFX) (MIT and BSD), [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (Apache 2.0), [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266) (LGPL 2.1), [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus) (LGPL), [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) (LGPL 3), [Adafruit PN532](https://github.com/adafruit/Adafruit-PN532) (BSD), [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) (MIT), [RotaryEncoder](https://github.com/mathertel/RotaryEncoder) (BSD) and the [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) (LGPL 2.1).
