from dataclasses import dataclass

from Options import Choice, DeathLink, DefaultOnToggle, PerGameCommonOptions, Range, StartInventoryPool, Toggle


class Games(Choice):
    """Which adventure you play.
    mario: New Super Mario Bros. U.
    luigi: New Super Luigi U.
    merged: both. "World 3" opens World 3 in both games.
    separate: both. Each game has its own World items.
    Playing both, power-ups and Star Coins still count for both games, and the bowser goal asks for both endings."""
    display_name = "Games"
    option_mario = 0
    option_luigi = 1
    option_merged = 2
    option_separate = 3
    default = 0


class Goal(Choice):
    """What finishes your game.
    bowser: beat The Final Battle in World 8.
    star_coin_hunt: receive a number of Star Coins (see Star Coin Hunt Goal)."""
    display_name = "Goal"
    option_bowser = 0
    option_star_coin_hunt = 1
    default = 0


class CastleStarCoins(Range):
    """Star Coins you must have received, besides the World 8 item, before Peach's Castle opens."""
    display_name = "Peach's Castle Star Coins"
    range_start = 0
    range_end = 200
    default = 60


class StarCoinHuntGoal(Range):
    """Star Coins to receive for the star_coin_hunt goal. Lowered if the item pool has no room for that many."""
    display_name = "Star Coin Hunt Goal"
    range_start = 10
    range_end = 300
    default = 100


class ExtraStarCoins(Range):
    """Percent of extra Star Coins in the pool, on top of what the castle or the hunt needs."""
    display_name = "Extra Star Coins"
    range_start = 0
    range_end = 50
    default = 20


class SuperstarRoad(DefaultOnToggle):
    """Add World 9. Its item opens all nine of its courses."""
    display_name = "Superstar Road"


class PowerUps(Choice):
    """Power-ups in the story do nothing until you receive them. Challenges and Boost Rush are not affected.
    vanilla: you start with all of them.
    individual: each power-up is its own item.
    progressive: every Progressive Power-Up adds the next one: Super Mushroom, Fire Flower, Ice Flower, Super Acorn,
    Propeller Mushroom, Penguin Suit, Mini Mushroom, Super Star, P-Acorn."""
    display_name = "Power-Ups"
    option_vanilla = 0
    option_individual = 1
    option_progressive = 2
    default = 2


class StarCoinChecks(DefaultOnToggle):
    """Every Star Coin is a check."""
    display_name = "Star Coin Checks"


class WorldStarCoinChecks(DefaultOnToggle):
    """Collecting every Star Coin of a world is a check."""
    display_name = "World Star Coin Checks"


class CheckpointChecks(DefaultOnToggle):
    """Touching a checkpoint flag is a check. New Super Luigi U has no checkpoint flags."""
    display_name = "Checkpoint Flag Checks"


class FlagpoleChecks(DefaultOnToggle):
    """Grabbing the very top of a goal pole, where the game gives a 1-Up, is a check. Courses that end in a boss have no
    pole. With two goals in a course, either one counts."""
    display_name = "Top of Flagpole Checks"


class SecretExitChecks(DefaultOnToggle):
    """Finding a secret exit is a check."""
    display_name = "Secret Exit Checks"


class ChallengeChecks(Choice):
    """Challenges are checks, and the Challenges item opens them from the main menu.
    Every medal up to the one you pick is a check: with silver, each challenge has a bronze and a silver check."""
    display_name = "Challenge Checks"
    option_off = 0
    option_bronze = 1
    option_silver = 2
    option_gold = 3
    default = 1


class BoostModeChallenges(Toggle):
    """Also use the Boost Mode challenges, which need a second player on the GamePad."""
    display_name = "Boost Mode Challenges"


class BoostRushChecks(DefaultOnToggle):
    """Finishing each Boost Rush pack is a check. The Boost Rush item opens them from the main menu."""
    display_name = "Boost Rush Checks"


class CoinBattleChecks(Range):
    """The number of Coin Battles that are checks, for each one played to the end. Needs two or more players.
    The Coin Battle item opens them from the main menu."""
    display_name = "Coin Battle Checks"
    range_start = 0
    range_end = 10
    default = 0


class TrapPercentage(Range):
    """Percent of filler items replaced by traps."""
    display_name = "Trap Percentage"
    range_start = 0
    range_end = 100
    default = 15


@dataclass
class NSMBUOptions(PerGameCommonOptions):
    start_inventory_from_pool: StartInventoryPool
    games: Games
    goal: Goal
    castle_star_coins: CastleStarCoins
    star_coin_hunt_goal: StarCoinHuntGoal
    extra_star_coins: ExtraStarCoins
    superstar_road: SuperstarRoad
    power_ups: PowerUps
    star_coin_checks: StarCoinChecks
    world_star_coin_checks: WorldStarCoinChecks
    checkpoint_checks: CheckpointChecks
    flagpole_checks: FlagpoleChecks
    secret_exit_checks: SecretExitChecks
    challenge_checks: ChallengeChecks
    boost_mode_challenges: BoostModeChallenges
    boost_rush_checks: BoostRushChecks
    coin_battle_checks: CoinBattleChecks
    trap_percentage: TrapPercentage
    death_link: DeathLink
