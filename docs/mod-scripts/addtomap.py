"""Puts a Lua script into a map file, so that the map runs it without a mod.

    python addtomap.py hill.lua mymap.map

Running it again replaces the script. The old map stays beside the new one, with .bak added
to its name.
"""

import base64
import hashlib
import pathlib
import re
import sys

STRING = re.compile(rb"""(["'])(?:\\.|(?!\1)[^\\\r\n])*\1""", re.DOTALL)
LONG = re.compile(rb"\[(=*)\[.*?\]\1\]", re.DOTALL)
LONG_COMMENT = re.compile(rb"--\[(=*)\[.*?\]\1\]", re.DOTALL)
COMMENT = re.compile(rb"--[^\r\n]*")
NAME = re.compile(rb"[a-z0-9._-]{1,60}\.lua")
SECTION = re.compile(rb"\s*\[([^\]]*)\]")


def fail(message):
    sys.exit("addtomap: " + message)


def map_lines(source):
    """Returns the script's lines as a map can hold them.

    A map file cuts every line off at a semicolon and drops the spaces around it.
    """
    source = source.removeprefix(b"\xef\xbb\xbf").replace(b"\r\n", b"\n")
    result = bytearray()
    place = 0
    while place < len(source):
        line = source.count(b"\n", 0, place) + 1
        if match := LONG_COMMENT.match(source, place):
            result += b" " + b"\n" * match[0].count(b"\n")
        elif match := COMMENT.match(source, place):
            result += match[0].replace(b";", b",")
        elif match := LONG.match(source, place):
            if b"\n" in match[0] or b";" in match[0]:
                fail(f"line {line}: write a [[text]] with several lines or a semicolon as a \"text\"")
            result += match[0]
        elif match := STRING.match(source, place):
            if b"\n" in match[0]:
                fail(f"line {line}: a text can't go on in the next line; use \\n")
            result += match[0].replace(b";", b"\\059")
        else:
            result += b" " if source[place] == ord(";") else source[place : place + 1]
            place += 1
            continue
        place = match.end()
    return [line.strip() for line in bytes(result).split(b"\n")]


def without_section(lines, name):
    kept = []
    inside = False
    for line in lines:
        if match := SECTION.match(line):
            inside = match[1] == name
        if not inside:
            kept.append(line)
    return kept


def add(script, map_file):
    name = script.name.lower().encode("ascii", "replace")
    if not NAME.fullmatch(name):
        fail(f"{script.name}: use only letters, digits, -, _ and . in the script's name, and end it in .lua")
    old = map_file.read_bytes()
    lines = [line.rstrip(b"\r") for line in old.split(b"\n")]
    if not any(SECTION.match(line) and SECTION.match(line)[1] == b"Map" for line in lines):
        fail(f"{map_file.name} is not a map file")

    lines = without_section(without_section(lines, name), b"Digest")
    while lines and not lines[-1].strip():
        lines.pop()

    requests = []
    inside = False
    for line in lines:
        if match := SECTION.match(line):
            inside = match[1] == b"MapScripts"
        elif inside and b"=" in line:
            requests.append(line.split(b";")[0].partition(b"=")[2].strip().lower())
    lines = without_section(lines, b"MapScripts")
    if name not in requests:
        requests.append(name)
    lines += [b"", b"[MapScripts]"] + [b"%d=%s" % entry for entry in enumerate(requests)]

    lines += [b"", b"[" + name + b"]"]
    lines += [b"%d=%s" % (number, line) for number, line in enumerate(map_lines(script.read_bytes()), 1) if line]

    # The game takes a player's own copy of a map for the host's when the name, the size and
    # this value are the same.
    digest = base64.b64encode(hashlib.sha1(b"\n".join(lines)).digest())
    lines += [b"", b"[Digest]", b"1=" + digest, b""]

    map_file.with_name(map_file.name + ".bak").write_bytes(old)
    map_file.write_bytes(b"\r\n".join(lines))
    print(f"{map_file.name} now holds {name.decode()}.")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    script, map_file = map(pathlib.Path, sys.argv[1:])
    for file in (script, map_file):
        if not file.is_file():
            fail(f"{file} does not exist")
    add(script, map_file)
