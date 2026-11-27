# Minder

<img src="images/minderlit.jpg" width="300" alt="Minder with one button lit">

A simple ESP8266-based device with two illuminated buttons (AM/PM) that light up at scheduled times to remind you to take your medication or feed your pet.

There is also a [one-button version](#one-button-version-max-minder) for a once-a-day reminder.

## Problem

"Did I take my pill this morning?" Or: "Did anyone feed Fido, or did three people feed Fido?"

Phone alarms don't work — you dismiss them and immediately forget. Worse, the reminder hits when you're in bed or on the couch, not in the kitchen where your pills actually are. You dismiss the notification, intending to take action — and the moment slips away.

Pill organizers help, but you still find yourself staring at the Tuesday slot wondering if today is Tuesday or if you already took it.

For pet feeding in multi-person households, it's even worse: "Did you feed the dog?" "I thought YOU fed the dog." Meanwhile the dog is acting starved regardless of the truth. And your phone doesn't know to remind you when you're standing by the dog bowl.

## Solution

**Right time, right place.**

A simple box with two glowing buttons that sits in your kitchen (or near where the pooch is fed):

- **AM button** lights up at your morning reminder time
- **PM button** lights up at your evening reminder time
- Press the button when you've done the thing — light goes off
- Forgot? The light is still on, staring at you

No app to open. No notification to dismiss. Just a physical, glanceable status that anyone in the household can see.

The device connects to WiFi to get the current time (NTP) and serves a simple web page for configuration — but day-to-day use requires zero interaction with your phone.

Plus, the arcade buttons turn out to just be [fun to push](https://photos.google.com/share/AF1QipPc-hSfeEJRx93Fy-7rA_gJpOViqE_9ImbXzjGENNQ3dm5tUlAYNB3qop5-tF4giQ?key=WmROTGNMbThxVjRoblR0VmdZVmVYLVJWWDVpY0xB).

## Build Photos

### Raw Parts
![Raw parts](images/rawparts.jpg)

### Making Holes
![Making holes](images/makingholes.jpg)

### Wire Up
![Wire up](images/wireup.jpg)

### Deployed
![Deployed](images/deployed.jpg)

## Features

- **AM button** lights up at configurable time (default 7:30 AM)
- **PM button** lights up at configurable time (default 8:00 PM)
- Press the button to acknowledge (turns off light)
- Light stays on until you press it (no more "did I take it?")
- Web interface to check status and configure times
- WiFiManager for easy WiFi setup
- Settings persist across reboots
- Automatic NTP time sync

## Hardware Required

| Part | Approx Cost | Notes |
|------|-------------|-------|
| Wemos D1 Mini (ESP8266) | $4-6 | Or any ESP8266 dev board |
| 2x 24mm LED Arcade Buttons | $5-8 | 5V illuminated, with microswitch |
| USB wall adapter | $2-4 | Any 5V USB power supply |
| Project enclosure | $5-10 | Plastic project box |
| Misc wire, solder | $0 | You probably have this |
| **Total** | **~$15-25** | |

## Wiring

```
Wemos D1 Mini:
  5V     ← USB power
  GND    ← USB ground
  D2     ← AM button switch (other side to GND)
  D1     ← PM button switch (other side to GND)
  D5     → AM button LED+ (LED- to GND)
  D6     → PM button LED+ (LED- to GND)
```

## Wiring Diagram

![Wiring Diagram](images/wiring-diagram.svg)

## Software Setup

### 1. Install Arduino IDE

Download from https://www.arduino.cc/en/software

These steps are for Arduino IDE 2.x.

### 2. Add ESP8266 Board Support

- Open the settings window:
  - **macOS:** Arduino IDE → Settings… (or ⌘,)
  - **Windows / Linux:** File → Preferences (or Ctrl+,)
- Add to "Additional boards manager URLs": `http://arduino.esp8266.com/stable/package_esp8266com_index.json`
- Click OK
- Open the Boards Manager (second icon in the left sidebar, or Tools → Board → Boards Manager)
- Search "esp8266" and install "esp8266 by ESP8266 Community"

### 3. Install Required Libraries

- Open the Library Manager (third icon in the left sidebar, or Sketch → Include Library → Manage Libraries)
- Search and install "WiFiManager" by tzapu

### 4. Upload the Code

- Open `minder/minder.ino`
- Plug the D1 Mini into your computer with a USB cable
- Select Tools → Board → esp8266 → "LOLIN(WEMOS) D1 R2 & mini"
- Select the serial port under Tools → Port
  - **macOS:** looks like `/dev/cu.usbserial-XXXX` or `/dev/cu.wchusbserialXXXX`
  - **Windows:** looks like `COM3`
  - **Linux:** looks like `/dev/ttyUSB0`
- Click Upload (the arrow button)

**No port listed?** Most often it is a charge-only USB cable — try one you know carries data. The D1 Mini uses a CH340 USB-serial chip; recent macOS, Windows and Linux recognise it without a driver, but older systems may need the CH340 driver installed.

## First Time Setup

1. Power on the device
2. Both LEDs will light up while it tries to connect
3. If no WiFi configured, it creates a network called "Minder-Setup"
4. Connect your phone to "Minder-Setup"
5. A captive portal opens — select your home WiFi and enter password
6. Device reboots and connects to your network

## Configuration

Once connected, open **http://minder.local** in a browser (or use the device's IP address) to:
- See current status (time, AM/PM reminder state)
- Set AM reminder time
- Set PM reminder time  
- Set timezone offset

## Re-entering Setup Mode

If you need to change WiFi networks:
- Hold both buttons for 5 seconds, OR
- Hold both buttons while plugging in power

The device will restart in setup mode.

## Troubleshooting

**LEDs don't light up:**
- Check wiring polarity (+ to GPIO, - to GND)
- The LEDs work fine at 3.3V from GPIO pins

**WiFi won't connect:**
- ESP8266 only supports 2.4GHz WiFi (not 5GHz)
- Double-check SSID and password

**Time is wrong:**
- Adjust timezone in web interface
- Note: No automatic DST handling

**Can't find device IP:**
- Try **http://minder.local** (works on most devices)
- Check your router's connected devices list
- Or watch Serial Monitor during boot

## One-Button Version (Max Minder)

`max-minder/max-minder.ino` is a single-button variant for a once-a-day pill. Same board, same setup steps, one arcade button in any project box.

### Wiring

```
Wemos D1 Mini:
  D5     ← button switch (other side to GND)
  D2     → button LED+ (LED- to GND)
```

If yours is wired differently, change `BUTTON_PIN` and `LED_PIN` at the top of the sketch.

### What the light means

| Light | Meaning |
|-------|---------|
| Off | Cleared since the last reminder |
| Steady | Pill due |
| Flash-flash, pause | Missed: the next reminder time came and it still was not cleared |
| Slow even blink | Connecting to WiFi, or in WiFi setup mode |

- The first press while lit clears the reminder. Later presses just toggle the light, as a button/LED test, and switch it back off after a minute.
- An uncleared reminder stays lit overnight until it is pressed.
- The last clear time is saved to flash, so a power cut does not relight or lose it.
- Daylight saving is automatic. Pick the timezone by name on the web page.

### Setup differences

- Web page: **http://max-minder.local**
- WiFi setup: hold the button for 10 seconds, or hold it while plugging in. The setup network is still called "Minder-Setup".

## License

Do whatever you want with this. No warranty, no liability.
If it helps you remember your meds, that's great!
