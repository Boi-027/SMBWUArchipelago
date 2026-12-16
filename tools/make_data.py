"""Make worlds/nsmbu/data.py and client/courses.h from your own game files. Only needed when they must change.

    python tools/make_data.py CONTENT_FOLDER
"""
import struct
import sys
from pathlib import Path

from nintendo import msbt, sarc, yaz0

HERE = Path(__file__).resolve().parents[1]
CONTENT = Path(sys.argv[1])

# (course file number, index in the save's course flags) for every course with Star Coins, in the order
# the game numbers those coins: what its own function at 024D3AD4 returns.
COURSES = [
    [(1, 0), (2, 1), (3, 2), (4, 3), (5, 4), (13, 11), (21, 12), (23, 13)],
    [(1, 14), (2, 15), (3, 16), (4, 17), (5, 18), (6, 19), (14, 25), (21, 26), (23, 27)],
    [(1, 28), (2, 29), (3, 30), (4, 31), (5, 32), (15, 38), (20, 39), (21, 40), (23, 41)],
    [(1, 42), (2, 43), (3, 44), (4, 45), (5, 46), (16, 54), (20, 55), (21, 56), (23, 57)],
    [(1, 58), (2, 59), (3, 60), (4, 61), (5, 62), (6, 63), (7, 64), (17, 71), (20, 72), (21, 73), (23, 74), (37, 75)],
    [(1, 76), (2, 77), (3, 78), (4, 79), (5, 80), (6, 81), (7, 82), (21, 86), (22, 87), (23, 88)],
    [(1, 89), (2, 90), (3, 91), (4, 92), (5, 93), (6, 94), (20, 100), (21, 101), (23, 102), (37, 103)],
    [(1, 104), (2, 105), (3, 106), (4, 107), (42, 108), (43, 109)],
    [(1, 110), (2, 111), (3, 112), (4, 113), (5, 114), (6, 115), (7, 116), (8, 117), (9, 118)]]
KINDS = {20: ("GHOST", "Ghost House"), 21: ("TOWER1", "Tower"), 22: ("TOWER2", "Tower 2"), 23: ("CASTLE", "Castle"),
         37: ("AIRSHIP", "Airship"), 42: ("CASTLE", "Castle"), 43: ("CASTLE2", "Castle 2")}
STAR_COIN_BLOCKS = (59, 60, 61)
CHECKPOINT, GOALS = 25, {"Common": (31, 503), "RDashRes": (630, 631)}  # the second: painted courses
# What a block holds: the low digit of its settings. 1 is a coin; digits not listed here are not known for certain.
CONTENTS = {2: "Fire Flower", 14: "Super Acorn", 15: "Ice Flower"}
PLAIN = {0, 1, 11}

# The order of the 80 challenges in the save, as the number of their text (the game's table at 101D1874 + 24).
CHALLENGES = [124, 1, 89, 3, 85, 86, 8, 5, 123, 6, 93, 9, 40, 11, 104, 24, 12, 107, 4, 18, 35, 23, 132, 39, 102, 28, 32,
              20, 26, 37, 97, 31, 112, 33, 22, 34, 91, 48, 119, 115, 122, 44, 49, 88, 45, 90, 129, 128, 130, 59, 95, 41,
              58, 64, 118, 98, 57, 67, 109, 114, 70, 126, 71, 68, 100, 69, 101, 73, 131, 82, 116, 74, 81, 78, 75, 84, 87,
              79, 80, 83]
CATEGORIES = [(20, "Time Attack"), (36, "Coin Collection"), (46, "1-Up Rally"), (67, "Special"), (80, "Boost Mode")]


def text(path, label):
    return path_texts(path)[label].decode("utf-16-be").rstrip("\0").replace("\r", "").replace("\n", " ")


def path_texts(path, cache={}):
    if path not in cache:
        cache[path] = msbt((CONTENT / path).read_bytes())
    return cache[path]


def objects(folder, pack):
    for name, inner in sarc((CONTENT / folder / "course_res_pack" / f"{pack}.szs").read_bytes()).items():
        inner = yaz0(inner)
        if inner[:4] != b"SARC":
            continue
        for path, d in sarc(inner).items():
            path = path.rsplit("/", 1)[-1]
            if path.startswith("course") and path.endswith(".bin") and "_bgdatL" not in path:
                at, size = struct.unpack_from(">II", d, 7 * 8)
                for i in range(at, at + size, 0x18):
                    kind, _, _, _, p0, p1 = struct.unpack_from(">4H2I", d, i)
                    yield kind, p0, p1


def label(world, number):
    if number < 10:
        return str(number), str(number)
    if 13 <= number <= 17:
        return f"SECRET{world}", "Secret Island"
    return KINDS[number]


rows, flags = [], []
for campaign, (folder, names) in enumerate((("Common", "US/English/course_name.msbt"),
                                            ("RDashRes", "RDashRes/US/English/course_name_R-Dash.msbt"))):
    for w, world in enumerate(COURSES):
        for number, flag in world:
            key, short = label(w + 1, number)
            title = text(names, f"CourseName_{'SECRET' if key.startswith('SECRET') else w + 1}-{key}")
            found = list(objects(folder, f"{w + 1}-{number}"))
            goals = [p0 for kind, p0, _ in found if kind in GOALS[folder]]
            secret = any(p0 >> 28 for p0 in goals)
            checkpoint = any(kind == CHECKPOINT for kind, _, _ in found)
            holds = {p1 & 0xF for kind, _, p1 in found if kind in STAR_COIN_BLOCKS} - PLAIN
            powers = ["?"] if holds - set(CONTENTS) else sorted(CONTENTS[h] for h in holds)
            rows.append((campaign, w + 1, f"{w + 1}-{short} {title}", secret, checkpoint, powers, bool(goals)))
            if not campaign:
                flags.append((w, number - 1, flag))
            print(rows[-1], flush=True)

first, challenges = 0, []
for i, number in enumerate(CHALLENGES):
    category = next(name for end, name in CATEGORIES if i < end)
    challenges.append((category, text("US/English/challenge_mode.msbt", f"Challenge_Title_{number:03}")))
assert all(r[6] or any(end in r[2] for end in ("Tower", "Castle", "Airship")) for r in rows)  # the rest end in a boss
assert len(rows) == 164 and len(set(CHALLENGES)) == 80 and len({r[2] for r in rows[:82]}) == 82

out = '"""Made by tools/make_data.py."""\n\n'
out += "# campaign (0 Mario, 1 Luigi), world, name, secret exit, checkpoint flag, power-ups its blocks hold (\"?\": any),\n# goal pole\n"
out += "COURSES = [\n" + "".join(f"    {row!r},\n" for row in rows) + "]\n\n"
out += "# category, name; in the save's order\nCHALLENGES = [\n" + "".join(f"    {c!r},\n" for c in challenges) + "]\n"
(HERE / "worlds/nsmbu/data.py").write_text(out, encoding="utf-8", newline="\n")
(HERE / "client/courses.h").write_text(
    "// Made by tools/make_data.py: world and course as the game counts them, and the index of the course's save flags.\n"
    "#pragma once\nstruct Course { unsigned char world, course, flag; };\nconstexpr Course courses[] = {\n" +
    "".join("    {%d, %d, %d},\n" % f for f in flags) + "};\n", encoding="utf-8", newline="\n")
