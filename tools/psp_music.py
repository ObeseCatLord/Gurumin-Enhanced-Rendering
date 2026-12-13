"""Makes a music pack of the three tracks only the PSP game ships.

bgm16, bgm19 (the scrapped Potato Ruins boss) and bgm37 are on the PSP disc
(PSP_GAME/USRDIR/bgm/*.at3) but not in the PC game. This takes them from your
own PSP disc image with 7-Zip, converts them to FLAC with ffmpeg and tags each
with the loop points of its row in the PC game's track table, so the sound test
(Sound Settings > Music) lists them.

    python tools/psp_music.py "Gurumin (USA).iso" "<game folder>\\mod\\PSP Music"

The files come from your disc: keep them to yourself.
"""
import os
import shutil
import subprocess
import sys
import tempfile

# Track name -> (loop start, loop end) in samples, from #BGMTable in bin\map.txt.
PSP_TRACKS = {
    "bgm16": (339730, 4102930),
    "bgm19": (1080386, 8489386),
    "bgm37": (130504, 4682835),
}


def find_tool(name, fallbacks):
    found = shutil.which(name)
    if found:
        return found
    for path in fallbacks:
        if os.path.isfile(path):
            return path
    sys.exit(f"{name} was not found; install it or put it on PATH")


def extract_tracks(seven_zip, iso, folder):
    members = [f"PSP_GAME/USRDIR/bgm/{name}.at3" for name in PSP_TRACKS]
    subprocess.run([seven_zip, "e", "-y", f"-o{folder}", iso, *members],
                   check=True, stdout=subprocess.DEVNULL)


def convert_track(ffmpeg, source, target, loop):
    start, end = loop
    subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", source,
                    "-metadata", f"LOOPSTART={start}", "-metadata", f"LOOPEND={end}",
                    "-c:a", "flac", "-sample_fmt", "s16", target], check=True)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    iso, output = sys.argv[1], sys.argv[2]
    seven_zip = find_tool("7z", [r"C:\Program Files\7-Zip\7z.exe", r"C:\Program Files (x86)\7-Zip\7z.exe"])
    ffmpeg = find_tool("ffmpeg", [])
    os.makedirs(output, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as work:
        extract_tracks(seven_zip, iso, work)
        for name, loop in PSP_TRACKS.items():
            source = os.path.join(work, f"{name}.at3")
            if not os.path.isfile(source):
                sys.exit(f"{name}.at3 is not on this disc image")
            target = os.path.join(output, f"{name}.flac")
            convert_track(ffmpeg, source, target, loop)
            print(f"{target} (loop {loop[0]} to {loop[1]})")


if __name__ == "__main__":
    main()
