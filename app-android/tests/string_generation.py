# SPDX-FileCopyrightText: 2026 Davide De Rosa
# SPDX-License-Identifier: GPL-3.0

import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    'generator', Path(__file__).resolve().parents[1] / 'scripts/import-apple-strings.py')
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class StringGenerationTests(unittest.TestCase):
    def test_parser(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'Localizable.strings'
            path.write_text(r'/* comment */ "key" /* inline */ = "a\n\t\"\\\U00E9"; // end', encoding='utf-8')
            self.assertEqual(generator.read_strings(path), {'key': 'a\n\t"\\é'})
            for invalid in ('"key" = "a"; "key" = "b";', '"key" = "value"',
                            '/* unclosed', r'"key" = "\Uxyz";', '"key" = "unterminated'):
                path.write_text(invalid, encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'Localizable.strings:'):
                    generator.read_strings(path)

    def test_placeholders_and_escaping(self):
        value = '%@ %02ld %.2f %% %X %s %1$s %'
        self.assertEqual(generator.convert_placeholders(value),
                         '%1$s %2$02d %3$.2f %% %4$X %5$s %1$s %')
        self.assertEqual(generator.placeholder_signature(value), ['s', 'd', 'f', 'X', 's'])
        self.assertEqual(generator.android_escape('\n\r\t\\\'"&<>'), r'\n\r\t\\\'\"&amp;&lt;&gt;')

    def test_locale_directories(self):
        for locale, expected in [('en', 'values'), ('it', 'values-it'),
                                 ('pt-BR', 'values-pt-rBR'), ('zh-Hans', 'values-b+zh+Hans'),
                                 ('zh-Hans-CN', 'values-b+zh+Hans+CN')]:
            self.assertEqual(generator.android_values_dir(locale), expected)

    def test_catalog_validation_and_output(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            english = root / 'en.lproj/Localizable.strings'
            french = root / 'fr.lproj/Localizable.strings'
            for path in (english, french):
                path.parent.mkdir()
            english.write_text('"hello.world" = "Hello %@"; "android.optional" = "Optional";', encoding='utf-8')
            french.write_text('"hello.world" = "Bonjour %@";', encoding='utf-8')
            output = root / 'output'
            generator.generate(root, output)
            translated = (output / 'values-fr/localizable.xml').read_text(encoding='utf-8')
            self.assertIn('<string name="hello_world">Bonjour %1$s</string>', translated)
            self.assertNotIn('android_optional', translated)
            for invalid in ('', '"hello.world" = "%@"; "unknown" = "x";', '"hello.world" = "%d";'):
                french.write_text(invalid, encoding='utf-8')
                with self.assertRaises(ValueError):
                    generator.generate(root, output)
            english.write_text('"hello.world" = "a"; "hello-world" = "b";', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'collision'):
                generator.generate(root, output)


if __name__ == '__main__':
    unittest.main()
