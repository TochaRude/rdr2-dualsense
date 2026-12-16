DualSense for RDR2  v2.2.4  -  Community Edition (by OldKrab, continued by TochaRude)
=================================================================================

Full PlayStation DualSense support for Red Dead Redemption 2 on PC (Steam, Rockstar Games Launcher,
and Epic Games) — over USB or Bluetooth: adaptive triggers for all 94 weapons, 258 HD voice-coil
haptic recipes, reactive lightbar & player LEDs, USB speaker audio, touchpad gestures, gyro aim,
native PlayStation icons, and a 69-option in-game menu in 9 languages.


REQUIREMENTS
------------
- Red Dead Redemption 2 (PC, Story Mode — move mod files out before playing Red Dead Online)
- A Sony DualSense or DualSense Edge controller (USB cable or Bluetooth; over Bluetooth everything
  works except the built-in speaker and microphone). Plug in before or after starting — both work.
- ScriptHookRDR2 V2 + Mod Loader (https://www.nexusmods.com/reddeadredemption2/mods/1472)
- Lenny's Mod Loader (LML) (https://www.rdr2mods.com/downloads/rdr2/tools/76-lennys-mod-loader-rdr/)
  for the in-game settings menu and PlayStation button icons (without LML, everything else still
  works via DualSenseRDR2.ini).
- Close DS4Windows / DSX (and make sure HidHide is not hiding your controller from RDR2.exe) and
  Disable Steam Input for RDR2.
- Remove other DualSense mods (e.g. DualSenseHaptics.asi, NodixDualSense.asi) and other PlayStation
  button icon mods that replace startup_data.rpf.
- Optional, for voice commands only: Windows offline English (US) speech recognition
  (Settings -> Time & language -> Speech). The horse whistle works without it.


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
   - Close DS4Windows / DSX and check HidHide so it does not hide your controller from RDR2.exe.
   - Disable Steam Input (Steam > RDR2 > Properties > Controller > Disable Steam Input).
   - Remove any other DualSense or startup_data.rpf PlayStation icon mods.

Handy Shortcuts:
- Press F9 (or hold the PS button for 1 second) to reload DualSenseRDR2.ini live in-game.
- Press F10 to inspect or teach the ground material under your feet.

UNINSTALL:
Delete DualSenseRDR2.asi, the DualSenseRDR2\ folder, DualSenseRDR2.ini, DualSenseRDR2.log,
lml\DualSenseRDR2\, and lml\replace\update_4\x64\data\ui\startup_data.rpf.

RED DEAD ONLINE:
This mod is for Story Mode only. Move DualSenseRDR2.asi, ScriptHookRDR2.dll, the Mod Loader
(dinput8.dll), and LML out of the RDR2 folder before playing Online, and move them back for Story Mode.
The mod never modifies your original game files.


TROUBLESHOOTING
---------------
- No DualSense menu & still Xbox icons:
  Check if DualSenseRDR2.log and vfs.log appear next to RDR2.exe after launching.
  * If neither file exists: your Mod Loader (dinput8.dll) is missing or files are inside a subfolder.
  * If DualSenseRDR2.log exists, check that LML's ModLoader files are next to RDR2.exe and enabled.
- Triggers work over USB, but NO HD haptics while walking or riding:
  DualSense USB haptics use channels 3 & 4 of the controller's Windows audio device.
  Press Win+R -> run "mmsys.cpl" -> Playback -> right-click "Speakers (DualSense Wireless Controller)"
  -> Properties -> Levels -> Unmute and set to 100% (no need to set it as default speaker), and disable
  Audio Enhancements and Spatial Sound on it.
- Controller not responding in-game:
  Disable Steam Input for RDR2, close DS4Windows/DSX, and verify HidHide is not hiding the controller.
- Menu settings reset or DualSenseRDR2.ini won't save:
  Make sure you do NOT have both dinput8.dll and version.dll in your folder. If RDR2 is installed in
  Program Files, try running RDR2 as Administrator (DualSenseRDR2.ini is created after first launch).
- Need help? Set Debug=1 in DualSenseRDR2.ini, test in-game, and attach DualSenseRDR2.log.


WHAT YOU FEEL
-------------
Triggers      Unique take-up, wall, break, and recoil across all 93 weapons. Single-action revolvers,
              levers, bolts, and pumps cycle with full R2 travel; dirty guns feel gritty and can slip;
              dry-fire clicks on empty chambers; Quick-Draw half-pull wall; optional L2 aim tension;
              global Trigger Strength (0-200%) in the menu.
Dead Eye      Every painted target ticks under your finger; each shot in the volley kicks as it fires.
Bow & Lasso   Bow draw gets progressively heavier with wood creaks and arm strain; Lasso stiffens both
              L2 and R2 with rope jerks and struggle.
Fishing       R2 loads the cast and tugs on bites; L2 carries real line tension and strains near snap.
Melee         Punches, blocks, fistfight grapple struggles, hogtying, and knockout blows (Circle stays
              completely loose for melee).
On Foot/Horse Footsteps & hoofbeats across 9 ground classes + 13 sub-textures (ice, cobblestone, deep mud, hard clay, dry
              leaves, pine needles, dry grass, fine/mixed gravel, dirt tracks, dirt/grass, hollow &
              solid wood), velocity-scaled landings, climbing vs. vaulting, wading, swimming, boat
              boarding/oars/waves, wagon mounting/braking/ruts, train boarding/rumble/rail clacks,
              wild horse taming/buck-off, hitching/unhitching, reviving horses, and spooked horse tugs.
Around You    Gunshots shaped from live game audio (compatible with sound mods), directional hits &
              environmental damage (fire, drowning, poison, burning alive), consecutive explosions,
              weather (rain, hail, storm gusts, thunder), freezing shivers, exhaustion (core + stamina
              reserve), honor cues, opening/closing chests & drawers, studying & tracking animals,
              gun cleaning, skinning, herb plucking, camp chores, cutscenes, and table games.
Lightbar/LEDs Reactive Lightbar (muzzle, flames, Dead Eye, Eagle Eye, fuses, lanterns, wanted, low HP,
              honor, low battery), custom idle colours (presets & #RRGGBB), anti-pink Time-of-Day,
              5 Player LEDs (Ammo/Health/Wanted sweep) with dimming, MuteLed=auto|on|off, and clean
              shutoff in menus and on exit.
Speaker       (off by default, USB only) Genuine RDR2 sounds for holstering, lasso, bow, reloads/clicks,
              weapon wheel, and Dead Eye — true 100% hardware mute when off.
Touchpad      6 customizable gestures (Click, 4-Way Swipes, Two-Finger Tap) including Calm/Pat Horse
              (L3), Eagle Eye (L3+R3), Map, Satchel, Journal, Cinematic Camera, Long Whistle, etc.


EXPERIMENTAL EXTRAS (OFF BY DEFAULT)
------------------------------------
- Dialogue Haptics: Feel every spoken line from the speaker's side (Settings > DualSense > Dialogue).
  Adjust TV / Headphone Delay if needed (Auto accounts for Bluetooth headphones).
- Gyro Aiming: Drift-free tilt-to-aim adjustments while aiming (or always) via [Gyro] Mode=aim|always.
- Microphone (USB): Whistle to call your horse, or say "chao" (greet) / "easy" (calm horse). Press the
  controller's Mute button anytime to pause/resume listening.


SETTINGS
--------
In-game: Pause > Settings > Controls > Controller > DualSense (63 options, auto-translated into
English, German, French, Spanish, Italian, Portuguese, Polish, and Russian).
All options also live in DualSenseRDR2.ini (generated on first start); press F9 or hold PS for 1s to
reload live.


CREDITS
-------
Original DualSense RDR2 architecture & mod by OldKrab (https://www.nexusmods.com/reddeadredemption2/mods/11444).
Continued as an independent Community Edition by TochaRude (https://github.com/TochaRude) with OldKrab's
blessing. Bluetooth haptics format by SAxense (https://apps.sdore.me/SAxense). Russian localization review
by Anothercoreas.
Mod page (Nexus Mods): https://www.nexusmods.com/reddeadredemption2/mods/11933
Source code (MIT): https://github.com/TochaRude/rdr2-dualsense


CHANGES
-------
2.2.4  - Added DualSense Edge remapping for the left/right back paddles and left/right Fn buttons
         via [Edge] in DualSenseRDR2.ini and the in-game DualSense Settings menu (supports all
         gamepad actions, macros, and KEY_... keyboard bindings; best used with the Edge's
         default profile).
       - Added selectable microphone input ([Mic] Device=DualSense | Default | <name>) for both
         voice commands and horse-whistle detection, plus a DualSense / Windows Default toggle
         in the in-game DualSense Settings menu (also works over Bluetooth with a PC/USB mic).
2.2.3  - Fixed bow aiming and draw cancellation: the bow now requires aiming (L2) to draw and fire,
         and releasing L2 (even slowly) while drawing cleanly lets down the bowstring without
         firing an arrow or playing the bow_release speaker sound, recoil kick, or arrow nock.
       - Added keyboard key bindings to all Touchpad options (Key: A-Z, 0-9, F1-F12 in the in-game
         DualSense Settings menu; extra keys, raw VK codes, and optional :HOLD / :<seconds> in
         DualSenseRDR2.ini) so keyboard-only mods can be triggered directly from the touchpad.
       - Stability & bugfix pass: moved text-injection startup out of DllMain to avoid loader-lock
         deadlocks, fixed Lightbar.MuteLed=on, cleanly stops/restarts the GameAudio loopback thread
         when disabled or switching devices, hardened thread safety for audio banks/config reloads/
         key injection, fixed locale-dependent SoundDelayMs parsing, and restricted F9/F10 hotkeys
         to the active game window.
       - Replaced the controller speaker on/off toggle ([Speaker] Mechanics) with a 3-way mode:
         0 = Off (default), 1 = Ambient & UI only (subtle weather/skinning and menu clicks without
         louder/longer action sounds), and 2 = All (also enables holster draw/holster, bow,
         lasso/rope, blade impact, and reload sounds). Haptics are unaffected.
       - Made the DualSense Mute button (below the PS button) programmable via [Touchpad] MuteButton
         and the in-game DualSense Settings menu (default MUTE = toggle mod microphone listening;
         supports OFF, all gamepad actions, and keyboard key bindings).
       - Included a default DualSenseRDR2.ini directly in the release archive for editing before
         first launch, and expanded the [Speaker] section comments.
2.2.2  - Fixed manual-cocking desync where guns with an already-cocked hammer could stay stuck in
         cocking mode (auto-resyncs on shot / ready-state recovery and resets trigger timing cleanly).
       - Fixed Binoculars zoom haptic clicks using live rendered camera FOV tracking and added
         Improved Binoculars (WEAPON_KIT_BINOCULARS_IMPROVED) support.
       - Enabled the mechanical Camera R2 shutter trigger detent without requiring L2 and removed
         the unreliable camera shutter haptic click.
2.2.1  - Fixed ERROR:FFFFFFFF crash when opening Settings > Controls > Controller > DualSense
         (restored clean startup_data.rpf and added null-handle guard in settings_ui.cpp).
       - Added Traditional Chinese (zh-tw) in-game menu translation and opened custom language
         support in translations.json (Language=zh-tw / custom code in DualSenseRDR2.ini).
2.2.0  - Added new world & tool haptics: taking cover, combat dive rolls, handheld camera shutter
         trigger resistance + click, binoculars zoom notches, short/long manual whistles, leading a
         horse on foot, horse braking/skidding, rear-landing thuds, horse bumps/injuries, steamboat
         engine hum, wagon crashes, horse-to-wagon/train jump-boarding, train acceleration & braking,
         ladder rungs, slope sliding, door kicks, body looting, and predator maulings.
       - Upgraded fishing (non-linear weight curve, lure twitch, release splash), lasso tension snap,
         progressive low-health heartbeat (< 40% core), real directional wind gusts, carry-weight
         differentiation (body > carcass > supply), shallow wading preserving ground texture, and
         ice + cobblestone surface sub-textures (259 haptic recipes total).
2.1.0  - Fixed DualSense USB haptics locking into HID rumble mode after menus/window switches, and added
         Windows audio mute/low-volume warnings + haptics strength logging in DualSenseRDR2.log.
       - Added 11 new interactions: wild horse taming & buck-off, hitching/unhitching, reviving horses,
         fistfight grappling, hogtying, catching fire, boarding/leaving boats & trains, opening/closing
         containers (chests/drawers), and studying/tracking animals.
       - Improved player & horse exhaustion (using stamina reserve + core), velocity-scaled landings,
         separate climbing vs. vaulting, weapon-aware close damage vs. melee, distinct environmental
         damage (fire/drowning/poison/neutral), consecutive explosions via coordinates, verified herb
         gathering, and 11 distinct terrain sub-textures (231 haptic recipes total).
2.0.1  - Clean LED shutoff in menus & on exit (lightbar, player LEDs, mute LED) without a watchdog.
       - Custom Idle Lightbar Colour presets + #RRGGBB, anti-pink Time-of-Day, Player LED brightness
         scaling, MuteLed=auto|on|off, and expanded Touchpad gestures (Calm/Pat Horse L3, Eagle Eye,
         Map, Satchel, Journal, Cinematic Camera, Long Whistle) with click-swipe protection.
2.0.0  - Community Edition standalone release: 63-row 8-language settings UI, 93-weapon coverage,
         Bow/Lasso/Fishing/Melee/Quick-Draw triggers, full-travel lever/bolt/pump cycling, lit fuses,
         Eagle Eye, progressive gun cleaning, boat rowing, spooked horses, wagon braking, ScriptHookRDR2
         V2 save/load stability, and clean controller reset on exit.
