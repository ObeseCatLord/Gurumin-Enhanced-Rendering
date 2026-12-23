#!/usr/bin/env python3
"""Copy the PSP Outfits mod's game files into mod\\PSP Outfits\\ of a game folder.

The mod's d3d9.dll does the PSP Outfits dinput8.dll's work itself, so only the
outfit files are needed: the models (3ddata) and voices (wav). Nothing in the
game's own folders is changed; the dinput8.dll is left out (and the game
folder's copy is reported, not removed).

The voices go in mod\\PSP Outfits\\PSP Voices English\\ or PSP Voices Japanese\\,
by the download's name (ENG or JP) or --voices. Copy both downloads to have
both in one mod with --also. The default follows the game's voice language.

The download's map.itm (the game's whole script) is left out too: a copy in
mod\\ would replace the game folder's map.itm, which may be a newer script
(Script Fixes, or one that already has the PSP closet). Pass --with-map to
copy it anyway, for a game folder whose map.itm is still the original.

  python tools/psp_outfits_to_mod.py Gurumin_PSP_Outfits_ENG.zip "C:/.../Gurumin"
  python tools/psp_outfits_to_mod.py <extracted folder> <game folder> --voices japanese
"""
import argparse
import shutil
import sys
import zipfile
from pathlib import Path, PurePosixPath

TARGET = Path('mod') / 'PSP Outfits'
# Files the game reads: models, textures, sounds, scripts and tables.
GAME_SUFFIXES = {'.it3', '.iti', '.itm', '.de2'}


SCRIPT_NAME = 'map.itm'
VOICE_FOLDERS = {'english': 'PSP Voices English', 'japanese': 'PSP Voices Japanese'}
GAME_FOLDERS = {'3ddata', 'wav', 'bin', 'bgm'}


def wanted(name):
    return PurePosixPath(name).suffix.lower() in GAME_SUFFIXES


def is_script(name):
    return PurePosixPath(name.replace('\\', '/')).name.lower() == SCRIPT_NAME


def plan_from_zip(source):
    with zipfile.ZipFile(source) as archive:
        return [(info.filename, info.filename) for info in archive.infolist()
                if not info.is_dir() and wanted(info.filename)]


def plan_from_folder(source):
    return [(str(path), path.relative_to(source).as_posix())
            for path in sorted(source.rglob('*')) if path.is_file() and wanted(path.name)]


def voices_language(source):
    """english or japanese from a download named like "... ENG.zip" or "... JP", else None."""
    words = source.stem.replace('_', ' ').replace('-', ' ').lower().split()
    if 'eng' in words or 'english' in words:
        return 'english'
    if 'jp' in words or 'jpn' in words or 'japanese' in words:
        return 'japanese'
    return None


def without_download_folder(names):
    """Drops a top folder that every file shares (the zip's "Gurumin PSP Outfits ENG/")."""
    tops = {PurePosixPath(name).parts[0] for name in names if len(PurePosixPath(name).parts) > 1}
    if len(tops) != 1 or any(len(PurePosixPath(name).parts) < 2 for name in names):
        return lambda name: name
    top = tops.pop()
    if top.lower() in GAME_FOLDERS:
        return lambda name: name
    return lambda name: PurePosixPath(*PurePosixPath(name).parts[1:]).as_posix()


def safe_relative(name):
    """The path inside the target folder, or None for names that leave it."""
    if name.startswith(('/', chr(92))):
        return None
    parts = [p for p in PurePosixPath(name.replace('\\', '/')).parts if p not in ('', '.')]
    if not parts or any(p == '..' or ':' in p for p in parts):
        return None
    return Path(*parts)


def copy_outfits(source, game, with_map=False, voices=None, *, voices_only=False):
    source, game = Path(source), Path(game)
    if not any((game / name).is_file() for name in ('game.exe', 'gurumin.exe')):
        raise SystemExit(f'{game} has no game.exe or gurumin.exe; give the Gurumin game folder')
    target = game / TARGET
    is_zip = source.is_file() and zipfile.is_zipfile(source)
    if not is_zip and not source.is_dir():
        raise SystemExit(f'{source} is neither a zip file nor a folder')
    plan = plan_from_zip(source) if is_zip else plan_from_folder(source)
    if not plan:
        raise SystemExit(f'{source} has no game files (.it3, .iti, .itm, .de2)')
    voices = voices or voices_language(source)
    if voices is None:
        print('The voices go in mod\\PSP Outfits\\wav: the language is not in the download\'s name '
              '(ENG or JP); use --voices english or --voices japanese to put them in a voice folder.')
    inside = without_download_folder([name.replace('\\', '/') for _, name in plan])
    copied = 0
    script_left_out = False
    archive = zipfile.ZipFile(source) if is_zip else None
    try:
        for origin, name in plan:
            relative = safe_relative(inside(name.replace('\\', '/')))
            if relative is None:
                print(f'skipped {name}: outside the folder')
                continue
            if voices_only and relative.parts[0].lower() != 'wav':
                continue
            if is_script(name) and not with_map:
                script_left_out = True
                continue
            if voices and relative.parts[0].lower() == 'wav':
                relative = Path(VOICE_FOLDERS[voices]) / relative
            destination = target / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            if archive:
                with archive.open(origin) as data, open(destination, 'wb') as out:
                    shutil.copyfileobj(data, out)
            else:
                shutil.copyfile(origin, destination)
            copied += 1
    finally:
        if archive:
            archive.close()
    print(f'{copied} file(s) copied to {target}' +
          (f' (voices in {VOICE_FOLDERS[voices]})' if voices else ''))
    if script_left_out:
        print(f'{SCRIPT_NAME} was left out, so the game folder\'s bin\\{SCRIPT_NAME} stays in use. '
              'Run again with --with-map if that is still the original game script.')
    if (game / 'dinput8.dll').exists():
        print('dinput8.dll is still in the game folder. With it, the PSP Outfits mod does the '
              'outfits\' work; without it, Gurumin Enhanced Rendering does. Both work.')
    return copied


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('source', help='the PSP Outfits zip, or the folder it was extracted to')
    parser.add_argument('game', help='the Gurumin game folder (with game.exe or gurumin.exe)')
    parser.add_argument('--with-map', action='store_true',
                        help=f"also copy the download's {SCRIPT_NAME} (replaces the game's script)")
    parser.add_argument('--voices', choices=sorted(VOICE_FOLDERS),
                        help='the voices\' language, when the download\'s name does not say')
    parser.add_argument('--also', type=Path, help='second download with the other voice language')
    args = parser.parse_args(argv)
    if args.also:
        first = args.voices or voices_language(Path(args.source))
        second = voices_language(args.also)
        if not first or not second or first == second:
            parser.error('--also needs one ENG and one JP download')
    copy_outfits(args.source, args.game, args.with_map, args.voices)
    if args.also:
        copy_outfits(args.also, args.game, voices=second, voices_only=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
