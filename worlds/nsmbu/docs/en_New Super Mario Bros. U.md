# New Super Mario Bros. U

Played in the New Super Mario Bros. U Recompiled PC port, which connects to Archipelago itself. New Super Luigi U can be
played instead, or together with it.

**Checks:** course clears, Star Coins, all Star Coins of a world, checkpoint flags, the top of goal poles, secret exits,
Challenge medals, Boost Rush packs, and Coin Battles.

**Items:** worlds, power-ups, Star Coins, the Challenges, Boost Rush and Coin Battle modes, extra lives, time, coins,
reserve items, and traps.

Worlds open with their item, in any order. On the map, ZL and ZR (or `[` and `]`) jump between open worlds. Inside a
world, courses are still beaten in order, except on Superstar Road, where all nine are open. The airship in Soda Jungle
also needs World 3 or World 4.

Peach's Castle needs the World 8 item and enough Star Coins you *received*. A Star Coin you pick up is only a check: it
sends an item to somebody and adds nothing to your own count. To get all of yours from other players, list
`Star Coin` under `non_local_items` in your YAML.

A locked power-up does nothing when touched. Logic expects the power-ups a course's blocks hold before it asks for its
Star Coins, flagpole top or secret exit, so you can often go early.
