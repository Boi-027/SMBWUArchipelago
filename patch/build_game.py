"""Build the game with the Archipelago client. Run with the port's own Python:

    tools\\python\\python.exe archipelago\\patch\\build_game.py [--work DIR] [--out EXE]

Uses the installed port's setup functions, so the compiler, flags and link line are always its own.
The port's files are not changed: hooks go into a copy of its recompiler, the client is linked in as an extra object.
"""
import argparse
import filecmp
import glob
import json
import os
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)
ROOT = os.path.dirname(MOD)
sys.path[:0] = [HERE, os.path.join(ROOT, "installer")]
import setup  # noqa: E402  the port's installer/setup.py

import content  # noqa: E402  patch/content.py

# Runtime functions the client wraps: calls from other objects reach __wrap_X, which may call __real_X.
WRAPS = ["hook_029C52CC", "hook_02994164",
         "_ZN8map_menu7visibleEv", "_ZN8map_menu4drawEv",
         "_ZN7overlay3keyEibbi", "_ZN7overlay4textEPKc", "_ZN7overlay10mouse_moveEffb", "_ZN7overlay12mouse_buttonEibb",
         "_ZN7overlay8capturesEv", "_ZN7overlay7is_openEv", "_ZN8crashrec4readEii",
         "_ZN7overlay16wants_text_inputEv", "_ZN4mods7content11replacementERKNSt3__112basic_stringIcNS1_11char_traitsIcEENS1_9allocatorIcEEEES9_"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default=os.path.join(ROOT, "data", "work-archipelago"))
    ap.add_argument("--out", help="default: the installed game, keeping the original as nsmbu-original.exe")
    ap.add_argument("--keep-work", action="store_true", help="keep objects, so the next build is quick")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    with open(os.path.join(ROOT, "data", "install.json"), encoding="utf-8") as f:
        state = json.load(f)
    with open(os.path.join(ROOT, "sdk", "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    if state["version"] != manifest["version"]:
        raise SystemExit("Start NSMBU.exe once first: the installed game is from another release.")
    game = os.path.join(ROOT, "data", state["game_dir"])
    build = setup.installed_build(game)
    if not build or build.name != "NSMBU_NSLU_USA":
        raise SystemExit("This needs the USA disc with both games (New Super Mario Bros. U + New Super Luigi U); "
                         "found: %s" % (build.issue_label() if build else "an unknown version"))
    setup.LOG.open(os.path.join(ROOT, "data", "archipelago-build.log"))
    tc = setup.get_toolchain(manifest["toolchain"], os.path.join(ROOT, "data"), setup.UI(False))

    # translate, with the client's hooks next to the port's
    gen, hooks = os.path.join(work, "gen"), os.path.join(MOD, "client", "hooks_archipelago.txt")
    used = os.path.join(work, "pkg", "recomp", "hooks_archipelago.txt")
    if not (os.path.exists(used) and filecmp.cmp(hooks, used, False) and os.path.exists(os.path.join(gen, "table.c"))):
        pkg = os.path.join(work, "pkg")
        shutil.rmtree(pkg, ignore_errors=True)
        shutil.copytree(os.path.join(ROOT, "recomp"), os.path.join(pkg, "recomp"))
        shutil.copytree(os.path.join(ROOT, "tools", "rpx"), os.path.join(pkg, "tools", "rpx"))
        new = os.path.join(work, "gen-new")
        port, setup.PKG = setup.PKG, pkg
        shutil.copyfile(hooks, used)
        try:
            setup.recompile(game, new)
        except BaseException:
            os.remove(used)
            raise
        finally:
            setup.PKG = port
        # keep unchanged sources, and their objects, for a quick rebuild
        os.makedirs(gen, exist_ok=True)
        fresh = {os.path.basename(p) for p in glob.glob(os.path.join(glob.escape(new), "*"))}
        changed = [n for n in fresh if not (os.path.exists(os.path.join(gen, n)) and
                                            filecmp.cmp(os.path.join(new, n), os.path.join(gen, n), False))]
        for n in os.listdir(gen):
            if n not in fresh:
                os.remove(os.path.join(gen, n))
        for n in changed:
            shutil.move(os.path.join(new, n), os.path.join(gen, n))
        shutil.rmtree(new)
        stale = [n for n in changed if n.endswith(".c")] if not any(n.endswith(".h") for n in changed) \
            else [n for n in os.listdir(gen) if n.endswith(".c")]
        for n in stale:
            obj = os.path.join(work, "obj", n + ".o")
            if os.path.exists(obj):
                os.remove(obj)
    obj_dir = os.path.join(work, "obj")
    os.makedirs(obj_dir, exist_ok=True)
    names = [n for n in sorted(os.listdir(gen)) if n.endswith(".c")]
    missing = [n for n in names if not os.path.exists(os.path.join(obj_dir, n + ".o"))]
    flags = [setup.sub(x, {"sdk": setup.fwd(os.path.join(ROOT, "sdk")), "gen": setup.fwd(gen)})
             for x in manifest["gamecode_cflags"]]

    def compile_one(name):
        obj = os.path.join(obj_dir, name + ".o")
        setup.run_logged(tc.cc + flags + ["-c", setup.fwd(os.path.join(gen, name)), "-o", setup.fwd(obj + ".tmp")],
                         env=tc.env, what="compiling " + name)
        os.replace(obj + ".tmp", obj)

    print("Compiling %d of %d files..." % (len(missing), len(names)), flush=True)
    with ThreadPoolExecutor(setup.default_jobs()) as ex:
        list(ex.map(compile_one, missing))

    # the client
    client = os.path.join(work, "archipelago.o")
    setup.run_logged(tc.cxx + ["-std=c++20", "-O2", "-Wall", "-DIMGUI_DISABLE_DEMO_WINDOWS",
                               "-DIMGUI_DISABLE_OBSOLETE_FUNCTIONS", "-I" + os.path.join(ROOT, "sdk", "include"),
                               "-I" + os.path.join(MOD, "client", "imgui"), "-c",
                               os.path.join(MOD, "client", "archipelago.cpp"), "-o", client],
                     env=tc.env, what="compiling the Archipelago client")
    link = list(manifest["link"])
    link[link.index("{gamecode}"):link.index("{gamecode}")] = (
        ["-Wl,--wrap=" + w for w in WRAPS] + [setup.fwd(client), "-lwinhttp"])
    out = os.path.abspath(a.out) if a.out else os.path.join(ROOT, "data", state["exe"])
    new_exe = out + ".new.exe"
    os.makedirs(os.path.dirname(out), exist_ok=True)
    setup.link_game(tc, manifest, [os.path.join(obj_dir, n + ".o") for n in names], work, new_exe, recipe=link)
    if not a.out:
        content.make(os.path.join(game, "content"), os.path.join(ROOT, "data", "nsmbu", "archipelago", "content"))
        original = os.path.join(os.path.dirname(out), "nsmbu-original.exe")
        if not os.path.exists(original):
            shutil.copy2(out, original)
    os.replace(new_exe, out)
    if not a.keep_work:
        shutil.rmtree(work, ignore_errors=True)
    print("Built", out)


if __name__ == "__main__":
    main()
