#!/usr/bin/env python3
"""Validate story translations, dialogue paths and persistent outcomes offline.

Usage: python3 scripts/check_stories.py [path to a story JSON]
"""

from __future__ import annotations

import json
import re
import sys
from functools import lru_cache
from itertools import product
from pathlib import Path

STORIES = Path(__file__).resolve().parents[1] / "ui/stories"
FINALES = {
    "neighbours": set(),
    "last_post": {"end_open", "end_quiet", "end_bond"},
    "thaw": {"end_north", "end_south", "end_cross"},
}
OUTCOMES = {f"@{story}.{ending}" for story, endings in FINALES.items() for ending in endings}
# Order in which the extra topics appear on a return visit in the Highlands.
SNOW_BELL = {"pine": ["thaw"], "storm": ["thaw"], "chalk": ["last_post"],
             "bellows": ["last_post", "thaw"]}
# Tann's three replies can colour an opening, never the investigation that follows it.
TANN = {
    "last_post": ("washer", "wet", {"buckle": "@neighbours.luck_keep"}),
    "thaw": ("pilot", "cold", {"halves": "@neighbours.luck_half", "pockets": "@neighbours.luck_none"}),
}
POSE_PROPS = {"turned_cuffs": "coat", "frost_hook": "lantern"}
MAPS = {f"out{x}{y}.odm" for x in "abcde" for y in "123"}
WEATHER = {"rain", "snow", "fog", "dust", "thunder", "aurora", "rainbow", "eclipse", "dawn", "nightsky"}
FOLEY = {"dip", "wet_coins", "dry_coins", "jar_rain", "breath", "lid", "brass_tap",
         "heel", "cord", "hinge", "thaw", "honk"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), f"Repeated key in {list(result)}")
    return result


def tann_greetings(kind, places):
    """Keep each variation adjacent to its original, behind all later stages."""
    if kind not in TANN:
        return {}
    pid, original, variants = TANN[kind]
    openings = [n for n in places[pid]["nodes"] if "when" in n]
    index = [n["id"] for n in openings].index(original)
    alternatives = openings[index - len(variants):index]
    require([n["id"] for n in alternatives] == list(variants), f"{pid} misplaced Tann greeting")
    base = openings[index]

    def action(node):
        return {k: v for k, v in node.items() if k not in {"id", "text", "weather", "when"}}

    for node in alternatives:
        path = f'{pid}.{node["id"]}'
        require(node["when"] == [*base["when"], variants[node["id"]]], f"{path} changed opening conditions")
        require(action(node) == action(base), f"{path} changed a gesture, choice or destination")
        require({"rain", "thunder"} <= node.get("weather", {}).keys(), f"{path} missing weather")
    for lang in ("ru", "en"):
        require(len({n["text"][lang] for n in [base, *alternatives]}) == len(variants) + 1,
                f"{pid} repeated Tann greeting in {lang}")
    return {f"{pid}.{nid}": flag for nid, flag in variants.items()}


def validate(story):
    longest = {}
    labels, checks, flags, leads = set(), set(), set(), set()

    def words(obj, key, limit, path):
        pair = obj[key]
        require(set(pair) == {"en", "ru"}, f"{path} missing translation for {key}")
        for lang, text in pair.items():
            require(isinstance(text, str) and text and text == text.strip() and text.isprintable(),
                    f"{path} invalid text in {key}.{lang}")
            require(bool(re.search("[А-Яа-яЁё]", text)) == (lang == "ru"), f"{path} wrong language")
            require(not re.search("[Α-ω]", text), f"{path} unexpected alphabet")
            require(len(text) <= limit, f"{path} {key}.{lang} {len(text)}/{limit} {text}")
            longest[key] = max(longest.get(key, 0), len(text))

    def names(obj, key, path):
        items = obj.get(key, [])
        require(isinstance(items, list), f"{path} {key} must be an array")
        # Neighbours may read completed investigations. Keep writes and
        # all other conditions within this one resident's own scene.
        local = ([name for name in items if name not in OUTCOMES]
                 if kind == "neighbours" and key == "when" else items)
        if key == "when" and path in readings:
            local = [name for name in items if name != readings[path]]
        pattern = r"!?[a-z][a-z0-9_]*" if key == "when" else r"[a-z][a-z0-9_]*"
        require(all(re.fullmatch(pattern, name) and len(name.lstrip("!")) <= 48 for name in local),
                f"{path} invalid {key}")
        if kind == "neighbours":
            require(all(name.lstrip("!").startswith(path.split(".")[0] + "_") for name in local),
                    f"{path} local scene depends on another room")
        require(len({name.lstrip("!") for name in items}) == len(items), f"{path} conflicting {key}")
        return items

    kind = story["id"]
    require(kind in FINALES, "Unexpected story id")
    words(story, "title", 36, story["id"])
    places = {p["id"]: p for p in story["residents"]}
    require(len(places) == len(story["residents"]), "Duplicate residents")
    readings = tann_greetings(kind, places)
    if kind == "neighbours":
        require(story.get("local") is True, "Local scenes missing the local marker")
        require(len(places) >= 20, "Expected at least twenty independent scenes")
        require(all(p["map"] in MAPS for p in places.values()), "Unexpected local address")
        require(places["luck"]["map"] == "oute3.odm", "Tann missing in the starting region")
        require(all(places[pid]["map"] == "outc1.odm" for pid in SNOW_BELL), "Missing Snow Bell neighbour")
    elif kind == "last_post":
        require(len(places) == len(MAPS), "Expected 15 unique residents")
        require({p["map"] for p in places.values()} == MAPS, "Expected one address per outdoor map")
        require(places["washer"]["map"] == "oute3.odm", "Laundry missing in the starting region")
    else:
        require(len(places) == 6, "Expected six addresses for the evacuation")
        require(places["pilot"]["map"] == "oute3.odm", "Pilot missing in the starting region")
        for place in places.values():
            require(place["map"] in MAPS and place["effect"] in {"north", "south"}, place["id"])
            require("clue" in place, f'Missing prop at {place["id"]}')
        for effect in story["effects"]:
            checks.update(item.lstrip("!") for item in names(effect, "when", kind))
            for side in ("north", "south"):
                require(effect[side] in {"warm", "frost", "dark", "safe", "lost"}, str(effect))
        require(story["effects"][-1]["when"] == [], "Missing effect fallback")
    if kind != "neighbours":
        notes = story["journal"]
        require(notes and notes[-1]["when"] == [], "Missing journal fallback")
        for i, note in enumerate(notes):
            path = f"journal.{i}"
            words(note, "text", 165, path)
            require("when" in note, f"{path} missing condition")
            checks.update(s.lstrip("!") for s in names(note, "when", path))
            labels.add(path)
        for pid, place in places.items():
            words(place, "note", 82, pid)
    conversations = dict(places)
    remarks = set()
    appearances = 0
    looks = 0

    def weather_lines(lines, path):
        require(isinstance(lines, dict) and lines and set(lines) <= WEATHER, f"{path} invalid weather")
        for condition, line in lines.items():
            words(lines, condition, 100, f"{path}.weather")
            for text in line.values():
                require(text not in remarks, f"{path} duplicate weather remark")
                remarks.add(text)

    for pid, source in places.items():
        if "attention" in source:
            require(source["attention"] in {"sound", "lips"}, f"{pid} invalid attention")
        weather = source.get("weather", {})
        weather_lines(weather, pid)
        require(len(weather) >= 2, f"{pid} needs at least two weather lines")
        if source["map"] == "oute3.odm":
            require(set(weather) == WEATHER, f"{pid} missing weather in the starting region")
        if "clue" in source:
            prop = source["clue"]
            require(prop["prop"] in {"coat", "bell", "barrel", "scope", "ledger", "lantern", "ice"},
                    f"{pid} unknown clue prop")
            changes = prop.get("appearance", [])
            require(isinstance(changes, list), f"{pid} appearance must be an array")
            phases = set()
            for i, change in enumerate(changes):
                path = f"{pid}.clue.appearance.{i}"
                phase = change["phase"]
                require(re.fullmatch(r"[a-z][a-z0-9_]{0,47}", phase) and phase not in phases
                        and phase not in POSE_PROPS,
                        f"{path} invalid or duplicate phase")
                phases.add(phase)
                when = names(change, "when", path)
                require(when, f"{path} use the default appearance for a new game")
                checks.update(s.lstrip("!") for s in when)
            appearances += len(changes)
            conversations[pid + ".clue"] = prop
    for pid, place in conversations.items():
        require(re.fullmatch(r"[a-z][a-z0-9_]{0,47}(?:[.]clue)?", pid), f"{pid} invalid resident id")
        words(place, "name", 24, pid)
        require(type(place.get("female", False)) is bool, f"{pid} invalid female")
        nodes = {n["id"] for n in place["nodes"]}
        require(len(nodes) == len(place["nodes"]), f"{pid} duplicate node")
        require(any(n.get("when") == [] for n in place["nodes"]), f"{pid} missing fallback")
        for node in place["nodes"]:
            path = f'{pid}.{node["id"]}'
            require(re.fullmatch(r"[a-z][a-z0-9_]{0,47}", node["id"]), f"{path} invalid node id")
            labels.add(path)
            words(node, "text", 240, path)
            if "weather" in node:
                require("." not in pid and "when" in node, f"{path} weather outside a greeting")
                weather_lines(node["weather"], path)
            if "clue" in place and FINALES[kind].intersection(node.get("when", [])):
                require({"rain", "thunder"} <= node.get("weather", {}).keys(),
                        f"{path} missing ending weather")
            if "gesture" in node:
                require(node["gesture"] in ("palms", "wet_left", "fists", "reveal_left")
                        and "." not in pid and node.get("look") != "counter",
                        f"{path} invalid gesture or speaker out of frame")
            if "foley" in node:
                require("when" not in node and isinstance(node["foley"], str) and node["foley"] in FOLEY,
                        f"{path} invalid action sound")
            if "pose" in node:
                require(pid.endswith(".clue") and "when" not in node and isinstance(node["pose"], str)
                        and POSE_PROPS.get(node["pose"]) == place["prop"], f"{path} invalid temporary clue pose")
            if "look" in node:
                require(node["look"] in {"player", "clue", "away", "counter"}, f"{path} invalid look")
                if node["look"] == "clue":
                    require("clue" in places[pid.partition(".")[0]], f"{path} looks at a missing clue")
                if node["look"] == "counter":
                    require(pid in {"counterfeit", "storm", "swarm"} and "when" not in node,
                            f"{path} has no matching counter object")
                looks += 1
            checks.update(s.lstrip("!") for s in names(node, "when", path))
            choices = node.get("choices", [])
            require(len(choices) <= 3, f"{path} more than three choices")
            for index, choice in enumerate(choices):
                key = f"{path}.{index}"
                labels.add(key)
                words(choice, "say", 36, key)
                checks.update(s.lstrip("!") for s in names(choice, "when", key))
                flags.update(names(choice, "set", key))
                leads.update(names(choice, "leads", key))
                if "next" in choice:
                    require(choice["next"] in nodes, f"{key} broken next")
    if kind == "neighbours":
        require(not leads, "Journal direction in a local scene")
        require(OUTCOMES <= checks, f"Missing local reactions to {OUTCOMES - checks}")
    else:
        require(leads == set(places), f"Incorrect or missing leads {leads ^ set(places)}")
    inputs = flags | (checks & OUTCOMES) | set(readings.values())
    require(checks <= inputs, f"Unset flags {checks - inputs}")
    require(not WEATHER & (checks | flags), "Weather must not gate story progress")
    require({s for s in flags if s.startswith("end_")} == FINALES[kind], "Incorrect ending flags")
    entries = len(story.get("journal", []))
    peak = max(longest.pop(key, 0) for key in WEATHER)
    print(f"{len(places)} addresses, {len(labels) - entries} nodes and replies, "
          f"{entries} journal entries, {appearances} prop changes, {looks} looks, "
          f"{len(remarks) // 2} weather lines. "
          f"Max characters {longest}, weather {peak}")
    return places, labels, {name: 1 << i for i, name in enumerate(sorted(inputs))}


def explore(story, places, unseen, bit):
    kind = story["id"]
    finales = FINALES[kind]
    thaw = kind == "thaw"
    unseen_phases = set()

    def matches(entry, state):
        return all(bool(state & bit[item.lstrip("!")]) != item.startswith("!")
                   for item in entry.get("when", []))

    def compile_visit(pid, place):
        nodes = {n["id"]: n for n in place["nodes"]}
        changes = place.get("appearance", [])
        unseen_phases.update((pid, change["phase"]) for change in changes)
        # A house can only observe flags in its own conditions. Cache by that
        # projection instead of evaluating the entire dialogue at every visit.
        mask = sum({bit[flag.lstrip("!")] for node in nodes.values()
                    for item in [node, *node.get("choices", [])] for flag in item.get("when", [])})
        mask |= sum({bit[flag.lstrip("!")] for row in changes for flag in row["when"]})

        @lru_cache(None)
        def visit(state):
            answers = set()
            # The first matching appearance wins even after the inspection
            # is over. A broader condition must not hide a later ending.
            for row in changes:
                if matches(row, state):
                    require(state, f"{pid} overrides the initial appearance")
                    unseen_phases.discard((pid, row["phase"]))
                    break

            def step(node, additions, directions, trail):
                nid = node["id"]
                path = f"{pid}.{nid}"
                require((nid, additions) not in trail, f"Conversation loop in {path}")
                unseen.discard(path)
                active = False
                for i, choice in enumerate(node.get("choices", [])):
                    if not matches(choice, state | additions):
                        continue
                    active = True
                    unseen.discard(f"{path}.{i}")
                    change = additions | sum(bit[s] for s in choice.get("set", []))
                    leads = directions | frozenset(choice.get("leads", []))
                    if "next" in choice:
                        step(nodes[choice["next"]], change, leads, trail | {(nid, additions)})
                    else:
                        answers.add((change, leads))
                if not active:
                    # A normal farewell can have extra topics unlocked only
                    # by a choice in another story. It may still be closed.
                    require(all(any(key in OUTCOMES for key in c.get("when", []))
                                for c in node.get("choices", [])), f"All choices disabled at {path}")
                    answers.add((additions, directions))

            entry = next(n for n in nodes.values() if "when" in n and matches(n, state))
            step(entry, 0, frozenset(), set())
            return answers

        return lambda state: visit(state & mask)

    visits = {pid: compile_visit(pid, place) for pid, place in places.items()}
    clues = {pid: compile_visit(pid + ".clue", place["clue"]) for pid, place in places.items()
             if "clue" in place}
    if kind == "neighbours":
        # Each investigation is unfinished or has exactly one ending. Test
        # finishing either before meeting a neighbour or between visits.
        endings = {name: [bit[f"@{name}.{flag}"] for flag in sorted(flags)]
                   for name, flags in FINALES.items() if flags}
        worlds = [sum(states) for states in product(*([0] + group for group in endings.values()))]
        total = 0
        for pid, visit in visits.items():
            nodes = {n["id"]: n for n in places[pid]["nodes"]}
            topics = SNOW_BELL.get(pid, [])
            expected = set(product(*(endings[name] for name in topics)))
            scenes = {}
            choices = visit(0)
            require(len(choices) >= 2, f"{pid} choices do not change the next visit")
            if pid == "luck":
                luck = {bit[flag.split(".")[1]] for _, _, group in TANN.values() for flag in group.values()}
                require(choices == {(key, frozenset()) for key in luck}, "Tann's answers disagree with greetings")
            for world in worlds:
                require(visit(world) == choices, f"{pid} outside story changed the local choices")
                greetings = {"en": set(), "ru": set()}
                for state, _ in choices:
                    require(state, f"{pid} forgot the player's answer")
                    revisit = next(n for n in nodes.values() if "when" in n and matches(n, state | world))
                    require(revisit["when"], f"{pid} starts over on the next visit")
                    for lang, lines in greetings.items():
                        lines.add(revisit["text"][lang])
                    for more, _ in visit(state | world):
                        require(not more, f"{pid} return visit changes a flag")
                    # Both local answers must allow the same optional topic.
                    # Stop at the first investigation without an ending.
                    path = []
                    for name in topics:
                        outcome = world & sum(endings[name])
                        visible = [c for c in revisit.get("choices", []) if matches(c, state | world)]
                        require(len(visible) == int(bool(outcome)), f"{pid} wrong topics for {name}")
                        if not outcome:
                            break
                        path.append(outcome)
                        revisit = nodes[visible[0]["next"]]
                        key = tuple(path)
                        require(scenes.setdefault(key, revisit["id"]) == revisit["id"],
                                f"{pid} inconsistent scene for {name}")
                for lang, lines in greetings.items():
                    require(len(lines) == len(choices), f"{pid} repeated follow-up in {lang}")
            if topics:
                require(expected <= scenes.keys() and len(set(scenes.values())) == len(scenes),
                        f"{pid} missing or reused ending scene")
            total += len(choices)
        require(not unseen, f"Unreachable scenes or choices {sorted(unseen)}")
        print(f"{total} return visits in {len(worlds)} combinations of outcomes, "
              "all nine paired scenes, no shared writes or journal leads")
        return
    # Exercise the alternate openings separately. The exact same choices
    # lead into the same graph, so no external bit belongs in the save walk.
    host, _, readings = TANN[kind]
    for flag in readings.values():
        require(visits[host](bit[flag]) == visits[host](0), f"{host} changed progress after {flag}")
    actions = list(visits.values()) + list(clues.values())
    end = sum(bit[name] for name in finales)
    all_houses = sum(bit[name] for name in places if name not in {"washer", "switch"})
    effects = set()
    # The journal uses the first matching condition, like the room effects.
    # Compile both present and absent checks so that all possible orders of
    # visiting the houses can be checked without re-reading the prose.
    journal = []
    for i, note in enumerate(story["journal"]):
        when = note["when"]
        mask = sum(bit[key.lstrip("!")] for key in when)
        mandatory = sum(bit[key] for key in when if not key.startswith("!"))
        journal.append((mask, mandatory, f"journal.{i}"))

    # Each irreversible change adds at least one bit. Walk this acyclic
    # graph once, propagating every reachable ending back up to each prefix.
    # A branch may end the story but must not silently remove an ending.
    @lru_cache(None)
    def outcomes(state):
        done = state & end
        for mask, mandatory, path in journal:
            if state & mask == mandatory:
                require(mandatory & end == done, f"{path} obscures a final entry")
                unseen.discard(path)
                break
        if thaw:
            response = next(e for e in story["effects"] if matches(e, state))
            world = (response["north"], response["south"])
            effects.add(world)
            if done:
                expected = ("lost" if state & bit["end_south"] else "safe",
                            "lost" if state & bit["end_north"] else "safe")
                require(world == expected, "Final room effects disagree with the rescue")
            else:
                normal = "frost" if state & bit["border"] else "warm"
                expected = ("dark" if state & bit["echo"] else normal,
                            "dark" if state & bit["forger"] else normal)
                require(world == expected, "Lighting no longer follows the two side lamps")
        if done:
            require(done in {bit[s] for s in finales}, "Multiple endings reached together")
            if done == bit["end_cross" if thaw else "end_bond"]:
                require(state & all_houses == all_houses, "Incomplete agreement at the finale")
        reachable = done
        for visit in actions:
            for change, _ in visit(state):
                target = state | change
                if target == state:
                    continue
                require(not done, "Story can restart after an ending")
                reachable |= outcomes(target)
        if not done and reachable != end:
            lost = sorted(name for name in finales if not reachable & bit[name])
            raise ValueError(f"Lost {lost} after {[k for k, v in bit.items() if state & v]}")
        return reachable

    require(outcomes(0) == end, "Unreachable ending")
    require(not unseen_phases, f"Unreachable prop appearances {sorted(unseen_phases)}")
    if thaw:
        require(effects >= {("warm", "warm"), ("frost", "frost"), ("dark", "dark")},
                "Missing lighting transitions")
    require(not unseen, f"Unreachable scenes or choices {sorted(unseen)}")
    print(f"{outcomes.cache_info().currsize} states, all endings available until commitment, "
          "no dead ends or unreachable lines")
    outcomes.cache_clear()

    # Follow only journal leads from the starting house on a single tour.
    # No hidden address may be required to complete the story.
    state, known, visited = 0, {"pilot" if thaw else "washer"}, set()
    while known - visited:
        pid = min(known - visited)
        if thaw and pid == "switch":
            visited.add(pid)
            continue
        if pid in clues:
            clue, leads = max(clues[pid](state), key=lambda pair: pair[0])
            state |= clue
            known.update(leads)
        advancing = [(c, d) for c, d in visits[pid](state) if c & ~state]
        require(advancing, f"No progress at {pid}")
        change, leads = max(advancing, key=lambda pair: len(pair[1]))
        state |= change
        known.update(leads)
        visited.add(pid)
    require(visited == set(places), f"Missing directions to {set(places) - visited}")
    if thaw:
        change, _ = max(visits["switch"](state), key=lambda pair: pair[0])
        state |= change
        last = clues["switch"]
    else:
        last = visits["washer"]
    endings = {delta & end for delta, _ in last(state)}
    require(all(bit[s] in endings for s in finales), "Missing finale on the single-visit route")
    print(f"All {len(places)} addresses and all three finales available by following journal leads once")


def main(path):
    story = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)
    print(path.name)
    explore(story, *validate(story))


if __name__ == "__main__":
    try:
        if len(sys.argv) > 1:
            main(Path(sys.argv[1]))
        else:
            for name in FINALES:
                main(STORIES / f"{name}.json")
    except (ValueError, KeyError, TypeError, OSError) as error:
        sys.exit(str(error))
