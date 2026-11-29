# CounterFlame Eternal

Modded IPA for CounterFlame (iOS). Cracked + new features.

## Features

- **All VIP features unlocked** — ECDSA license bypass, no key needed
- **Auto-Win** — trigger round win instantly (no anticheat)
- **Noclip / Fly** — walk through walls, fly around the map
- **Modern overlay panel** — native iOS floating UI with dark glass theme
- **Full rebrand** — renamed from kurian to Eternal throughout

## Existing Features (from original mod)

Aimbot, Ragebot, Silent Aim, Triggerbot, ESP, BunnyHop, Butterfly Knife, Inventory Unlock, Skin Changer, Device ID Spoof, ACTk Bypass

## Install

1. Download `CounterFlame_Eternal.ipa` from [Releases](../../releases)
2. Sideload via ESign / TrollStore / AltStore
3. Launch — all features unlocked, no license key

## In-Game

- **5-finger tap** opens the main mod menu (aimbot, ESP, skins, etc.)
- **Purple ⚡ button** (right side of screen) opens the Eternal panel
  - 🏆 **WIN ROUND** — instantly win the current round
  - 👻 **NOCLIP** — toggle noclip on/off

## Technical

- Target: iOS 15.0+, arm64
- Game: CounterFlame 1.4.1 (build 7) — Unity IL2CPP
- `kurian.dylib` — cracked original mod (22 binary patches)
- `eternal.dylib` — new feature dylib (IL2CPP runtime + native iOS overlay)
- Load chain: main exe → kurian.dylib (LC_LOAD_DYLIB) + eternal.dylib (injected LC_LOAD_DYLIB)
