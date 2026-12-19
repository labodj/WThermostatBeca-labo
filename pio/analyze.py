"""Cross-check the application TU with current host analyzers and target GCC.

Reports retain all findings, including third-party headers. A successful exit
means analysis completed; findings still require review, not blanket suppression.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

from check import make_overlay

ROOT = Path(__file__).resolve().parents[1]
MODEL = ['-m32', '-funsigned-char', '-fshort-wchar', '-mlong-double-64',
         '-malign-double', '-std=gnu++17', '-fno-exceptions', '-fno-rtti']
CHECKS = '-*,clang-analyzer-*,bugprone-*,cert-*,performance-*,portability-*'
STRICT_CHECKS = '*,-clang-analyzer-optin.taint.*,-clang-analyzer-security.insecureAPI.*'
STRICT_GCC = """
-Wpedantic -Wshadow=global -Wcast-qual -Wold-style-cast -Woverloaded-virtual
-Wswitch-enum -Wswitch-default -Wformat-signedness -Wstrict-aliasing=3
-Wstringop-overflow=4 -Wstringop-truncation -Wstring-compare -Wstrict-overflow=5
-Waddress-of-packed-member -Walloc-zero -Walloca -Wvla -Wfloat-equal -Wdouble-promotion
-Wnon-virtual-dtor -Wunused-macros -Wmissing-declarations -Wredundant-decls
-Wsuggest-final-types -Wsuggest-final-methods -Wsuggest-override -Wuseless-cast
-Wzero-as-null-pointer-constant -Wextra-semi -Wplacement-new=2 -Wclass-memaccess
-Wconditionally-supported -Wnoexcept -Wstack-usage=384 -Wframe-larger-than=384
-Wpadded -Wpacked -Wmissing-include-dirs -fstack-usage
""".split()
ABI = '''static_assert(sizeof(void*)==4 && sizeof(int)==4 && sizeof(long)==4);
static_assert(sizeof(long long)==8 && sizeof(float)==4 && sizeof(double)==8);
static_assert(sizeof(long double)==8 && sizeof(wchar_t)==2 && char(-1)>0);
static_assert(alignof(double)==8 && alignof(long long)==8 && alignof(long double)==8);
'''


def builtin_flags(text):
    flags = []
    for line in text.splitlines():
        if not line.startswith('#define '):
            continue
        name, _, value = line[8:].partition(' ')
        flags.extend(['-U' + name.split('(')[0], '-D' + name + '=' + value])
    return flags


def cppcheck_complete(text):
    try:
        root = ET.fromstring(text)
    except ET.ParseError:
        return False
    errors = root.find('errors')
    if root.tag != 'results' or errors is None:
        return False
    incomplete = {'syntaxError', 'internalError', 'unknownMacro', 'preprocessorErrorDirective',
                  'missingInclude', 'missingIncludeSystem', 'missingFile', 'includeNestedTooDeeply',
                  'directiveAsMacroParameter'}
    for error in errors:
        rule = error.get('id')
        if error.tag != 'error' or not rule or rule in incomplete:
            return False
        # A new parser diagnostic may only be recognizable by the final summary.
        if rule == 'checkersReport' and 'critical error' in error.get('msg', '').lower():
            return False
    return True


def cppcheck_options(database, strict):
    if not strict:
        return ['--project=' + str(database), '--max-ctu-depth=4']
    # Keep the actual build defines. The safe checks also explore arguments
    # outside the preconditions enforced by callers, so review their paths.
    project = database.with_name('strict.cppcheck')
    project.write_text(f"""<project version="1">
  <importproject>{database.name}</importproject>
  <check-level-exhaustive/>
  <max-template-recursion>200</max-template-recursion>
  <safe-checks>
    <class-public/><external-functions/><internal-functions/><external-variables/>
  </safe-checks>
</project>
""")
    return ['--project=' + str(project), '--safety', '--max-ctu-depth=10']


def run(command, log):
    log.with_suffix(log.suffix + '.command.json').write_text(json.dumps(command, indent=2))
    with log.open('w') as output, log.with_suffix('.progress.log').open('w') as progress:
        result = subprocess.run(command, cwd=ROOT,
                                stdout=progress if log.suffix == '.xml' else output,
                                stderr=output if log.suffix == '.xml' else subprocess.STDOUT)
    log.with_suffix(log.suffix + '.exit').write_text(str(result.returncode))
    return result.returncode


def clang_analysis(flags, source, out):
    checks = ('core,cplusplus,deadcode,nullability,optin.core,optin.cplusplus,'
              'optin.performance.Padding,unix,security.ArrayBound,security.FloatLoopCounter,'
              'security.PointerSub,security.VAList')
    config = ('mode=deep,ipa=dynamic-bifurcate,max-nodes=1200000,max-inlinable-size=300,'
              'max-times-inline-large=48,inline-functions-with-ambiguous-loops=true,'
              'unroll-loops=true,aggressive-binary-operation-simplification=true,'
              'avoid-suppressing-null-argument-paths=true,suppress-inlined-defensive-checks=false,'
              'suppress-null-return-paths=false,core.BitwiseShift:Pedantic=true,'
              'optin.cplusplus.UninitializedObject:Pedantic=true,optin.performance.Padding:AllowedPad=0')
    # Request textual paths explicitly. Clang 23 can fail when writing a
    # multi-file plist for the same translation unit.
    options = ['-analyzer-output=text', '-analyzer-checker=' + checks, '-analyzer-config', config,
               '-analyzer-opt-analyze-headers', '-analyzer-max-loop', '12']
    forwarded = [part for option in options for part in ('-Xanalyzer', option)]
    return run(['clang++', '--analyze', '-ferror-limit=0', *flags, *forwarded, source],
               out / 'clang-paths.log')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('-e', '--environment', action='append')
    parser.add_argument('--tool', choices=['clang', 'cppcheck', 'gcc'], action='append')
    parser.add_argument('--strict', action='store_true',
                        help='Add deep paths, safe checks and stack reports under each strict/ directory')
    args = parser.parse_args()
    environments = args.environment or ['wthermostat', 'wthermostat-minimal', 'wthermostat-debug']
    tools = args.tool or ['clang', 'cppcheck', 'gcc']
    failed = False
    for environment in environments:
        out = ROOT / 'build_output/validation/static' / environment
        if args.strict:
            out /= 'strict'
        out.mkdir(parents=True, exist_ok=True)
        metadata = json.loads(subprocess.check_output([
            sys.executable, '-m', 'platformio', 'project', 'metadata',
            '-e', environment, '--json-output'], cwd=ROOT, text=True))[environment]
        (out / 'metadata.json').write_text(json.dumps(metadata, indent=2))
        compiler = metadata['cxx_path']
        flags = metadata['cxx_flags']
        target_options = [f for f in flags if f.startswith(('-m', '-f', '-std='))]
        predefined = subprocess.check_output([compiler, *target_options, '-dM', '-E',
                                             '-x', 'c++', '/dev/null'], text=True)
        (out / 'builtins.txt').write_text(predefined)
        builtins = builtin_flags(predefined)
        includes = ['-I' + p for group in ['build', 'toolchain'] for p in metadata['includes'][group]]
        defines = ['-D' + d for d in metadata['defines']]
        source = str(ROOT / 'WThermostat/WThermostat.cpp')
        abi = out / 'abi.cpp'
        abi.write_text(ABI)
        # Assert the actual target and analysis model independently.
        subprocess.run([compiler, *target_options, '-fsyntax-only', str(abi)], check=True)
        if 'clang' in tools:
            subprocess.run(['clang++', *MODEL, '-fsyntax-only', str(abi)], check=True)
            header = Path(compiler).parent.parent / 'xtensa-lx106-elf/include/sys/pgmspace.h'
            overlay = make_overlay(header, out)
            log = out / 'clang-tidy.log'
            checks = STRICT_CHECKS if args.strict else CHECKS
            clang_flags = [*MODEL, *builtins, *defines, *includes]
            code = run(['clang-tidy', '--quiet', '--checks=' + checks,
                        '--header-filter=(WThermostat|lib/WAdapter)/.*',
                        '--vfsoverlay=' + str(overlay), '--export-fixes=' + str(out / 'clang-tidy.yaml'),
                        source, '--', *clang_flags], log)
            failed |= code != 0 or '[clang-diagnostic-error]' in log.read_text()
            frontend = out / 'clang-frontend.log'
            warnings = (['-Weverything', '-Wformat=2', '-ferror-limit=0'] if args.strict else
                        ['-Wall', '-Wextra', '-Wformat=2', '-Wconversion', '-Wsign-conversion'])
            clang_flags.extend(['-ivfsoverlay', str(overlay)])
            failed |= run(['clang++', '-fsyntax-only', *warnings, *clang_flags, source], frontend) != 0
            if args.strict:
                failed |= clang_analysis(clang_flags, source, out) != 0
        if 'cppcheck' in tools:
            (out / 'cppcheck-cache').mkdir(exist_ok=True)
            database = out / 'compile_commands.json'
            database.write_text(json.dumps([{'directory': str(ROOT), 'file': source,
                                            'arguments': [compiler, *(f for f in builtins if f.startswith('-D')), *defines, *includes,
                                                          '-std=gnu++17', '-c', source]}], indent=2))
            log = out / 'cppcheck.xml'
            code = run(['cppcheck', *cppcheck_options(database, args.strict),
                        '--platform=' + str(ROOT / 'pio/esp8266.xml'), '--std=c++17',
                        '--library=std', '--library=posix', '--enable=all', '--inconclusive',
                        '--check-level=exhaustive',
                        '--cppcheck-build-dir=' + str(out / 'cppcheck-cache'),
                        '--checkers-report=' + str(out / 'cppcheck-checkers.txt'),
                        '--xml', '--xml-version=2'], log)
            # Cppcheck emits progress on stdout and XML on stderr: split reliably.
            text = log.read_text()
            start = text.find('<?xml')
            end = text.rfind('</results>')
            if start < 0 or end < start:
                failed = True
            else:
                xml = text[start:end + len('</results>')]
                # Keep the raw mixed output as well as machine-readable XML.
                log.with_suffix('.raw.log').write_text(text)
                log.write_text(xml)
                failed |= code != 0 or not cppcheck_complete(xml)
        if 'gcc' in tools:
            failed |= run([compiler, *flags, *defines, *includes, '-c', '-o', str(out / 'application.o'),
                           '-Wextra', '-Wformat=2', '-Wformat-overflow=2', '-Wformat-truncation=2',
                           '-Wnull-dereference', '-Wduplicated-cond', '-Wduplicated-branches',
                           '-Wlogical-op', '-Wcast-align=strict', '-Wshadow=local',
                           '-Warray-bounds=2', '-Wstringop-overflow=2', '-Wmaybe-uninitialized',
                           '-Wconversion', '-Wsign-conversion', '-fdiagnostics-format=json',
                           *(STRICT_GCC if args.strict else []),
                           source], out / 'gcc.json') != 0
        versions = {}
        executables = [compiler]  # Always used to validate the ABI and predefined macros.
        if 'clang' in tools:
            executables.extend(['clang-tidy', 'clang++'])
        if 'cppcheck' in tools:
            executables.append('cppcheck')
        for tool in executables:
            versions[tool] = subprocess.check_output([tool, '--version'], text=True).splitlines()[0]
        (out / 'versions.json').write_text(json.dumps(versions, indent=2))
        print(environment + ': reports saved to ' + str(out), flush=True)
    if failed:
        print('Analysis incomplete: inspect exit codes and parser diagnostics.', file=sys.stderr)
    return int(failed)


if __name__ == '__main__':
    raise SystemExit(main())
