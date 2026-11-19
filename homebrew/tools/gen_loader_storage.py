#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generate verified KVM storage and immutable RAPU loader-release bytecode."""
import argparse
from pathlib import Path
import re
import struct
import subprocess

from gen_search_carrier import key_positions, method_code
from native_contract import LOADER_MAX_BYTES, generated_sources


def generate(args):
    out = Path(args.output)
    out.mkdir(parents=True, exist_ok=True)
    (out / 'native_protocol.h').write_text(generated_sources()[0])
    source = out / 'NativeLoaderStorage.java'
    original = Path(args.assembly).read_text()
    parts = re.split(r'^@ cell (\w+)\s*$', original, flags=re.M)
    cells = list(zip(parts[1::2], parts[2::2]))

    def compile_source(words, constants=''):
        text = ['/* Generated loader storage; SPDX-License-Identifier: MIT */',
                'final class NativeLoaderStorage {', constants,
                '    static int carrier(int value) {']
        for word in words:
            key = struct.unpack('>i', struct.pack('<I', word))[0]
            text.append('        switch (value) { case %d: return 0; }' % key)
        text += ['        return 1;', '    }',
                 '    static int storage(int value, int unused) {', '        switch (value) {']
        # Distinct case bodies prevent adjacent labels sharing one bytecode target.
        for i in range(LOADER_MAX_BYTES // 4):
            text.append('            case %d: return 0;' % i)
        text += ['            default: return 1;', '        }', '    }', '}', '']
        source.write_text('\n'.join(text))
        subprocess.run([args.java, '-cp', args.javac, 'j2me.thirdparty.legacyjavac.Main',
                        '-source', '1.3', '-target', '1.1', '-g:none', '-bootclasspath', args.sdk,
                        '-d', str(out), str(source)], check=True)
        return (out / 'NativeLoaderStorage.class').read_bytes()

    initial = compile_source([0xe7fdb5f0] * len(cells))
    positions = key_positions(method_code(initial))
    assembly = [parts[0]]
    for (_, text), offset in zip(cells, positions):
        assembly += ['.org %d' % offset, text]
    asm, obj, binary = out / 'release.S', out / 'release.o', out / 'release.bin'
    asm.write_text('\n'.join(assembly))
    subprocess.run([args.cc, '-target', 'arm-none-eabi', '-march=armv5te', '-I', str(out), '-c', str(asm),
                    '-o', str(obj)], check=True)
    subprocess.run([str(Path(args.llvm) / 'llvm-objcopy'), '-O', 'binary', '-j', '.text',
                    str(obj), str(binary)], check=True)
    native = binary.read_bytes()
    words = [struct.unpack_from('<I', native, offset)[0] for offset in positions]
    data = compile_source(words)
    release, storage = method_code(data), method_code(data, 'storage')
    if key_positions(release) != positions or len(storage) < LOADER_MAX_BYTES + 12:
        raise ValueError('Unexpected loader storage geometry')
    for offset, word in zip(positions, words):
        if struct.unpack_from('<I', release, offset)[0] != word:
            raise ValueError('Release cell differs from assembly')
    constants = ['    static final int RELEASE_ENTRY = %d;' % positions[0]]
    for name, body in [('RELEASE', release), ('STORAGE', storage)]:
        constants.append('    static final int %s_BYTES = %d;' % (name, len(body)))
        padded = body + b'\0' * (-len(body) % 4)
        constants.append('    static final int[] %s_BODY = {%s};' % (name, ','.join(
            '0x%08x' % w for w in struct.unpack('<%dI' % (len(padded)//4), padded))))
        (out / (name.lower() + '-body.bin')).write_bytes(body)
    final = compile_source(words, '\n'.join(constants))
    if method_code(final) != release or method_code(final, 'storage') != storage:
        raise ValueError('Generated constants changed bytecode')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('java', 'javac', 'sdk', 'cc', 'llvm', 'assembly', 'output'):
        parser.add_argument('--' + name, required=True)
    generate(parser.parse_args())
