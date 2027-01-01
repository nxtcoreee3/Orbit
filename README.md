# Orbit
T-Embed CC1101 Firmware for beginners

![The nine categories in Orbit's 3D menu](previews/image-1798665166857.jpg)

Orbit turns the LilyGO T-Embed CC1101 Plus into a friendly toolbox with 29 programs in nine categories, animated 3D icons and a plain-language card for each program that says what it does, how to use it and something to try first. A hidden tenth category, Beta Projects, holds eight experiments. Its mascot is Plush the seal.

It starts from [Launcher](https://github.com/bmorcelli/Launcher), next to your other firmware, and does not replace it.

> **Status: early.** Orbit runs on a T-Embed CC1101 Plus. The newest parts (My Library, Phone Link, Motion Lab, sleep), static mode, the phone apps, the live screen, the Web Flasher, most of what is new in 1.1 (writing in Orbit Network, the Tools and the phone controls), sending songs, the radio voices on your phone and all of Beta Projects have so far been tested with simulated hardware only. Please open an issue if something does not work.

## What is in it

| Category | Programs |
|---|---|
| Radio | Radio Waves (live spectrum), Live Listen (hear signals through the speaker), Signal Recorder, Frequencies, Orbit Network (talk, write and send songs to other Orbits) |
| NFC Cards | NFC Reader, NFC Emulate |
| WiFi | WiFi Scout, WiFi Channels, 2.4 GHz Radar, Web Control |
| Bluetooth | Bluetooth Radar (find lost gadgets), Tracker Finder, Media Remote |
| Remotes | Infrared Remote, My Library (opens Flipper files from your SD card) |
| Phone & GPS | Phone Link, Speedometer, GPS Explorer, Motion Lab |
| Play | Sound Lab with a tuner, Light Show |
| Tools | Stopwatch, Timer, Alarm, Counter, Weather |
| System | Settings, Device Check |
| Beta Projects (off at first) | Phone Camera, Screen Mirror, iPod Mode, Spotify Remote, Signal Compass, Motion Sense, House Map, Store Walkies |

![Every program](previews/programs.jpg)

![Some of the programs](previews/image-1798665202822.jpg)

## Talk, write and send songs to other Orbits

![Talking, listening, messages, the keyboard and some of the Tools](previews/new-in-1.1.jpg)

**Radio > Orbit Network** is a walkie-talkie between T-Embeds that run Orbit 1.1 or newer. It needs no WiFi and no internet. Every Orbit on the same frequency hears you.

- **Talk:** hold the dial and speak, and let go to listen. The longest message is one minute.
- **Write:** opens a keyboard for messages of up to 56 characters. With Orbit Link connected, you can type on your phone instead.
- **Song:** sends a piece of an MP3 or WAV file from the `music` folder on the SD card. Pick a song, turn the dial to choose where it starts, then hold the dial to send it, for up to a minute. Press the dial to listen to it yourself first. It arrives in telephone quality, and the other Orbits hear it just like a voice.
- **Frequency:** it is shown at the top. Turn to it and press for your next saved one, or add your own in **Frequencies**.

![Choosing where a song starts, sending it, and another Orbit hearing it](previews/send-a-song.png)

Nothing here is private, because anyone nearby with a suitable receiver can listen. Whether you may send, and whether speech and music are allowed, depends on your country and the frequency, so check your local rules. Orbit Network only sends on 315, 433, 868 and 915 MHz.

**Hear it in your AirPods:** set **System > Settings > Radio voices** to **phone**, and connect Orbit Link 1.4 or newer. The voices from Orbit Network and Store Walkies then play on your phone, so also in any headphones connected to it. While no phone is listening, Orbit uses its own speaker. It does not work on the website.

## Beta Projects

![Beta Projects: the camera, iPod Mode, Spotify Remote, Signal Compass, Motion Sense and the settings](previews/new-in-1.1.1.jpg)

These are experiments that may not work properly yet. Turn on **System > Settings > Developer Options** and the category appears in the menu. Settings also shows your Orbit version. Press it for a small surprise.

| Project | What it does | Needs |
|---|---|---|
| Phone Camera | Shows your phone's camera. Turn to zoom, press for a photo, hold to start or stop a video. Photos and videos are saved on your phone. | The Android or iPhone app |
| Screen Mirror | Shows another screen. Press to enlarge it, then turn to scroll. | The Android app, or the website in Chrome on a computer |
| iPod Mode | Plays your MP3 and WAV files on the T-Embed itself, through its speaker | An SD card |
| Spotify Remote | Shows what Spotify is playing and controls it | Spotify Premium and a key of your own, see below |
| Signal Compass | Guesses which direction a radio signal comes from while you turn around | Phone Link, for the compass |
| Motion Sense | Notices movement in the room by watching your router's WiFi. It is a toy, not an alarm system. | WiFi nearby |
| House Map | Draws a simple map of your rooms and guesses in which one somebody moves | Several WiFi routers nearby, and Phone Link for the map |
| Store Walkies | Finds ordinary walkie-talkies, lets you listen, and talks or sends songs to them | An analogue FM walkie-talkie on PMR446 or 444 MHz |

Screen Mirror is not Chromecast. Only devices certified by Google can receive that. An iPhone cannot share its screen with Orbit yet.

### Store Walkies

![Finding active channels, listening, sending a song, and hearing it on the phone](previews/store-walkies.png)

Listens to the analogue walkie-talkies you can buy in a shop, on 24 channels:

- **PMR channels 1 to 16:** 446.00625 to 446.19375 MHz, for use in most of Europe
- **PTS Channels 1 to 8:** 444.600, 444.650, 444.800, 444.825, 444.850, 444.875, 444.925 and 444.975 MHz, the licence-free channels in Sweden

1. Orbit goes through all channels again and again. A channel turns green when somebody talks on it, and stays marked for five minutes.
2. Turn to a channel and press to open it. You hear it when somebody talks.
3. Hold the dial to talk, or choose **Song** to send a piece of an MP3 or WAV file. Orbit waits while somebody else is talking.
4. Choose **Speaker** or **Phone** for the sound. **Phone** plays it in Orbit Link, so also in your AirPods.

**Switch off the privacy code** (also called CTCSS, DCS or sub-channel) on the walkie-talkie, or it stays silent when you talk. Digital walkie-talkies cannot be understood. Voices sound rough, because this radio chip was made for data and not for speech.

**Check your rules before you talk or send a song.** The T-Embed is not an approved walkie-talkie. PMR446 is only meant for approved handheld radios, and outside Europe these frequencies may belong to somebody else. The PTS Channels are for Sweden, where [the rules](https://pts.se/contentassets/b05c8a7d01a64783aafc6a19e1b78590/ptsfs-2025-1-foreskrifter-om-undantag-fran-tillstandsplikt-for-anvandning-av-vissa-radiosandare.pdf) let you send for at most a tenth of the time. Orbit keeps to six minutes an hour there, and to one minute at a time everywhere. Only talk to people who expect you, and remember that anyone nearby can listen.

### House Map

![Walking through the rooms, teaching a room, and a guess](previews/house-map.jpg)

1. **Walk and add rooms:** connect Orbit Link, hold your phone and the T-Embed together, and walk from room to room. Press in every room and pick its name. Without a phone, just press in every room and Orbit places them by itself.
2. **Teach a room:** put the T-Embed where it will stay. Keep still, go to the room when Orbit tells you, and walk around in it until the next tune. This takes about a minute per room.
3. **Watch for movement:** the room that fits best lights up, with a number for how sure Orbit is. Turn the dial to make it more or less sensitive.

It works by noticing how people change the WiFi signals of the routers around you, so it needs several of them. Neighbours' routers count too, and Orbit only listens to them. It cannot tell who moves or count people, it often misses somebody who sits still, and pets set it off. Teach the rooms again when you move the T-Embed or large furniture. It is a guess and not an alarm system. Only use it where everybody who lives there knows about it.

### Add music to iPod Mode

Open **iPod Mode > Add music** and choose a way:

- **Orbit Link app or website:** connect, tap **Choose songs** and pick MP3 or WAV files. They travel over Bluetooth, about a minute or two per song.
- **Browser over WiFi:** join the WiFi that Orbit shows and open the address on the screen. This is faster.

You can also copy songs into the folder `music` on the SD card yourself.

When a song has arrived, press the dial to play it on the T-Embed. Every song in the list plays there too.

**AirPods and other Bluetooth headphones cannot connect to the T-Embed**, because its chip lacks the kind of Bluetooth that they use for music. To use them, choose **Play on a phone instead**. Your phone then plays the songs from the T-Embed over its WiFi, with your headphones connected to the phone, and the dial still controls them.

### Connect Spotify

The music keeps playing on your phone, computer or speaker. The T-Embed is only the remote. Spotify wants every small project like this to be used with a key of your own, so you set it up once:

1. In Orbit Link or on the website, tap the gear in the corner.
2. Open [Spotify's developer page](https://developer.spotify.com/dashboard), sign in and create an app. Choose **Web API**, and enter the redirect address that Orbit Link shows you.
3. Copy the **Client ID** into Orbit Link and tap **Connect Spotify**. You sign in on Spotify's own page.

Your password never reaches Orbit, and the sign-in stays on your phone or in your browser. **Disconnect Spotify** deletes it.

<img src="previews/app-settings.png" width="260" alt="The settings in Orbit Link on iPhone, with Spotify Remote and the credits">

## Tools

The **Alarm** and the **Timer** ring in every program, even when the volume is off, and wake Orbit from sleep. Orbit forgets the time when it loses power. Phone Link and Weather set it again by themselves, or you can set it by hand in Alarm.

**Weather** uses your own WiFi and shows the forecast from [Open-Meteo](https://open-meteo.com). The request is not encrypted and contains only the town you typed, or your phone's position rounded to about 10 km. Orbit saves your WiFi password on the T-Embed, not encrypted, until you choose **Forget WiFi and town**.

## Static mode

If the menus feel slow, turn on **System > Settings > Static mode**. The 3D models hold still, slides and other effects are switched off, and the menu is only drawn again when something changes. Live readings, such as the radio spectrum, keep moving.

## Downloads

Everything is ready to install, so you do not need to build anything.

| Download | For |
|---|---|
| [`Orbit.bin`](Firmware/Orbit.bin) | The firmware for your T-Embed CC1101 Plus |
| [`OrbitLink.apk`](Website/OrbitLink.apk) | The phone app for Android 8 or newer |
| [`OrbitLink.ipa`](Website/OrbitLink.ipa) | The phone app for iPhone, iOS 17 or newer |
| [nxtcoreee3.github.io/Orbit](https://nxtcoreee3.github.io/Orbit/) | The website: connect from Chrome with nothing to install, install Orbit over USB, or get the apps |

## Install the firmware

**From your browser:** open the [Web Flasher](https://nxtcoreee3.github.io/Orbit/flash.html) in Chrome or Edge on a computer, connect the T-Embed with a USB cable and press **Connect**. It gets the latest release and shows what is on your T-Embed before it writes anything.

- **Orbit is already installed next to Launcher:** choose **Update Orbit**. Launcher and your other firmware stay as they are.
- **You only want Orbit:** choose **Install only Orbit**. This erases Launcher and everything else in the T-Embed's memory, but not the SD card.
- **You want to add Orbit to Launcher for the first time:** use the SD card, as below.

**From the SD card, with Launcher:**

1. Install [Launcher](https://github.com/bmorcelli/Launcher) on your T-Embed if you do not have it yet.
2. Copy [`Firmware/Orbit.bin`](Firmware/Orbit.bin) to your SD card, or upload it through Launcher's web page (WUI).
3. In Launcher, open **SD**, choose **Orbit.bin** and pick **Install**.

To update later, copy the new file over the old one and pick **Update Orbit** instead of Install.

## Live screen and phone controls

Orbit Link and the website can show the T-Embed's screen while you use it. Connect as described below and choose **Show live screen**. A small yellow eye at the top of the T-Embed's screen tells you that someone is watching.

The picture travels over Bluetooth, straight from your T-Embed. Only what changes is sent, so calm screens are the smoothest. To keep your screen to yourself, turn off **System > Settings > Live screen**.

In the Android and iPhone apps you can also use Orbit from your phone while the live screen is on. Drag around the ring to turn the dial, press the middle to press it, and use **Back** for the top button. Holding works too, for example to talk in Orbit Network. The T-Embed's own microphone picks up your voice, not the phone's. The website only shows the screen.

The ring around the dial in the apps glows in the same colours as the light ring on your T-Embed, at the same moment. This needs Orbit 1.1.4 and Orbit Link 1.5.

When Orbit opens its keyboard, the apps show a text field, so you can type there. This also works without the live screen.

<img src="previews/live-screen.png" width="260" alt="The live screen in Orbit Link on iPhone">

## Dynamic Island, Now Bar and lock screen

While Orbit Link 1.5 is connected, your phone shows Orbit's battery, the open program and a running timer without opening the app. Two buttons switch the light ring on or off and make Orbit beep and flash, so you can find it.

- **iPhone:** connect with the app open. Orbit then appears in the Dynamic Island, and on the lock screen of iPhones without one. Hold the Dynamic Island to see the buttons. iOS ends it after eight hours; open the app to start it again.
- **Samsung Galaxy:** the Now Bar needs One UI 8 or newer and one extra setting, see below. Without it you get a normal notification with the same buttons.
- **Other Android phones:** Android 16 can show it as a live notification. Older versions show a normal notification with the same buttons.

**To see Orbit in the Now Bar on a Galaxy:** Samsung only lets apps from its own list in, unless you allow all apps.

1. Open **Settings > About phone > Software information** and tap **Build number** seven times.
2. Open **Settings > Developer options** and turn on **Live notifications for all apps**.
3. Disconnect Orbit in the app and connect again.

If the gear in the app shows **Allow live notifications**, tap that too.

You can turn it off in the settings of the app.

<img src="previews/dynamic-island.png" width="720" alt="Orbit in the Dynamic Island and on the lock screen, and the light ring in the app">

## When something goes wrong

Orbit tells you what happened instead of just starting again.

| Screen | When | What you can do |
|---|---|---|
| **Error** | A part does not answer, such as the radio | Read what is wrong and go back |
| **Something went wrong** | A program crashed | Open it again or go to the menu |
| **System crashed** | The menu crashed, or Orbit crashed three times in a row | Go on, or use Safe start |
| **Failed to boot** | Orbit could not start twice in a row | Try again, or use Safe start |

**Safe start** leaves out Bluetooth and the start animation. **Details** shows what to write in a bug report. To see the screens without a real problem, turn on **Developer Options** and choose **System > Settings > Problem screens**.

![The four problem screens](previews/problem-screens.png)

## Buttons

| Do this | What happens |
|---|---|
| Turn the dial | Choose |
| Press the dial | Open or confirm |
| Hold the dial | Light ring off or on. In Orbit Network: talk, or send a song |
| Press the top button | Go back. On the categories: explain the programs inside |
| Hold the top button for about 2 seconds | Sleep |
| Press the top button and the dial together | Take a screenshot |

### Screenshots

Press the top button and the dial together, on any screen. Orbit saves the picture as a PNG in `orbit/screenshots` on the SD card and sends it to your phone at the same time. One of the two is enough, and Orbit tells you where it went.

- **Android:** the picture is in your gallery, in the album **Orbit**.
- **iPhone:** the picture is in Photos. The first time, open the app and allow it to add photos.

This needs Orbit 1.1.5 and Orbit Link 1.6, connected to Orbit. If your phone is not connected, Orbit keeps the last screenshot and sends it when you connect, until you switch Orbit off or let it sleep.

## Use your phone's GPS and sensors

The T-Embed has no GPS or motion sensor. The Orbit Link app sends your phone's position, compass, motion, height, steps and time over Bluetooth. Open **Phone Link** in Orbit, then tap **Connect** in the app.

| Version | How to install | Works in the background |
|---|---|---|
| Android | Open [`OrbitLink.apk`](Website/OrbitLink.apk) on your phone and tap Install | Yes |
| iPhone | Install [`OrbitLink.ipa`](Website/OrbitLink.ipa) with a sideloading tool, see below | Yes, unless you swipe the app away |
| Website | Open [nxtcoreee3.github.io/Orbit](https://nxtcoreee3.github.io/Orbit/) in Chrome on Android or a computer | No, keep the page open |

**On iPhone:** the app is not in the App Store, so a sideloading tool signs it with your own Apple Account.

1. On a computer, download `OrbitLink.ipa` and install [Sideloadly](https://sideloadly.io) or [AltStore](https://altstore.io).
2. Connect your iPhone, choose the IPA in the tool and sign in with your Apple Account.
3. If the tool asks about app extensions, keep them. The Dynamic Island needs the one inside.
4. If your iPhone asks, turn on **Developer Mode** under Settings, Privacy & Security, and trust your account under Settings, General, VPN & Device Management.

With a free Apple Account, refresh the app in the same tool every 7 days. The website cannot connect from an iPhone, because Safari does not support Bluetooth.

Your data goes straight to your own T-Embed. The apps and the website do not store it or send it anywhere else. Only Spotify Remote uses the internet, to talk to Spotify.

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

The messages between phone and T-Embed are defined in `Firmware/src/phonepkt.h`. Each app has its own `Packets` file that writes them. Buttons, typing, pictures, songs and Spotify from the phone are explained in `Firmware/src/phone.cpp`, and sent by an `Outbox` file in each app, and what Orbits send each other by radio in `Firmware/src/radiopkt.h`. The live screen is defined in `Firmware/src/screenpkt.h` and read by a `Screen` file in each app.

**For a new release:** the Web Flasher takes `Firmware/Orbit.bin` from the release's tag and checks it against the `Orbit.bin` attached to the release. So commit the new `Orbit.bin` first and attach that same file. `Website/firmware` holds the boot files for a full install and only changes together with `Firmware/partitions.csv`.

## Use it responsibly

Use the recorder, remotes and card reader only with things you own or may use. Rules for listening and sending differ by country. Orbit sends only on common licence-free frequencies, only shows saved rolling codes (modern car keys and garage doors) without sending them, and does not copy the data on cards. NFC Emulate only shows a reader a card's ID.

## Credits and licence

Made by [nxtcoreee3](https://github.com/nxtcoreee3) with Claude, Anthropic's AI.

The code is under the [MIT licence](LICENSE). The Claude logo and nxtcoreee3's profile picture in `Firmware/src/pics.h` are not covered by it and belong to their owners. Orbit is not an official product of Anthropic, LilyGO, Flipper Devices, Spotify, Apple or Google.

The weather data comes from [Open-Meteo.com](https://open-meteo.com) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Its free service is for non-commercial use.

Orbit is built with these libraries, each under its own licence: [esptool-js](https://github.com/espressif/esptool-js) (Apache 2.0, used by the Web Flasher), [LovyanGFX](https://github.com/lovyan03/LovyanGFX) (MIT and BSD), [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (Apache 2.0), [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266) (LGPL 2.1), [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus) (LGPL), [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) (LGPL 3), [Adafruit PN532](https://github.com/adafruit/Adafruit-PN532) (BSD), [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) (MIT), [minimp3](https://github.com/lieff/minimp3) (CC0), [RotaryEncoder](https://github.com/mathertel/RotaryEncoder) (BSD) and the [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) (LGPL 2.1).
