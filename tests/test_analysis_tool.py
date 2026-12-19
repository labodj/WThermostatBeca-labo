import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
import native_support as native
from native_support import ROOT
import sys
from unittest.mock import patch


spec = importlib.util.spec_from_file_location("firmware_check", ROOT / "pio/check.py")
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


spec = importlib.util.spec_from_file_location('cross_analysis', ROOT / 'pio/analyze.py')
analysis = importlib.util.module_from_spec(spec)
with patch.dict(sys.modules, {'check': checker}):
    spec.loader.exec_module(analysis)


class AnalysisToolTests(unittest.TestCase):
    def test_native_asserts_remain_active_with_release_compiler_flags(self):
        cxx = os.environ.get("CXX", "g++")
        with patch.dict(os.environ, {"CXX": cxx + " -DNDEBUG"}):
            native.NativeTests().compile_run(r'''
#include <cassert>
int main() {
    bool called = false;
    assert((called = true));
    return called ? 0 : 1;
}
''', "native_asserts")

    def test_default_print_stops_at_first_rejected_byte(self):
        native.NativeTests().compile_run(r'''
#include "Stream.h"
struct Sink : Print {
    unsigned attempts = 0;
    size_t write(uint8_t) override { return ++attempts == 2 ? 0 : 1; }
};
int main() {
    Sink sink;
    Print& output = sink;
    const uint8_t bytes[] = {1, 2, 3};
    assert(output.write(bytes, 0) == 0 && sink.attempts == 0);
    assert(output.write(bytes, sizeof(bytes)) == 1 && sink.attempts == 2);
    assert(output.write(bytes, sizeof(bytes)) == 3 && sink.attempts == 5);
}
''', "native_print")

    def test_overlay_does_not_modify_sdk_and_checks_its_assumption(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            sdk = directory / "sdk.h"
            text = "prefix\npgm_read_dword_with_offset(addr + 4, u.i[1]);\nsuffix\n"
            sdk.write_text(text)
            overlay = checker.make_overlay(sdk, directory)
            self.assertEqual(text, sdk.read_text())
            mapping = json.loads(overlay.read_text())["roots"][0]
            self.assertEqual(str(sdk), mapping["name"])
            patched = Path(mapping["external-contents"]).read_text()
            self.assertIn("static_cast<const char*>(addr) + 4", patched)
            self.assertEqual(text.splitlines()[0], patched.splitlines()[0])
            sdk.write_text("new SDK without that extension")
            with self.assertRaises(ValueError):
                checker.make_overlay(sdk, directory)

    def test_parser_errors_cannot_pass_even_if_platformio_returns_zero(self):
        self.assertFalse(checker.check_failed(0, "analysis complete"))
        self.assertTrue(checker.check_failed(0, "error [clang-diagnostic-error]\nPASSED"))
        self.assertTrue(checker.check_failed(1, "failed"))

    def test_model_and_macro_arguments_preserve_values(self):
        self.assertEqual(['-UFOO', '-DFOO=1', '-UF', '-DF(x)=x + 1', '-UEMPTY', '-DEMPTY='],
                         analysis.builtin_flags('#define FOO 1\n#define F(x) x + 1\n#define EMPTY\n'))
        self.assertIn('-mlong-double-64', analysis.MODEL)
        self.assertIn('-malign-double', analysis.MODEL)
        for failure in ['syntaxError', 'unknownMacro', 'missingIncludeSystem', 'internalError']:
            self.assertFalse(analysis.cppcheck_complete(f'<results><errors><error id="{failure}"/></errors></results>'))
        # Findings stay in the raw report; completion and findings are separate.
        self.assertTrue(analysis.cppcheck_complete('<results><errors><error id="uninitvar"/></errors></results>'))

    def test_incomplete_cppcheck_reports(self):
        self.assertTrue(analysis.cppcheck_complete('<results version="2"><errors/></results>'))
        for text in ('', '<results/>', '<results><errors>', '<other><errors/></other>',
                     '<results><errors><error/></errors></results>',
                     '<results><errors><error id="missingFile"/></errors></results>',
                     '<results><errors><error id="directiveAsMacroParameter"/></errors></results>',
                     '<results><errors><error id="checkersReport" '
                     'msg="Active checkers: There was critical errors"/></errors></results>',
                     '<results><errors><error id="includeNestedTooDeeply"/></errors></results>'):
            with self.subTest(report=text):
                self.assertFalse(analysis.cppcheck_complete(text))

    def test_selected_tool_does_not_require_other_analyzers(self):
        metadata = {'wthermostat': {'cxx_path': '/xtensa/bin/g++', 'cxx_flags': ['-Os'],
                                    'includes': {'build': [], 'toolchain': []}, 'defines': []}}
        with (tempfile.TemporaryDirectory() as temp,
              patch.object(analysis, 'ROOT', Path(temp)),
              patch.object(sys, 'argv', ['analyze.py', '-e', 'wthermostat', '--tool', 'gcc']),
              patch.object(analysis.subprocess, 'run'),
              patch.object(analysis.subprocess, 'check_output',
                           side_effect=[json.dumps(metadata), '#define ESP8266 1', 'Xtensa GCC']) as output,
              patch.object(analysis, 'run', return_value=0) as run):
            self.assertEqual(0, analysis.main())
            command, log = run.call_args.args
            self.assertEqual(['/xtensa/bin/g++', '--version'], output.call_args.args[0])
            self.assertEqual(Path(temp) / 'build_output/validation/static/wthermostat/gcc.json', log)
            self.assertIn('-Os', command)
            self.assertNotIn('-fstack-usage', command)

    def test_strict_analysis_uses_target_and_isolates_reports(self):
        metadata = {'wthermostat-debug': {'cxx_path': '/xtensa/bin/g++', 'cxx_flags': ['-Os'],
                                         'includes': {'build': [], 'toolchain': []}, 'defines': ['DEBUG=1']}}
        with (tempfile.TemporaryDirectory() as temp,
              patch.object(analysis, 'ROOT', Path(temp)),
              patch.object(sys, 'argv', ['analyze.py', '-e', 'wthermostat-debug', '--strict']),
              patch.object(analysis.subprocess, 'run'),
              patch.object(analysis.subprocess, 'check_output',
                           side_effect=[json.dumps(metadata), '#define ESP8266 1', *['version'] * 4]),
              patch.object(analysis, 'make_overlay', return_value=Path(temp) / 'overlay.json'),
              patch.object(analysis, 'run', return_value=0) as run):
            out = Path(temp) / 'build_output/validation/static/wthermostat-debug/strict'
            out.mkdir(parents=True)
            (out / 'clang-tidy.log').write_text('')
            (out / 'cppcheck.xml').write_text('<?xml version="1.0"?><results><errors/></results>')
            self.assertEqual(0, analysis.main())
            commands = {log.name: command for command, log in (c.args for c in run.call_args_list)}
            self.assertTrue(all(c.args[1].parent == out for c in run.call_args_list))
            self.assertIn('-Weverything', commands['clang-frontend.log'])
            self.assertIn('--analyze', commands['clang-paths.log'])
            self.assertIn('-analyzer-output=text', commands['clang-paths.log'])
            self.assertIn('-fstack-usage', commands['gcc.json'])
            self.assertIn('--safety', commands['cppcheck.xml'])
            self.assertIn('--max-ctu-depth=10', commands['cppcheck.xml'])
            self.assertIn('--project=' + str(out / 'strict.cppcheck'), commands['cppcheck.xml'])
            self.assertIn('<safe-checks>', (out / 'strict.cppcheck').read_text())
            database = json.loads((out / 'compile_commands.json').read_text())
            for args in [database[0]['arguments'], commands['gcc.json'], commands['clang-paths.log'],
                         commands['clang-tidy.log'], commands['clang-frontend.log']]:
                self.assertIn('-DDEBUG=1', args)
            self.assertIn('-DESP8266=1', database[0]['arguments'])

    def test_override_extraction_preserves_body(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'method.h'
            path.write_text('virtual const char* value() override { return "override"; }')
            self.assertEqual('virtual const char* value()  { return "override"; }', native.method(path, 'value'))

    def test_cpp_flags_do_not_change_c_flags(self):
        import runpy
        class Environment(dict):
            def AppendUnique(self, **items):
                for key, values in items.items():
                    self.setdefault(key, []).extend(v for v in values if v not in self.get(key, []))
            def Replace(self, **items):
                self.update(items)
        env = Environment(CCFLAGS=['-Os'], CXXFLAGS=['-fno-rtti'], LINKFLAGS=['-u', '_printf_float', '-Os'])
        runpy.run_path(str(ROOT / 'pio/strip-floats.py'), init_globals={'env': env, 'Import': lambda *_: None})
        self.assertEqual(['-Os'], env['CCFLAGS'])
        self.assertEqual(['-fno-rtti', '-fno-threadsafe-statics', '-fno-use-cxa-atexit'], env['CXXFLAGS'])
        self.assertEqual(['-Os'], env['LINKFLAGS'])
