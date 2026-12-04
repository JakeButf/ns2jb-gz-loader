"""Build/run actual GameArm control method bodies with host dependency mocks.

Only #include/#pragma once lines are removed from the selected production files.
Their declarations and method bodies are otherwise compiled verbatim, with #line
markers. Hardware dependencies are replaced by sloperina_control_mocks.hpp.
This does not model FS memory, gate internals, scheduling, or console execution.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

p = argparse.ArgumentParser()
p.add_argument('--compiler', required=True)
p.add_argument('--libounce', required=True)
args = p.parse_args()
hen = Path(__file__).resolve().parent.parent
common = hen.parent / 'common'
out = hen / 'build/tests'
out.mkdir(parents=True, exist_ok=True)
source_bytes = {}

def tracked_read(path):
    source_bytes[path] = path.read_bytes()
    return source_bytes[path].decode('utf-8')

def body(path):
    lines = tracked_read(path).splitlines(keepends=True)
    return '\n#line 1 "' + path.as_posix() + '"\n' + ''.join(
        '\n' if line.lstrip().startswith(('#include ', '#pragma once')) else line
        for line in lines)

# Actual simple structs/enums and actual decoder; only dependency includes vary.
text = '#include "sloperina_control_mocks.hpp"\n'
for path in [common/'result.hpp', common/'game_arm.h', common/'sloperina_test.h',
             common/'policy_package.hpp', hen/'source/game_trace.hpp']:
    text += body(path)
for path, end in [(common/'loader_gate.hpp', 'struct LoaderSessionView'),
                  (common/'domain_mount.hpp', 'template <MemoryWriter Writer>')]:
    data = tracked_read(path)
    text += '\nnamespace ounce {\n' + data.split('namespace ounce {', 1)[1].split(end, 1)[0] + '\n}\n'
data = tracked_read(hen/'source/sloperina_package.hpp')
text += '\nnamespace sloperina {\n' + data.split('namespace sloperina {', 1)[1].split('class CandidateVerifier',1)[0] + '\n}\n'
text += body(hen/'source/sloperina_update.hpp')
text += '#include "sloperina_control_types.hpp"\n'
text += '#define private public\n' + body(hen/'source/game_arm.hpp') + '\n#undef private\n'
text += body(hen/'source/sloperina_profile.hpp')
text += body(hen/'source/game_arm.cpp')
text += body(hen/'source/sloperina_control.cpp')
text += '#include "sloperina_control_test.cpp"\n'
unit = out/'sloperina_control_generated.cpp'
unit.write_text(text, encoding='utf-8')
tracked_read(common/'code_mount_request.hpp')
tracked_read(hen/'source/sloperina_package.cpp')
exe = out/('sloperina_control_test.exe' if os.name == 'nt' else 'sloperina_control_test')
command = [args.compiler, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror',
           '-Wno-missing-field-initializers', '-Wno-unused-variable',
           '-DLIBNX_HOST_TEST_TLS', '-D__SWITCH__', '-D__SWITCH2__',
           '-I'+str(hen/'tests'), '-I'+str(hen/'tests/stubs'),
           '-isystem', args.libounce, str(unit), '-o', str(exe)]
environment = os.environ.copy()
environment['PATH'] = str(Path(args.compiler).parent) + os.pathsep + environment.get('PATH','')
report_path = hen.parents[1]/'validation/control-report.json'
report_path.parent.mkdir(parents=True, exist_ok=True)
report = {
    'schema': 'sloperina-production-control-host-v1', 'result': 'failed', 'pass': False, 'case_count': 0,
    'created_utc': datetime.now(timezone.utc).isoformat(),
    'production_files': {path.relative_to(hen.parent).as_posix(): hashlib.sha256(data).hexdigest()
                         for path, data in source_bytes.items()},
    'sourceSha256': {path.relative_to(hen.parents[2]).as_posix(): hashlib.sha256(data).hexdigest()
                     for path, data in source_bytes.items()},
    'harness_files': {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                      for path in [Path(__file__), hen/'tests/sloperina_control_mocks.hpp',
                                   hen/'tests/sloperina_control_types.hpp', hen/'tests/sloperina_control_test.cpp',
                                   hen/'tests/sloperina_package_test.cpp', hen/'tests/stubs/sys/lock.h']},
    'generated_translation_unit_sha256': hashlib.sha256(unit.read_bytes()).hexdigest(),
    'run_command': [sys.executable, str(Path(__file__).resolve()), *sys.argv[1:]],
    'compile_command': command,
    'transformation': 'Only include and pragma-once lines removed from production class and control bodies; private made public for test setup. Real request decoder compiled directly. Dependency types extracted verbatim where practical.',
    'mock_scope': ['LoaderGate behavior, not its implementation', 'retained memory and DomainMount services',
                   'PM, HID, clock, FS and service dispatch', 'NativePackage open/close',
                   'CandidateVerifier and original-title SHA for control tests only', 'SD status writer'],
    'limitation': 'Control-flow/lifetime tests only; no native gate, FS memory, scheduling, cryptographic implementation, or console execution claim.',
}
report_path.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
compiled = subprocess.run(command, text=True, capture_output=True)
(out/'sloperina_control_compile.log').write_text(compiled.stdout+compiled.stderr, encoding='utf-8')
if compiled.returncode:
    sys.stderr.write(compiled.stderr)
    raise SystemExit(compiled.returncode)
tested = subprocess.run([str(exe)], text=True, capture_output=True, env=environment)
(out/'sloperina_control_test.log').write_text(tested.stdout+tested.stderr, encoding='utf-8')
print(tested.stdout, end='')
if tested.returncode:
    sys.stderr.write(tested.stderr)
    raise SystemExit(tested.returncode)
package_exe = out/('sloperina_package_test.exe' if os.name == 'nt' else 'sloperina_package_test')
package_command = [args.compiler, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror',
                   '-Wno-deprecated-declarations', '-DLIBNX_HOST_TEST_TLS', '-D__SWITCH__', '-D__SWITCH2__',
                   '-I'+str(hen/'tests/stubs'), '-isystem', args.libounce,
                   str(hen/'source/sloperina_package.cpp'), str(hen/'tests/sloperina_package_test.cpp'),
                   '-lcrypto', '-o', str(package_exe)]
package_compiled = subprocess.run(package_command, text=True, capture_output=True)
(out/'sloperina_package_compile.log').write_text(package_compiled.stdout+package_compiled.stderr, encoding='utf-8')
if package_compiled.returncode:
    sys.stderr.write(package_compiled.stderr)
    raise SystemExit(package_compiled.returncode)
package_tested = subprocess.run([str(package_exe)], text=True, capture_output=True, env=environment)
(out/'sloperina_package_test.log').write_text(package_tested.stdout+package_tested.stderr, encoding='utf-8')
if package_tested.returncode:
    sys.stderr.write(package_tested.stdout+package_tested.stderr)
    raise SystemExit(package_tested.returncode)
package_match = re.search(r'(\d+) host cases passed', package_tested.stdout)
if not package_match:
    raise SystemExit('Missing package test completion count')
print(package_tested.stdout.splitlines()[-1])
changed = [str(path) for path, data in source_bytes.items() if path.read_bytes() != data]
if changed:
    raise SystemExit('Production sources changed during tests; rerun: '+', '.join(changed))
match = re.search(r'(\d+) production-control host cases passed', tested.stdout)
if not match:
    raise SystemExit('Missing test completion count')
report.update({'result': 'passed', 'pass': True, 'case_count': int(match[1]), 'cases': int(match[1]),
               'caseNames': [line[5:] for line in tested.stdout.splitlines() if line.startswith('PASS ')],
               'packageVerification': {'result': 'passed', 'cases': int(package_match[1]),
                   'compile_command': package_command,
                   'scope': 'Actual CandidateVerifier implementation, actual libounce declarations, fake FS, OpenSSL SHA adapter with a literal abc known-answer vector.',
                   'caseNames': [line[5:] for line in package_tested.stdout.splitlines() if line.startswith('PASS ')]}})
report_path.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
print('Report:', report_path)
