<div align="center">

# New Super Mario Bros. U &times; Archipelago

**A multiworld randomizer for _New Super Mario Bros. U_ and _New Super Luigi U_, running natively on the
[New Super Mario Bros. U Recompiled](https://github.com/nsmbu-recomp/nsmbu-recomp) PC port.**

<img src="docs/images/menu.jpg" alt="The main menu, with an Archipelago button where Bonus Videos was" width="720">

![Version 0.2.1](https://img.shields.io/badge/version-0.2.1-8a5cd1)
![Archipelago 0.6.4+](https://img.shields.io/badge/Archipelago-0.6.4%2B-6d8be8)
![NSMBU Recompiled 0.15.1](https://img.shields.io/badge/NSMBU%20Recompiled-0.15.1-e4372b)
![Game version USA](https://img.shields.io/badge/NSMBU%20%2B%20NSLU-USA-3f8f5f)
![Checks](https://img.shields.io/badge/checks-up%20to%201145-f2b632)
![Status: early](https://img.shields.io/badge/status-early%20alpha-orange)
![License: MIT](https://img.shields.io/badge/license-MIT-lightgrey)

</div>

Every course clear, Star Coin, checkpoint flag, flagpole top, secret exit, challenge medal and Boost Rush pack is a check.
Worlds, power-ups, game modes and the Star Coins that open Peach's Castle come from the multiworld. The Archipelago client is
built into the game.

---

## What's new in 0.2.1

- Touching a power-up you haven't received no longer makes you invincible for the rest of the course. The Power-Down
  Trap had the same bug.
- **Challenges** and **Boost Rush** on the main menu now each check their own item. They were swapped.

Seeds and saves from 0.2.0 still work: see [Updating](#updating).

---

## Contents
- [Features](#features)
- [What you need](#what-you-need)
- [Install](#install)
- [Updating](#updating)
- [Play](#play)
- [Options](#options)
- [Building from source](#building-from-source)
- [Notes](#notes)

---

## Features

### Connect from the game's own menu
**Bonus Videos** is now **Archipelago**. It opens one of the game's own windows: type the server, slot name and
password, and connect.

<img src="docs/images/connect.jpg" alt="The game's window with server, slot name and password" width="480">

### Mario, Luigi, or both
Play *New Super Mario Bros. U*, *New Super Luigi U*, or both at once: **merged**, where "World 3" opens World 3 in both
games, or **separate**, where each game has its own worlds to find.

### Worlds in any order
Each world opens with its own item. **ZL** and **ZR** on the map jump between the worlds you have.

<img src="docs/images/worlds.jpg" alt="Layer-Cake Desert, reached with Worlds 1, 2, 3, 5 and 9 open" width="480">

Superstar Road opens with one item too, all nine courses at once.

<img src="docs/images/superstar.jpg" alt="Superstar Road with all nine courses open" width="480">

### Star Coins from the multiworld
Peach's Castle counts the Star Coins you've **received**. One you pick up is a check: it sends an item to somebody and
adds nothing to your own count. Collecting all of a world's Star Coins is one more check.

### The top of the flagpole
Grab the very top of a goal pole, where the game gives a 1-Up, for one more check. It works in both games.

### Progressive power-ups
Super Mushroom, Fire Flower, Ice Flower, Super Acorn, Propeller Mushroom, Penguin Suit, Mini Mushroom, Super Star and
P-Acorn do nothing until you receive them, one after another or each as its own item.

### Challenges, Boost Rush and Coin Battle
Each mode opens with its item, with every challenge and every pack ready to play. Medals, packs and battles are checks.

### Tracker and chat
**F7** shows your worlds, power-ups and Star Coins, and the checks left in each open world or in the course you're in.
**T** opens the chat, for talking or `!hint`. What you find and get fades in at the bottom left.

<img src="docs/images/tracker.jpg" alt="Course 3-1 with its five checks listed" width="480">

### Filler, traps and DeathLink
Extra lives, time, coins, and items for your inventory. Traps halve the clock, take your power-up, reverse the controls
or stop you dashing. With **DeathLink**, lose a life and everyone on it does too, and the other way round.

### Its own saves
Every run gets its own save. Your normal save is never touched, and checks made offline are sent when you reconnect.

---

## What you need

| | |
|---|---|
| **Game** | Your own dump of the **USA** disc with both games, *New Super Mario Bros. U + New Super Luigi U* |
| **PC** | Windows 10 or 11, 64-bit |
| **Port** | [New Super Mario Bros. U Recompiled](https://github.com/nsmbu-recomp/nsmbu-recomp/releases) **v0.15.1**, set up and started once |
| **Archipelago** | **0.6.4** or later, to generate seeds and host |

> [!IMPORTANT]
> This repository contains **no Nintendo files** and no game code. The game is built on your PC, from your own dump.

---

## Install

1. Download **SMBWUArchipelago.zip** from [Releases](https://github.com/Boi-027/SMBWUArchipelago/releases/latest).
2. Extract its `archipelago` folder next to `NSMBU.exe`, in the port's folder.
3. Run **Install.bat** in that folder. It takes about 5 minutes, or longer on a slower PC.

It builds the game again with the client inside, puts Archipelago on the main menu, and puts `nsmbu.apworld` into
Archipelago. The game you had is kept as `data/bin/nsmbu-original.exe`: to uninstall, rename it back to `nsmbu.exe`.

---

## Updating

1. Close the game, and keep a copy of your `New Super Mario Bros. U.yaml` if you edited it.
2. Replace the `archipelago` folder next to `NSMBU.exe` with the new one.
3. Run **Install.bat** again, then carry on with your run.

---

## Play

1. Edit `New Super Mario Bros. U.yaml`, and generate and host a seed with it.
2. Start `NSMBU.exe` and choose **Archipelago** on the main menu. Enter the server (`archipelago.gg:38281`), slot name
   and password. You need a keyboard for this part.
3. The game restarts once for a new run. Start a new file and play.

| Key | What it does |
|---|---|
| T | Chat (Enter sends, Esc closes) |
| F7 | Tracker |
| ZL / ZR, or `[` / `]`, on the map | Previous / next open world |

> [!WARNING]
> For Challenges and Boost Rush, pick **Wii Remote or Pro Controller**, with your pad acting as a Pro Controller in the
> port's settings, under Controls (**Wii U Pro Controller**). With **Wii U GamePad**, the port itself stops responding after you choose a character.

---

## Options

| Option | Default | What it does |
|---|:---:|---|
| `games` | mario | `mario`, `luigi`, `merged` or `separate` |
| `goal` | bowser | `bowser`: beat The Final Battle, in both games if you play both; `star_coin_hunt`: receive enough Star Coins |
| `castle_star_coins` | 60 | Star Coins that open Peach's Castle, besides its World 8 item |
| `star_coin_hunt_goal` | 100 | Star Coins needed for `star_coin_hunt` |
| `extra_star_coins` | 20 | Percent of spare Star Coins in the pool |
| `superstar_road` | on | Adds World 9 |
| `power_ups` | progressive | `vanilla`, `individual` or `progressive` |
| `star_coin_checks` | on | Each Star Coin |
| `world_star_coin_checks` | on | All Star Coins of a world |
| `checkpoint_checks` | on | Each checkpoint flag. *New Super Luigi U* has none |
| `flagpole_checks` | on | The top of each goal pole. Courses that end in a boss have none |
| `secret_exit_checks` | on | Each secret exit |
| `challenge_checks` | bronze | `off`, `bronze`, `silver` or `gold`: every medal up to that one |
| `boost_mode_challenges` | off | Adds the challenges that need a second player on the GamePad |
| `boost_rush_checks` | on | Each Boost Rush pack |
| `coin_battle_checks` | 0 | Coin Battles that count, up to 10. Needs two or more players |
| `trap_percentage` | 15 | Percent of filler that becomes traps |
| `death_link` | off | DeathLink |

> [!TIP]
> The included YAML has `non_local_items: ["Star Coin"]`, which puts all your Star Coins in other players' games.
> Remove that line to play alone.

---

## Building from source

Clone this repository into the port's folder, next to `NSMBU.exe`, and from that folder run:

```sh
tools\python\python.exe SMBWUArchipelago\patch\build_game.py
```

| Folder | What's in it |
|---|---|
| `client` | The client inside the game: server connection, game hooks, menu window, chat and tracker |
| `patch` | Builds the game with the client, and makes the menu button from your own game files |
| `worlds/nsmbu` | The Archipelago world; `tools/package_world.py` packs it |
| `tools` | `make_data.py` makes the world's course list from your own game files |

---

## Notes

- **Early alpha.** Tested in the game: Star Coins, checkpoint flags, flagpole tops, clears, all nine worlds' locks and jumps, power-up
  locks, challenge and Boost Rush unlocks, every trap, DeathLink both ways and *New Super Luigi U*.
  Coin Battle, Boost Mode challenges and a full run to Bowser haven't been played yet:
  [tell me](https://github.com/Boi-027/SMBWUArchipelago/issues) what breaks.
- Only the USA disc with both games works for now.
- The game only lets you quit a course you've already cleared, as it always did.
- Updating or reinstalling the port replaces the game: run `Install.bat` again after it.
- Logic expects the power-ups a course's blocks hold before it asks for that course's Star Coins, flagpole top or
  secret exit.

## Credits

[New Super Mario Bros. U Recompiled](https://github.com/nsmbu-recomp/nsmbu-recomp) and its contributors;
[Archipelago](https://archipelago.gg); [Dear ImGui](https://github.com/ocornut/imgui) for the chat and tracker. New Super
Mario Bros. U and New Super Luigi U belong to Nintendo; this is an unofficial fan project.
