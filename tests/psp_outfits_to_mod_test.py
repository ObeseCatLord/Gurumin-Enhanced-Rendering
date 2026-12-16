#!/usr/bin/env python3
"""psp_outfits_to_mod.py copies only game files, only into mod\\PSP Outfits."""
import importlib.util
import tempfile
import unittest
import zipfile
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('psp_outfits_to_mod', ROOT / 'tools/psp_outfits_to_mod.py')
tool = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tool)


class PspOutfitsToModTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.game = self.root / 'game'
        self.game.mkdir()
        (self.game / 'game.exe').write_bytes(b'MZ')

    def tearDown(self):
        self.temp.cleanup()

    def run_tool(self, source, with_map=False, voices=None):
        with redirect_stdout(StringIO()) as out:
            count = tool.copy_outfits(source, self.game, with_map, voices)
        return count, out.getvalue()

    def test_bilingual_mod(self):
        eng, jp = (self.root / f'PSP {lang}.zip' for lang in ('ENG', 'JP'))
        for path in (eng, jp):
            with zipfile.ZipFile(path, 'w') as archive:
                for file in ('3ddata/model.it3', 'wav/line.itm', 'bin/map.itm', 'dinput8.dll'):
                    archive.writestr(f'{path.stem}/{file}', path.stem)
        with redirect_stdout(StringIO()):
            tool.main([str(eng), str(self.game), '--also', str(jp), '--with-map'])
        target = self.game / tool.TARGET
        files = {p.relative_to(target).as_posix(): p.read_text()
                 for p in target.rglob('*') if p.is_file()}
        self.assertEqual(files, {'3ddata/model.it3': 'PSP ENG', 'bin/map.itm': 'PSP ENG',
                                 'PSP Voices English/wav/line.itm': 'PSP ENG',
                                 'PSP Voices Japanese/wav/line.itm': 'PSP JP'})
        self.assertIsNone(tool.safe_relative('/escape.itm'))

    def test_zip(self):
        source = self.root / 'psp.zip'
        with zipfile.ZipFile(source, 'w') as archive:
            archive.writestr('3ddata/char02b13.it3', b'model')
            archive.writestr('wav/pspv1331.itm', b'voice')
            archive.writestr('dinput8.dll', b'dll')
            archive.writestr('readme.txt', b'text')
            archive.writestr('../evil.itm', b'x')
        count, out = self.run_tool(source)
        target = self.game / 'mod' / 'PSP Outfits'
        self.assertEqual(count, 2)
        self.assertEqual((target / '3ddata' / 'char02b13.it3').read_bytes(), b'model')
        self.assertTrue((target / 'wav' / 'pspv1331.itm').is_file())
        self.assertFalse((target / 'dinput8.dll').exists())
        self.assertFalse((self.game / 'mod' / 'evil.itm').exists())
        self.assertIn('outside the folder', out)

    def test_folder_and_dll_note(self):
        source = self.root / 'extracted'
        (source / '3ddata').mkdir(parents=True)
        (source / '3ddata' / 'spscop2.it3').write_bytes(b'sword')
        (self.game / 'dinput8.dll').write_bytes(b'dll')
        count, out = self.run_tool(source)
        self.assertEqual(count, 1)
        self.assertIn('dinput8.dll is still in the game folder', out)
        self.assertTrue((self.game / 'dinput8.dll').exists())

    def script_zip(self):
        source = self.root / 'psp.zip'
        with zipfile.ZipFile(source, 'w') as archive:
            archive.writestr('Gurumin PSP Outfits/3ddata/char02b13.it3', b'model')
            archive.writestr('Gurumin PSP Outfits/bin/map.itm', b'script')
        return source

    def test_map_left_out(self):
        count, out = self.run_tool(self.script_zip())
        self.assertEqual(count, 1)
        self.assertEqual(list((self.game / 'mod').rglob('map.itm')), [])
        self.assertIn('--with-map', out)

    def test_map_with_option(self):
        count, out = self.run_tool(self.script_zip(), with_map=True)
        self.assertEqual(count, 2)
        self.assertEqual(len(list((self.game / 'mod').rglob('map.itm'))), 1)
        self.assertNotIn('left out', out)

    def test_voices_by_download_name(self):
        for name, folder in (('Gurumin PSP Outfits ENG', 'PSP Voices English'),
                             ('Gurumin PSP Outfits JP', 'PSP Voices Japanese')):
            source = self.root / f'{name}.zip'
            with zipfile.ZipFile(source, 'w') as archive:
                archive.writestr(f'{name}/3ddata/char02b13.it3', b'model')
                archive.writestr(f'{name}/wav/pspv1331.itm', name.encode())
            self.run_tool(source)
            target = self.game / 'mod' / 'PSP Outfits'
            self.assertEqual((target / folder / 'wav' / 'pspv1331.itm').read_bytes(), name.encode())
            self.assertTrue((target / '3ddata' / 'char02b13.it3').is_file())
        self.assertFalse((self.game / 'mod' / 'PSP Outfits' / 'wav').exists())

    def test_voices_option(self):
        source = self.root / 'extracted'
        (source / 'wav').mkdir(parents=True)
        (source / 'wav' / 'pspv1331.itm').write_bytes(b'voice')
        self.run_tool(source, voices='japanese')
        self.assertTrue((self.game / 'mod' / 'PSP Outfits' / 'PSP Voices Japanese' / 'wav' /
                         'pspv1331.itm').is_file())

    def test_refuses_without_game(self):
        source = self.root / 'psp.zip'
        with zipfile.ZipFile(source, 'w') as archive:
            archive.writestr('3ddata/char02b13.it3', b'model')
        with self.assertRaises(SystemExit):
            tool.copy_outfits(source, self.root)


if __name__ == '__main__':
    unittest.main()
