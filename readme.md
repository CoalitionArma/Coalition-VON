# Coalition TeamSpeak Plugin – Server Admin Quickstart Guide

Arma Reforger writes a `VONServerSettings.json` file that tells the Coalition TeamSpeak Plugin how to connect and synchronize with your TeamSpeak server. This file is the single source of truth for connection details and channel management.

## Example

{
  "Server Settings": {
    "VONChannelName": "Reforger In-game (CRF VON)",
    "VONChannelPassword": "password",
    "TeamspeakServerIP": "ts.coalitiongroup.net",
    "TeamspeakServerPassword": ""
  }
}

## Fields
- VONChannelName
Type: string
The name of the TeamSpeak channel used for in-game voice. The plugin will attempt to move players into this channel automatically when InGame = true.

- VONChannelPassword
Type: string (optional)
Password for the VON channel. If left empty (""), the plugin assumes the channel is not password-protected. If set, the plugin automatically applies this password when moving clients.

- TeamspeakServerIP
Type: string
The TeamSpeak server address or IP. Can be a hostname (ts.coalitiongroup.net) or an IP address (192.168.1.10). Used by the plugin to auto-connect when the game session starts.

- TeamspeakServerPassword
Type: string (optional)
The server password, if your TeamSpeak server requires one. Leave empty if your server does not use a global password.

## Behavior
- Game Start
Arma generates VONServerSettings.json.
The plugin detects the file and reads the server + channel info.

- TeamSpeak Auto-Connect
If the current TeamSpeak tab is not connected to the given IP, the plugin will auto-connect.
If a password is provided, it will be used.

- Channel Auto-Move
Once connected, the plugin moves the client into the VONChannelName channel.
If a channel password is set, it is applied automatically.

- In-Game Sync
While InGame = true, players remain in the VON channel.
When leaving the game, the plugin returns the player to their previous channel.

## Notes for Admins

- Always ensure the VONChannelName matches exactly with the TeamSpeak channel name.

- Channel passwords must be kept consistent between TeamSpeak and this file.

- If the TeamSpeak server changes IP or domain, update TeamspeakServerIP.

- This file is game-generated. Manual edits should only be made if troubleshooting or testing.

- Any changes to Server Settings only take effect after a server restart.

# CVON server settings (server config)

Server admins set CVON's gameplay settings in the Arma Reforger server config, the same way as ACE: in the `missionHeader` object under `game.gameProperties`. Next to ACE's `m_ACE_Settings`, add `m_CVON_Settings`:

```json
"missionHeader": {
    "m_CVON_Settings": {
        "m_eRadioGameAudio": 0,
        "m_bRadioVoicePickup": false,
        "m_bTerrainInterference": true,
        "m_fTerrainInterferenceStrength": 0.5,
        "m_eRadioDuplex": 0,
        "m_bSquelchTones": true,
        "m_bTransmissionCutOff": true,
        "m_bHandheldSpeakers": true,
        "m_bDroppedRadiosTransmit": true,
        "m_fAIHearing": 0.0
    }
}
```

| Field | Type, default | What it does |
|---|---|---|
| `m_eRadioGameAudio` | int, `0` | Mixing game audio into radio transmissions. `0`: each player's own setting (settings menu, **Coalition VON** tab). `1`: on for everyone. `2`: off for everyone. Players see the server's choice, greyed out, on that tab. |
| `m_bRadioVoicePickup` | bool, `false` | A transmitting radio's mic picks up other players talking near the sender: the net hears them in the background, quieter the further they are from the sender and the softer they talk. Nobody hears their own voice back. Needs plugin 3.2.0 or later on the listeners' side. |
| `m_bTerrainInterference` | bool, `true` | Hills and mountains between sender and receiver weaken radio signals. |
| `m_fTerrainInterferenceStrength` | float 0–1, `0.5` | How much terrain weakens them: `0` none, `0.5` normal, `1` strongest (double the normal loss, and smaller hills count). |
| `m_eRadioDuplex` | int, `0` | `0`: half duplex. One transmission at a time: a radio that's receiving someone won't transmit (the player hears an error tone and presses again once the channel is clear), and while a player transmits they don't hear anything else on that frequency. People standing next to them are still heard directly. `1`: full duplex. Players can transmit over each other and hear the frequency while they transmit. |
| `m_bSquelchTones` | bool, `true` | Listeners hear a squelch burst when a transmission opens and a squelch tail when it closes. |
| `m_bTransmissionCutOff` | bool, `true` | A radio operator killed or knocked out mid-transmission is cut off with a burst of static. |
| `m_bHandheldSpeakers` | bool, `true` | Players can put a handheld radio they carry on speaker ("Toggle Radio Speaker" keybind), so people around them hear its traffic. Manpack and vehicle speakers work either way. |
| `m_bDroppedRadiosTransmit` | bool, `true` | A radio dropped on the ground, while switched on, keeps playing its traffic out loud for anyone nearby. |
| `m_fAIHearing` | float 0–1, `0.0` | Enemy AI can hear players talking. `0`: off. `1`: any enemy AI within your voice range hears you almost as soon as you speak, walls or not. In between, AI close by are likelier to hear you than AI near the edge of your voice range, and walls make it less likely; both matter less the higher the value. AI that hear you turn toward you, and their group knows roughly where you are. It covers all talking, including radio calls, since those come out of your mouth too. Has no effect in PvP. |

- **One source at a time:** CVON reads the whole object from one place, as ACE does. A field left out of the server config takes the default above, not the mission's value. Without `m_CVON_Settings` in the server config, the mission's own settings apply (`m_MissionSettings` on the world's `CVON_VONGameModeComponent`), and the defaults apply without either.
- **Read once:** the server reads it from the first mission it loads, as ACE does. Later scenario changes keep using it, because their mission headers don't carry the server config's overrides. Restart the server after changing it.
- **Clients need nothing:** the server sends the settings in force to every player.

# For developers: how the game and the plugin talk

The game and the TeamSpeak plugin exchange small files in the client's profile folder (`Documents\My Games\ArmaReforger\profile`). The plugin wakes up whenever one of them changes.

| File | Written by | Purpose |
|---|---|---|
| `VONServerData.json` | both | In-game state, TeamSpeak client ID, VON channel and server |
| `VONData.json` / `VONData.bin` | game, ~20 times a second (immediately on push-to-talk) | Everyone the player can hear: stereo gains, muffling, radio frequency and quality, `IsTransmitting`. The plugin uses whichever was written last. |
| `RadioData.json` | game, when one of the player's radios changes | The player's radios: frequency, volume, ear, encryption key |
| `VONHeartbeat.json` | game, every second | Liveness. If it stops while in game (crash), the plugin closes the mic after 3 s and leaves the VON channel after 10 s. |
| `VONPluginInfo.json` | plugin, every 5 s; deleted on exit | What the plugin supports (`bin1`, `talking1`, `heartbeat1`, `comms1`, `gamemix1`, `immersion1`, `pickup1`). The game only writes `VONData.bin` while this lists `bin1`. It only adds `RadioMix` / `GameAudio` to `VONData.json` while it lists `gamemix1`, the radio immersion keys while it lists `immersion1`, and voice pickup entries while it lists `pickup1`. |
| `VONTalking.json` | plugin, while in game | TeamSpeak client IDs currently talking; the game refreshes players who aren't talking less often. |

`VONData.bin` is the same data as `VONData.json` packed into fixed records. Its layout is documented in `load_von_bin_into` (plugin.c) and written by `WriteVONDataBinary` (CVON_SCR_VONController.c); change both together and bump the format version.

Each entry in `VONData` has a `VONType`:

| VONType | Meaning | Plugin sound |
|---|---|---|
| 0 Direct | Proximity voice | Positioned by the game's left/right gains; muffle and behind-the-head filters |
| 1 Radio | Radio transmission | Radio chain if one of the player's radios matches, otherwise direct |
| 2 Intercom | Talker on the player's vehicle intercom (the listener's game decides this) | Clear, centred, telephone band |
| 3 Speaker | Radio traffic heard through a nearby radio's speaker (a vehicle's, a carried radio on speaker, a dropped radio) | Radio chain, then positioned at that radio like direct |

Plugins before 3.0 play types 2 and 3 as direct speech.

# Game audio on radio

While a player talks on a radio, the plugin mixes what their game is playing (gunfire, explosions, vehicles, everything the game outputs) into their outgoing voice, so the net hears the sender's surroundings. Players turn it on or off with "Mix Game Audio Into Radio" on the settings menu's **Coalition VON** tab (on by default; saved as `RadioGameAudio` in `CVON_Settings.json` in the player's profile folder, see `CVON_GameSettings`). Direct speech never carries it.

- **Game → plugin:** `VONData.bin` header flags bit 1 `RadioMix` (talking on a radio with the setting on) and bit 2 `GameAudio` (the setting is on). In `VONData.json` they are the top-level `RadioMix` / `GameAudio` keys, written only for plugins that list `gamemix1`; older plugins would read any other top-level key as a player.
- **Capture** (`cvon_gameaudio.c`): Windows per-process loopback of the Arma Reforger process (`ArmaReforgerSteam*.exe`, or Workbench when playing in it), so TeamSpeak and other programs are never recorded. Needs Windows 10 version 2004 or later. Elsewhere the capture fails, the plugin retries with a growing delay, and transmissions are plain voice. The capture runs while in game with the setting on, so it is ready when the player keys up.
- **Mixing** (`ts3plugin_onEditCapturedVoiceDataEvent` in plugin.c): TeamSpeak calls it after its own noise suppression and voice detection, and only frames TeamSpeak is about to send are touched, so a muted mic or voice activation still decide what goes out. The first 250 ms after keying are skipped, so the game's own key-up beep isn't sent. The game audio then fades in, goes through a peak limiter (`GAMEMIX_CEILING`) and drops up to 6 dB while the player speaks. Levels are the `GAMEMIX_*` defines.
- **Listeners need nothing new:** the mix happens on the sender's side, and the transmission goes through each listener's radio chain as usual. Players close enough to hear the sender directly also get the game audio in their direct audio (TeamSpeak sends one stream to everyone), a little after their own game plays the same sound.

# Radio immersion

Each feature has a server setting (see "CVON server settings"). When the server turns one off, the game stops sending its data, so the plugin plays nothing for it.

- **Terrain** (`ComputeTerrainFactor` in CVON_SCR_VONController.c): the listener's game samples the terrain height every 25 m along the path between the two radios, about 1.6 m above each. How far the terrain rises above that line sets how badly the path is blocked: nothing for the first 3 m (`TERRAIN_GRACE_DEPTH`, a hill that only grazes the line), fully at 40 m (`TERRAIN_FULL_BLOCK_DEPTH`). At full blockage the highest ridge costs 60 % of the signal, each further ridge 15 % and the share of the path in shadow up to 25 %. All three scale with the blockage, so a small hill between two radios costs little. The strength, twice `m_fTerrainInterferenceStrength` (so the default 0.5 is 1) times the link's radios (below), scales the loss and also the heights: at a strength of 0.5 a hill needs 6 m before it costs anything and 80 m for the full loss, at 2 (the setting at 1, handhelds) it needs 1.5 m and 20 m. So lowering it clears small hills first and softens big ones. The link's radios: each radio has `m_fInterference` on its `CVON_RadioComponent` (1 for handhelds, 0.25 on the long-range sets: the AN/PRC-117 and both R-168s), and a link uses the average of the sending radio's (sent with the transmission) and the receiving radio's (a speaker's radio for speaker traffic). Two PRC-117s get a quarter of the terrain loss, a PRC-117 talking to a handheld five eighths. It multiplies the distance-based `ConnectionQuality`, which the plugin already turns into static. The weak-signal sound (`radio_weak_signal` in plugin.c, `STATIC_*` defines) has three parts, all driven by that quality: a steady band-limited hiss whose level follows the quality alone, so it never pumps with the audio and stays well under the voice and game audio; random crackle, rare on a good signal and up to 40 pops a second on the weakest; and below quality 0.4, dropouts where the voice cuts out and the hiss fills the gap: more often and longer the weaker the signal, up to 6 a second of up to 200 ms at the edge of range, so words go missing. The static fades in over 120 ms at the start of each transmission. It uses height lookups, not traces, and each talker is recomputed once a second or when either end moves 25 m. A helicopter or a hilltop operator clears the hills on their own.
- **Half duplex** (`IsBlockedByOwnTransmission` in CVON_SCR_VONController.c): while the player transmits on a radio, their game blanks the frequency of incoming radio entries on that frequency. The plugin then finds no radio for them and plays them as direct speech at their direct gains, so only a sender close by is heard. Speaker entries aren't affected: the vehicle's radio is a different radio. Busy channel lockout (`IsChannelBusy`): when the player keys a radio, their game looks for a radio entry on the same frequency, time deviation and key that reaches them (signal above zero after distance and terrain). If there is one, the radio doesn't key and the player hears vanilla's radio error sound; holding the key doesn't key it later, they press again. Two players keying within the same moment can both get through, since neither game has the other's transmission yet. Nothing changes in the plugin.
- **Squelch** (`update_squelch_events`, `squelch_render` in plugin.c): the plugin watches for radio talkers that one of the player's radios receives starting and stopping. It plays a short squelch burst on open and a squelch tail on close, longer and louder for weak signals, panned to that radio's ear at its volume. They're added in TeamSpeak's mixed playback callback, so a tail can play after the talker's own audio has ended. Besides the server setting, each player can turn them off for themselves with "Radio Squelch Tones" on the **Coalition VON** settings tab (on by default; `SquelchTones` in `CVON_Settings.json`); their game then writes `SquelchTones` off. When the server has squelch off, the option shows "off", greyed out.
- **Cut-off**: a sender whose character stops being alive mid-transmission sends a cut-off (`BroadcastCutOffLocalVONToServer`) instead of the normal release. The server tells each receiver (`CutOffLocalVONBroadcast`), then ends the transmission as usual, so `RemoveLocalVONBroadcasts` and anything hooked on it still run. Each receiver keeps the entry 0.5 s marked as cut off, and its plugin silences the talker and plays a burst of crackling static instead of the squelch tail.

- **AI hearing** (`CVON_AIHearing`, server only): each player's game watches the plugin's talking list, which includes the player's own TeamSpeak client, and tells the server when they start and stop talking (`SetSpeakingForAI`), only while `m_fAIHearing` is above 0. Every 0.5 s the server checks enemy AI within each talker's voice range (the same range players hear, from their voice volume setting). With `s` = `m_fAIHearing`, the chance of being heard each check is `s × (1 − (1 − s) × (distance / range)²)`, times `0.35 + 0.65 × s` with something solid in between, so at 1 it's certain anywhere in range. An AI that hears the talker looks toward them (`SCR_AILookAction`, danger priority), and its group gets them as a heard, not seen, target (`SCR_AIGroupPerception.AddOrUpdateGunshot`, not endangering). The same AI can't hear the same player again for 15 s. Players on plugins without `talking1` aren't heard by AI.
- **Voice pickup** (`m_bRadioVoicePickup`, off by default): mixing other voices into the sender's mic would make everyone standing next to the sender hear themselves echo back, since TeamSpeak sends one stream to everyone. So the sender's stream stays clean and each receiver plays the nearby players' own voice streams through the same radio instead:
  - **Server** (`CVON_VONGameModeComponent.UpdateVoicePickup`): when a transmission starts and once a second while it lasts, it lists the living players within half their own voice range of the sender, with a gain of `0.35 × (1 − distance / reach)²` rounded to 0.05. It sends each receiver that list without the receiver themselves (`SCR_PlayerController.SetVoicePickup`), only when it changed.
  - **Receiver's game** (`SCR_PlayerController.ReconcileVoicePickups`, `SCR_VONController.WriteVoicePickups`): adds a pickup entry for each listed player it doesn't already hear another way (in person, on their own transmission, on the intercom), through the loudest sender if several pick them up. The entry copies the sender's entry as written: frequency, quality, key, and for a speaker its position. It goes silent with the sender's (half duplex, cut-off, heard in person) and is left out of the file while silent, so TeamSpeak keeps that player muted. A picked-up player who walks into earshot becomes a normal direct entry.
  - **Plugin** (`pickup1`): plays a pickup through the matching radio like its sender, scaled by the pickup gain, with no static or squelch of its own (the sender's transmission carries both). It is also held at no more than half the sender's recent level on that frequency (`PICKUP_MAX_RATIO`, `pickup_cap`), so the sender is always the loudest voice on the net whatever the bystanders' mic gain; picked-up voices fade out if the sender goes quiet for more than a second or so.

Format, all in fields older plugins ignore:
- **`VONData.bin`:** header flags bit 3 `SquelchTones`; entry flags bit 3 cut off (bits 1–2 reserved); entry word e4's top byte the voice pickup gain (×255, 0 = a normal entry).
- **`VONData.json`:** top-level `SquelchTones`; per entry `CutOff`, and `PickupGain` on voice pickup entries.

# Vehicle radios and intercom

`CVON_VehicleRadioComponent` gives a vehicle a radio, a speaker and an intercom. The mod adds it to the vanilla `TrackedVehicle_Base`, `Wheeled_APC_Base`, `Helicopter_Base`, `Wheeled_Car_Base` and `Wheeled_Truck_Base` prefabs, so vehicles inheriting from those have comms; add it to any other vehicle prefab (or remove it) in Workbench. Settings on the component:

- `m_bMilitaryOnly`: comms only when the vehicle's default faction is a military one (`SCR_Faction.IsMilitary`). On for the car and truck bases, which civilian vehicles share; a vehicle with a civilian or no default faction gets nothing.

- `m_bHasRadio`, `m_sRadioName`, `m_iRadioRange`, `m_eRadioMenu`: the radio. Only the crew can use it: driver/pilot and turret seats (gunner, door gunner), plus commanders, including vanilla's commander seats that are passenger seats linked to a commander's sight (LAV-25) or labelled as the commander's. While seated it is added after their own radios, on the next free radio key; it opens and tunes like any radio. It starts on the vehicle's prefab faction key and keeps it, playing that traffic, until a crew member fills it with the "Fill Vehicle Radio With Your Encryption" keybind (Left Ctrl + Home): it then takes their faction key and the channel list of their own radio (or their faction's channels if they carry none). A radio with no key at all (a vehicle without a faction) is filled automatically by the first crew member.
- `m_sStartFrequency`: the frequency the radio starts on, and goes back to after every key fill (e.g. an air net on helicopters). When empty, the first of these that is set wins: the faction's `m_sVehicleFrequency` (on its callsign info, next to `m_aGroupFrequencyOverrides`), the frequency config's `m_sVehicleFrequency`, the first long-range frequency on the radio's channel list, channel 1. A start frequency that isn't on the channel list is added to it.
- `m_bHasSpeaker`, `m_iSpeakerRange` (25 m): the radio can play out loud. Players near the vehicle hear its traffic unless they have the frequency themselves or are close enough to hear the sender. The speaker starts off; the crew turn it on and off with the "Toggle Radio Speaker" keybind (Left Ctrl + End).
- `m_bHasIntercom`, `m_bPassengersOnIntercom` (off): crew hear each other clearly whenever they talk, at any distance between seats. Passenger seats join too when enabled.
- `m_bHasInfantryPhone` (on for `TrackedVehicle_Base` and `Wheeled_APC_Base`): an infantry phone at the back of the vehicle. A player on foot standing within 2 m of the middle of the rear uses "Pick Up Infantry Phone" and is on the crew intercom: they and the crew hear each other clearly while they hold it ("Hang Up Infantry Phone" to put it back). One person at a time, one phone per person. The server hangs it up if they move more than 4 m from it, die, are knocked out, get in a vehicle, or the vehicle is destroyed. The phone's position comes from the vehicle's bounding box, so it fits any vehicle on those bases. Another vehicle prefab needs `m_bHasInfantryPhone` plus the `CVON_InfantryPhone` action context (centred, radius 6, like vanilla's Unflipper) and `CVON_InfantryPhoneAction` on its `ActionsManagerComponent`; see the two base prefab overrides.

# Manpack radios: handset and speaker

A manpack is a long-range CVON radio carried by someone wearing a radio backpack (any backpack with a radio component, e.g. the CRF's inert R-107M / AN/PRC-77 / PRC-351 backpacks). Set `m_bManpackNeedsRadioBackpack` off on `CVON_VONGameModeComponent` to make any carried long-range radio count.

- **Handset:** stand behind the radio operator and use "Grab Handset" (the "Back" interaction on characters). While you hold it, their radio is on your radio keys after your own radios: you hear its net and can transmit on it. Use "Return Handset" to give it back. Only one person holds it at a time; the server takes it back if you move more than 3 m from the operator (`CVON_Manpack.HANDSET_CORD_LENGTH`), die, or the radio stops being a manpack.
- **Speaker:** the operator turns the manpack's speaker on or off with the "Toggle Radio Speaker" keybind (Left Ctrl + End, when not in a vehicle crew seat). Its traffic then plays in 3D from the operator for anyone within `m_iSpeakerRange` (15 m by default) who doesn't have the frequency themselves. With handheld speakers on (below), the keybind switches the active radio's speaker, so make the manpack the active radio first.

# Handheld speakers and dropped radios

- **Handheld speakers** (server setting `m_bHandheldSpeakers`): "Toggle Radio Speaker" (Left Ctrl + End, when not in a vehicle crew seat) puts the player's active radio on speaker, handheld or manpack. Its traffic then plays in 3D from the player for anyone nearby who doesn't have the frequency themselves; the player keeps hearing it in their headset. A handheld's speaker fades out over `CVON_RadioComponent.HANDHELD_SPEAKER_RANGE` (8 m), or the radio's `m_iSpeakerRange` if that's smaller. With the setting off, the keybind only reaches manpacks, as before.
- **Dropped radios** (server setting `m_bDroppedRadiosTransmit`): a switched-on radio lying on the ground plays its traffic out loud from where it lies, up to 8 m, whether or not its speaker was on. Turn it off before dropping it to keep it quiet. Only radios someone has carried count (they have a key fill), so spares that were never handed out stay silent, and a radio inside a backpack, crate or vehicle doesn't play.
- **How:** every radio registers with the gamemode when it gets its key fill (`InitializeForFaction`). `BroadcastToSpeakers` checks each one's frequency, then `HasActiveSpeaker` (`IsDropped`: no parent entity and a key fill), and sends nearby players the usual speaker entry. Listeners need no new plugin.

# Station radios

A station is a radio set placed in the world, like a field radio on a desk at a command post. Players pick up its handset to talk on its net, and its speaker plays the net out loud for the people around it. The mod ships three, in `Prefabs/Props/Military/Radios/`:

| Prefab | Set | Radio menu |
|---|---|---|
| `CVON_RadioStation_ANPRC77.et` | AN/PRC-77 (Vietnam) | PRC-117 |
| `CVON_RadioStation_ANGRC160.et` | AN/GRC-160 (US, 1980s to modern) | PRC-117 |
| `CVON_RadioStation_R123M.et` | R-123M (Soviet, 1970s to modern) | R-168 |

Drag one into a world with CVON's gamemode and it works.

- **Key:** a set starts unkeyed and silent. The first military player to pick up its handset fills it with their key and channel list, as the crew fill a vehicle radio, and it keeps that key. The speaker switch doesn't key it. Whoever reaches an unkeyed set first keys it, so set `m_sFactionKeyOverride` on a side's own sets to key them from the start. Any faction that reaches a keyed set can use it.
- **Start frequency:** a keyed set starts on its own frequency, whatever channel the player keying it is on. That is `m_sStartFrequency` when it is set. When it is empty, it is the faction's radio frequency if there is no frequency config, otherwise the config's first long-range frequency, and channel 1 if neither gives one.
- **Re-keying** (`m_bAllowRekey`, off by default): with it on, a handset holder from a military faction that isn't on the set's key gets "Fill With Your Key". The set takes their key and channel list and goes back to its start frequency.
- **Handset:** "Pick Up Handset" within 2 m of the set. It works like a manpack's handset: the set goes on your radio keys after your own radios, and only the holder can talk on it or tune it. The holder also gets "Change Channel" on the set, which opens its radio menu. The server takes the handset back past 4 m from the set, or if you are knocked out, die or leave.
- **Speaker:** "Turn Speaker On" / "Turn Speaker Off" for anyone within 2.5 m of the set, or the holder's "Toggle Radio Speaker" keybind. An unkeyed set stays silent with the switch on. It plays from the set out to 15 m (`m_iSpeakerRange`), like a manpack's speaker. It starts off unless `m_bSpeakerOnByDefault` is set.
- **Settings:** a station is a long-range set (20 km, the PRC-117's terrain loss) and follows the server settings like any radio. `m_bHandheldSpeakers` and `m_bDroppedRadiosTransmit` don't affect it.

# Field telephones and phone lines

A field telephone (`CVON_TelephoneComponent`) is a party line: everyone holding a receiver on telephones that are connected to each other hears everyone else, clear and centred like a vehicle intercom, at any distance. Nobody else hears them, and a telephone with no connection is silent.

- **Telephone:** `FieldTelephone_01.et` in `Prefabs/Props/Military/Telephone` uses the `Field_Telephone_WW2` base and handset models in `assets/Telephone`. It is the telephone the buildable composition and the Game Master entry place. `Telephone_Khaki.et` (vanilla's khaki table telephone made to work) is still there but nothing places it. Vanilla's own khaki telephone prop is left alone, so the telephones inside buildings stay furniture.
- **Getting one:** a Game Master places "Field Telephone, Khaki (pre-wired)" or "Field Telephone (pre-wired)", listed with the furniture props next to vanilla's telephones (added to `Props_Furniture.conf`). Players build the khaki one as a free-roam building composition ("Field Telephone", added to `Compositions_FreeRoamBuilding.conf`); that list is the building mode's, so it isn't in the Game Master's browser.
- **Receiver:** "Pick Up Receiver" / "Hang Up Receiver" on the telephone. One person per telephone, one receiver per person. The server hangs it up when the holder moves more than 3 m away, dies, is knocked out or gets in a vehicle.
- **Ringing:** when someone picks up a receiver, every other telephone on the circuit whose receiver is down rings once (`RingServer`). The ring is a positioned sound played at the telephone (`Sounds/Telephone/PhoneRing.acp`, event `SOUND_PHONE_RING`, sample `PhoneRing.wav`); its range (60 m) and falloff are set in the sound project.
- **Moving a telephone:** `FieldTelephone_01.et` is an inventory item: "Pick up" takes it into your gear and dropping it puts it down again. Lines players laid follow it up to 50 m (`MOVE_SLACK`): the wire is run on from where it attached to where the telephone now stands, at no cost. Further than that they stay behind as loose ends. Generated lines are laid again. The same applies when a Game Master moves it. The khaki telephone cannot be picked up.
- **Laying a line:** take a Phone Line Spool (arsenal, equipment) in your hand, like an entrenching tool, and use "Lay Phone Line From Here" on a telephone. The wire is laid behind the player, on foot or from a vehicle, a node every 5 m, for as long as the spool stays in their hand. A carrier on foot who lets go of it (climbing, vaulting, getting out of a vehicle) has 20 s to take it back in hand before the line is dropped, as long as the spool is still in their gear. With the spool in hand and no dropped end or cut in reach, the gadget key (left mouse button) shows how much wire is laid and how much is left; the remainder is also shown every 100 m. At another telephone use "Connect Phone Line": the spool is used up. Back at the first telephone, "Reel Phone Line Back In" removes the line and the spool is kept.
- **Running out:** a spool holds `m_iSpoolLength` metres (500); an empty one is used up. A line that runs out, whose carrier dies or who puts the spool away lies on the ground. With a spool in hand, the gadget key (left mouse button) next to its end picks it up and carries on.
- **From a vehicle:** start the line on foot, then get in. From a seat the spool only has to be on board, in the carrier's gear or the vehicle's cargo, and when one runs out the next one on board carries straight on. A line holds 1000 nodes (`MAX_NODES`), roughly 5 to 10 km from a vehicle.
- **Cutting and repair:** with an entrenching tool in hand, the gadget key (left mouse button) while standing on a connected line (within 1.5 m of the wire) cuts a piece out and the line goes dead; away from a line the key does what it always did (`CVON_SCR_CampaignBuildingGadgetToolComponent.c`). With a spool in hand, the gadget key next to the gap repairs it. "Disconnect Phone Lines" takes the lines off a telephone but leaves the wire lying, its loose end at the telephone; pick the end up with a spool in hand and connect it again, which costs no spool. Deleting a telephone does the same. A line that had not reached a second telephone is removed. The wire pieces are local props, which cannot carry user actions, so there is no action on the wire itself.
- **Pre-wired:** telephones with the same `m_iPrewiredNetwork` above 0 are connected. The Game Master's telephone starts on network 1, a built one on 0; Game Masters change it with "Pre-wired Phone Network" in the telephone's attributes.
- **Generated lines:** the server lays a real phone line between pre-wired telephones on the same network that are within `m_iPrewiredLineRange` metres (1000) of each other: straight, following the ground, shortest pairs first and never a loop, so each telephone a Game Master places is wired to the nearest one already there. Such a line is cut, repaired and ripped out like any other, and those telephones talk through it only. It is laid again when a Game Master moves or renumbers the telephone, and the neighbours of a deleted telephone are wired to each other. Lines a player ripped out with "Disconnect Phone Lines" stay out until then. Telephones further apart than the range, or all of them with the range at 0, are connected without a line as before.

How it works:

- `CVON_TelephoneNetworkComponent` is on the game mode (added to `GameMode_Base.et`), so every client has it whatever the distance. It holds the lines and replicates who holds a receiver and which circuit they are on (`m_aPhoneUserIds`, `m_aPhoneUserCircuits`). The server works the circuits out again whenever a line, a receiver or a pre-wired number changes (`RecomputeCircuits`).
- `SCR_VONController.UpdateMembership` gives a talker on the listener's circuit an intercom entry, even when their character is too far away to be streamed in. The plugin plays it as VONType 2, so no plugin change is needed.
- Lines are sent to clients one node at a time (`RpcDo_LineNode`) and in full to players who join later (`RplSave`). Each client draws them as local pieces of wire (`PhoneLine_Segment.et`, a 1 m mesh stretched between two nodes), only within 200 m of the camera, checked once a second.
- A generated line is sent as its two ends only (`RpcDo_LineGenerated`); every machine works out the same nodes from the terrain.
- Settings on the component: `m_bLineNeedsSpool`, `m_iSpoolLength`, `m_iPrewiredLineRange`, `m_sSegmentPrefab`. The spool is a gadget (`CVON_PhoneLineSpoolComponent`).

The models in `assets/Telephone` are generated: telephone, receiver, wire piece and spool, each with three LODs and flat-colour materials.
