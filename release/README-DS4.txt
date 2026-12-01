DualSense for RDR2  v2.2.0-ds4-exp.1  -  Experimental DualShock 4 Edition (by OldKrab & TochaRude)
====================================================================================================

EXPERIMENTAL RELEASE FOR SONY DUALSHOCK 4 (PS4) CONTROLLERS (USB, BLUETOOTH & WIRELESS ADAPTOR)
Note: DualShock 4 hardware does not include adaptive triggers or voice-coil HD actuators, so
trigger resistance and voice-coil audio haptics are automatically disabled / emulated via the
DualShock 4's dual rumble motors.


REQUIREMENTS
------------
- Red Dead Redemption 2 (PC, Steam / Rockstar / Epic, Story Mode)
- A Sony DualShock 4 controller (v1 CUH-ZCT1, v2 CUH-ZCT2, or Sony DS4 USB Wireless Adaptor)
  via USB cable or Bluetooth
- ScriptHookRDR2 V2 + Mod Loader (https://www.nexusmods.com/reddeadredemption2/mods/1472)
- Lenny's Mod Loader (LML) (https://www.rdr2mods.com/downloads/rdr2/tools/76-lennys-mod-loader-rdr/)
  for the in-game settings menu and PlayStation button icons (without LML, everything else still
  works via DualSenseRDR2.ini).
- Close DS4Windows / DSX / reWASD (and make sure HidHide is not hiding your DS4 from RDR2.exe) and
  Disable Steam Input for RDR2.
- Remove other DualSense / DS4 controller mods and other startup_data.rpf PlayStation icon mods.


QUICK INSTALL GUIDE (READ CAREFULLY)
------------------------------------
1. Install ScriptHookRDR2 V2 + Mod Loader:
   Put ScriptHookRDR2.dll and dinput8.dll next to RDR2.exe
   (ScriptHookRDR2 V2 does not include dinput8.dll on its own — you need to download the "Mod Loader"
   file on the same Nexus page).
   IMPORTANT: Never put BOTH dinput8.dll and version.dll in your RDR2 folder — use only ONE.

2. Install Lenny's Mod Loader (LML):
   Copy all files from LML's ModLoader folder (vfs.asi, lml.ini, ModManager.Core.dll,
   ModManager.Native.dll) next to RDR2.exe.
   (If you use LML's ModManager.UI.exe, make sure "DualSenseRDR2" is enabled.)

3. Extract this mod directly into your main RDR2 folder (next to RDR2.exe, NOT inside a subfolder):
       RDR2\
         DualSenseRDR2.asi
         DualSenseRDR2\   (DualSenseCore.dll, weapons.json, haptics.json, sound_labels.json,
                           speech_voices.txt, translations.json)
         lml\             (merges into lml\DualSenseRDR2 and lml\replace\...)
   Updating: copy the new files over the old ones — your DualSenseRDR2.ini is preserved.

4. Launcher & Remapper Setup:
   - Close DS4Windows / DSX / reWASD and check HidHide so it does not hide your DS4 from RDR2.exe.
   - Disable Steam Input (Steam > RDR2 > Properties > Controller > Disable Steam Input).
   - Remove any other DualSense / DS4 or startup_data.rpf PlayStation icon mods.

Handy Shortcuts:
- Press F9 (or hold the PS button for 1 second) to reload DualSenseRDR2.ini live in-game.
- Press F10 to inspect or teach the ground material under your feet.


WHAT WORKS ON DUALSHOCK 4
-------------------------
- Native Controller & XInput Hook: Plug in via USB or Bluetooth anytime (even mid-game). Raw analog L2/R2
  triggers pass cleanly through to RDR2 without interference.
- PlayStation Button Icons & 8-Language Menu: Full in-game settings page under
  Pause > Settings > Controls > Controller > DualSense (63 options, auto-translated).
- Enhanced Dual-Motor Rumble Emulation: Translates all 259 haptic recipes (footsteps by surface &
  13 sub-textures, horse hooves, gunshots, bow draw, lasso struggle, wild horse taming, grappling,
  hogtying, fire, containers, weather, explosions, directional hits, cutscenes, etc.) plus the game's
  own native rumble cleanly onto the DS4's left/right rumble motors.
- Full Reactive Lightbar: Muzzle flash, flames, hits, Dead Eye, Eagle Eye, lit fuses, carried lantern,
  wanted police lights, low health, honor glow, custom idle colors (Time of Day, Off, presets, or
  #RRGGBB), brightness scaling, and clean automatic shutoff in menus and on exit.
- Gyro Aim (Experimental): Uses the DualShock 4's factory-calibrated 6-axis IMU + stillness bias learning.
- Touchpad Click, 4-Way Swipes & Two-Finger Tap: All 6 gestures supported with Calm/Pat Horse (L3),
  Eagle Eye (L3+R3), Open Map, Open Satchel, Open Journal, Cinematic Camera, Long Whistle, and more.


HARDWARE LIMITATIONS (NOT AVAILABLE ON DUALSHOCK 4)
---------------------------------------------------
- No Adaptive Triggers (PS5 DualSense hardware only)
- No Voice-Coil HD Audio Haptics or Dialogue/Game-Audio HD playback
- No 5 Player LEDs below the touchpad (PS5 hardware only)
- No Mute Button / Orange Mute LED (PS5 hardware only)
- Controller Speaker & Whistle/Voice Microphone commands are disabled in this experimental DS4 build


TROUBLESHOOTING
---------------
- Getting vanilla rumble only / mod didn't detect DS4:
  Make sure DS4Windows / DSX is closed, HidHide is NOT hiding the DualShock 4 from RDR2.exe, and
  Steam Input is disabled. Check DualSenseRDR2.log for "controller: DualShock 4 ...".
- No DualSense menu & still Xbox icons:
  Check that dinput8.dll (your Mod Loader) and LML's ModLoader files are next to RDR2.exe.
- Settings won't save:
  Never have both dinput8.dll and version.dll installed. If RDR2 is in Program Files, try running
  RDR2 as Administrator.


RED DEAD ONLINE:
This mod is for Story Mode only. Move DualSenseRDR2.asi, ScriptHookRDR2.dll, the Mod Loader
(dinput8.dll), and LML out of the RDR2 folder before playing Online.

Source code (MIT): https://github.com/TochaRude/rdr2-dualsense
Original DualSense RDR2 mod by OldKrab; Community Edition & Experimental DS4 build by TochaRude.
