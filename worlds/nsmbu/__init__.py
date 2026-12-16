"""New Super Mario Bros. U Recompiled. The game connects by itself: main menu > Archipelago."""
from BaseClasses import Item, ItemClassification as IC, Location, Region, Tutorial
from Options import OptionError
from worlds.AutoWorld import WebWorld, World

from .data import CHALLENGES, COURSES
from .options import NSMBUOptions

GAME = "New Super Mario Bros. U"

# Shared with client/archipelago.cpp. Course locations: BASE + index in COURSES * STRIDE + kind.
BASE = 4_300_000
STRIDE = 8
CLEAR, SECRET_EXIT, STAR_COIN, CHECKPOINT, FLAGPOLE = 0, 1, 2, 5, 6  # STAR_COIN + 0..2
WORLD_COINS, CHALLENGE, BOOST_RUSH, COIN_BATTLE = BASE + 2000, BASE + 3000, BASE + 4000, BASE + 4100
ITEM = BASE + 5000

MARIO, LUIGI = 0, 1
PREFIX = {MARIO: "", LUIGI: "Luigi U "}
WORLD_NAMES = ["Acorn Plains", "Layer-Cake Desert", "Sparkling Waters", "Frosted Glacier", "Soda Jungle",
               "Rock-Candy Mines", "Meringue Clouds", "Peach's Castle", "Superstar Road"]
BOOST_PACKS = ["Easy", "Acrobat", "Penguin", "Yoshi", "Flying Squirrel", "Superstar", "Expert", "Random"]
MEDALS = ["Bronze", "Silver", "Gold"]

# In the order Progressive Power-Up gives them. The last two are never needed to reach anything.
POWER_UPS = ["Super Mushroom", "Fire Flower", "Ice Flower", "Super Acorn", "Propeller Mushroom", "Penguin Suit",
             "Mini Mushroom", "Super Star", "P-Acorn"]
NEEDED_POWERS = 7
FILLER = ["1-Up Mushroom", "3-Up Moon", "+100 Time", "50 Coins", "Reserve Super Mushroom", "Reserve Fire Flower",
          "Reserve Ice Flower", "Reserve Super Acorn", "Reserve Super Star"]
TRAPS = ["Timer Trap", "Power-Down Trap", "Reverse Controls Trap", "No Dash Trap"]
MODES = ["Challenges", "Boost Rush", "Coin Battle"]

ITEMS: dict[str, tuple[int, IC]] = {}
for w in range(2, 10):
    ITEMS[f"World {w}"] = ITEM + w, IC.progression
    ITEMS[f"Luigi U World {w}"] = ITEM + 20 + w, IC.progression
ITEMS |= {name: (ITEM + 100 + i, IC.progression if i < NEEDED_POWERS else IC.useful) for i, name in enumerate(POWER_UPS)}
ITEMS["Progressive Power-Up"] = ITEM + 120, IC.progression
ITEMS["Star Coin"] = ITEM + 200, IC.progression_deprioritized_skip_balancing
ITEMS |= {name: (ITEM + 300 + i, IC.progression) for i, name in enumerate(MODES)}
ITEMS |= {name: (ITEM + 400 + i, IC.filler) for i, name in enumerate(FILLER)}
ITEMS |= {name: (ITEM + 500 + i, IC.trap) for i, name in enumerate(TRAPS)}


def course_checks(index: int) -> dict[str, int]:
    campaign, _, name, secret, checkpoint, _, pole = COURSES[index]
    name, base = PREFIX[campaign] + name, BASE + index * STRIDE
    checks = {f"{name} - Clear": base + CLEAR}
    if secret:
        checks[f"{name} - Secret Exit"] = base + SECRET_EXIT
    checks |= {f"{name} - Star Coin {n + 1}": base + STAR_COIN + n for n in range(3)}
    if checkpoint:
        checks[f"{name} - Checkpoint Flag"] = base + CHECKPOINT
    if pole:
        checks[f"{name} - Top of Flagpole"] = base + FLAGPOLE
    return checks


def world_check(campaign: int, world: int) -> tuple[str, int]:
    return f"{PREFIX[campaign]}World {world} - All Star Coins", WORLD_COINS + campaign * 10 + world


CHALLENGE_CHECKS = {f"Challenge: {name} - {medal}": CHALLENGE + i * 3 + m
                    for i, (_, name) in enumerate(CHALLENGES) for m, medal in enumerate(MEDALS)}
BOOST_CHECKS = {f"Boost Rush: {name} Pack": BOOST_RUSH + i for i, name in enumerate(BOOST_PACKS)}
BATTLE_CHECKS = {f"Coin Battle {n}": COIN_BATTLE + n for n in range(1, 11)}


class NSMBUItem(Item):
    game = GAME


class NSMBULocation(Location):
    game = GAME


class NSMBUWeb(WebWorld):
    tutorials = [Tutorial("Setup", "Playing New Super Mario Bros. U Recompiled with Archipelago.", "English",
                          "setup_en.md", "setup/en", ["Boi-027"])]


class NSMBUWorld(World):
    """Mario, Luigi and the Toads cross the Mushroom Kingdom to take back Peach's Castle. Clears, Star Coins, checkpoint
    flags, secret exits, challenges and Boost Rush are checks; worlds, power-ups and Star Coins are items."""
    game = GAME
    web = NSMBUWeb()
    options_dataclass = NSMBUOptions
    options: NSMBUOptions
    item_name_to_id = {name: data[0] for name, data in ITEMS.items()}
    location_name_to_id = ({name: i for index in range(len(COURSES)) for name, i in course_checks(index).items()} |
                           dict(world_check(c, w) for c in PREFIX for w in range(1, 10)) |
                           CHALLENGE_CHECKS | BOOST_CHECKS | BATTLE_CHECKS)
    item_name_groups = {"Worlds": {name for name in ITEMS if "World " in name}, "Power-Ups": set(POWER_UPS),
                        "Modes": set(MODES), "Traps": set(TRAPS)}
    hunt_goal = castle_coins = 0

    def generate_early(self) -> None:
        games = self.options.games
        self.campaigns = [c for c in PREFIX if games.value >= games.option_merged or games.value == c]
        if self.options.power_ups == self.options.power_ups.option_vanilla:
            for name in POWER_UPS:
                self.multiworld.push_precollected(self.create_item(name))

    def create_item(self, name: str) -> NSMBUItem:
        return NSMBUItem(name, ITEMS[name][1], ITEMS[name][0], self.player)

    def get_filler_item_name(self) -> str:
        return self.random.choice(FILLER)

    def world_item(self, campaign: int, world: int) -> str:
        own = campaign == LUIGI and self.options.games == self.options.games.option_separate
        return f"{'Luigi U ' if own else ''}World {world}"

    def powers(self, state, names) -> bool:
        """A power-up block gives a small Mario a Super Mushroom, so everything else needs that one too."""
        needed = POWER_UPS[:NEEDED_POWERS] if "?" in names else ["Super Mushroom", *names]
        if self.options.power_ups == self.options.power_ups.option_progressive:
            return state.has("Progressive Power-Up", self.player, max(map(POWER_UPS.index, needed)) + 1)
        return state.has_all(needed, self.player)

    def add_region(self, name: str, rule=None) -> Region:
        region = Region(name, self.player, self.multiworld)
        self.multiworld.regions.append(region)
        if name != "Menu":
            self.get_region("Menu").connect(region, rule=rule)
        return region

    def add_checks(self, region: Region, checks: dict[str, int], rule=None) -> None:
        for name, address in checks.items():
            location = NSMBULocation(self.player, name, address, region)
            if rule:
                location.access_rule = rule
            region.locations.append(location)

    def create_regions(self) -> None:
        player, options = self.player, self.options
        self.add_region("Menu")
        self.castle_coins = options.castle_star_coins.value
        for campaign in self.campaigns:
            for world in range(1, 10 if options.superstar_road else 9):
                self.create_world(campaign, world)
        if options.challenge_checks:
            checks = {name: i for name, i in CHALLENGE_CHECKS.items()
                      if (i - CHALLENGE) % 3 < options.challenge_checks.value and
                      (options.boost_mode_challenges or CHALLENGES[(i - CHALLENGE) // 3][0] != "Boost Mode")}
            self.add_checks(self.add_region("Challenges", lambda state: state.has("Challenges", player)), checks)
        if options.boost_rush_checks:
            self.add_checks(self.add_region("Boost Rush", lambda state: state.has("Boost Rush", player)), BOOST_CHECKS)
        if options.coin_battle_checks:
            checks = dict(list(BATTLE_CHECKS.items())[:options.coin_battle_checks.value])
            self.add_checks(self.add_region("Coin Battle", lambda state: state.has("Coin Battle", player)), checks)

    def create_world(self, campaign: int, world: int) -> None:
        player, options = self.player, self.options
        item = self.world_item(campaign, world)
        rule = None
        if world == 8:
            rule = lambda state: state.has(item, player) and state.has("Star Coin", player, self.castle_coins)
        elif world > 1:
            rule = lambda state: state.has(item, player)
        region = self.add_region(f"{PREFIX[campaign]}{WORLD_NAMES[world - 1]}", rule)
        courses = [(i, c) for i, c in enumerate(COURSES) if c[0] == campaign and c[1] == world]
        # The secret island is behind one of the world's secret exits; which one is not told apart.
        exits = {power for _, c in courses if c[3] for power in c[5]}
        all_powers = {power for _, c in courses for power in c[5]} | exits
        off = set()
        if not options.star_coin_checks:
            off |= {STAR_COIN, STAR_COIN + 1, STAR_COIN + 2}
        if not options.checkpoint_checks:
            off.add(CHECKPOINT)
        if not options.flagpole_checks:
            off.add(FLAGPOLE)
        if not options.secret_exit_checks:
            off.add(SECRET_EXIT)
        # The map's only way to this airship is the one the game opens from World 3 or World 4.
        airship_from = [self.world_item(campaign, w) for w in (3, 4)]

        for index, (_, _, name, _, _, names, _) in courses:
            island, airship = "Secret Island" in name, name.startswith("5-Airship")

            def reach(state, island=island, airship=airship) -> bool:
                return (not island or self.powers(state, exits)) and (not airship or state.has_any(airship_from, player))

            def hard(state, reach=reach, names=names) -> bool:
                return reach(state) and self.powers(state, names)

            final = name.endswith("The Final Battle") and options.goal == options.goal.option_bowser
            for check, address in course_checks(index).items():
                kind = (address - BASE) % STRIDE
                if kind in off:
                    continue
                if final and kind == CLEAR:
                    location = NSMBULocation(player, check, None, region)
                    location.place_locked_item(NSMBUItem("Bowser Defeated", IC.progression, None, player))
                    region.locations.append(location)
                    continue
                self.add_checks(region, {check: address}, reach if kind in (CLEAR, CHECKPOINT) else hard)
        if options.world_star_coin_checks:
            self.add_checks(region, dict([world_check(campaign, world)]),
                            lambda state: self.powers(state, all_powers) and
                            (world != 5 or state.has_any(airship_from, player)))

    def create_items(self) -> None:
        options = self.options
        worlds = list(dict.fromkeys(self.world_item(c, w) for c in self.campaigns
                                    for w in range(2, 10 if options.superstar_road else 9)))
        names = list(worlds)
        if options.power_ups == options.power_ups.option_individual:
            names += POWER_UPS
        elif options.power_ups == options.power_ups.option_progressive:
            names += ["Progressive Power-Up"] * len(POWER_UPS)
        names += [mode for mode, on in zip(MODES, (options.challenge_checks, options.boost_rush_checks,
                                                   options.coin_battle_checks)) if on]
        slots = len(self.multiworld.get_unfilled_locations(self.player)) - len(names)
        # Checks inside World 8 cannot hold the Star Coins that open it, so keep some room.
        room = max(0, slots * 3 // 4)
        self.castle_coins = min(self.castle_coins, room)
        need = self.castle_coins
        if options.goal == options.goal.option_star_coin_hunt:
            self.hunt_goal = min(options.star_coin_hunt_goal.value, room)
            need = max(need, self.hunt_goal)
        if slots < 0 or options.goal == options.goal.option_star_coin_hunt and not self.hunt_goal:
            raise OptionError(f"{self.player_name}: {GAME} has too few checks for its items. Turn on more kinds of checks.")
        coins = max(need, min(slots * 4 // 5, need + need * options.extra_star_coins.value // 100))
        names += ["Star Coin"] * coins
        for _ in range(slots - coins):
            trap = self.random.randint(1, 100) <= options.trap_percentage.value
            names.append(self.random.choice(TRAPS) if trap else self.get_filler_item_name())
        self.multiworld.itempool += map(self.create_item, names)
        # Star Coins fill much of the pool, so open up enough places for them at the start.
        early = self.multiworld.early_items[self.player]
        easy = [name for name in worlds if name[-1] not in "89"]
        for name in self.random.sample(easy, 2):
            early[name] = 1
        if options.power_ups == options.power_ups.option_individual:
            early["Super Mushroom"] = 1
        elif options.power_ups == options.power_ups.option_progressive:
            early["Progressive Power-Up"] = 2

    def set_rules(self) -> None:
        if self.options.goal == self.options.goal.option_star_coin_hunt:
            rule = lambda state: state.has("Star Coin", self.player, self.hunt_goal)
        else:
            rule = lambda state: state.has("Bowser Defeated", self.player, len(self.campaigns))
        self.multiworld.completion_condition[self.player] = rule

    def fill_slot_data(self) -> dict:
        options = self.options
        return {"goal": options.goal.value, "games": options.games.value, "castle_coins": self.castle_coins,
                "hunt_goal": self.hunt_goal, "power_ups": options.power_ups.value,
                "superstar_road": options.superstar_road.value, "challenges": options.challenge_checks.value,
                "boost_rush": options.boost_rush_checks.value, "coin_battles": options.coin_battle_checks.value,
                "death_link": options.death_link.value}
