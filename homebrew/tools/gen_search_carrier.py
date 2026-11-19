#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Assemble readable Thumb cells into legal, compiler-generated Java switches.

The compiler chooses bytecode geometry; LLVM resolves branches at those actual
positions. This generates source, never patches a class file or verifier data.
The generated body lets runtime check ownership and bytes before native entry.
"""
import argparse
from pathlib import Path
import re
import struct
import subprocess


def method_code(data, method='carrier'):
    pos = 8
    def take(n):
        nonlocal pos
        value = data[pos:pos + n]
        pos += n
        return value
    def u2(): return int.from_bytes(take(2), 'big')
    def u4(): return int.from_bytes(take(4), 'big')
    pool, count, index = {}, u2(), 1
    while index < count:
        tag = take(1)[0]
        if tag == 1: pool[index] = take(u2()).decode()
        elif tag in (3, 4, 9, 10, 11, 12): take(4)
        elif tag in (7, 8): take(2)
        elif tag in (5, 6): take(8); index += 1
        else: raise ValueError('Unsupported constant-pool tag')
        index += 1
    take(6)
    take(u2() * 2)
    for kind in ('field', 'method'):
        for _ in range(u2()):
            _, name, _, attributes = u2(), u2(), u2(), u2()
            for _ in range(attributes):
                attribute, length = u2(), u4()
                body = take(length)
                if kind == 'method' and pool[name] == method and pool[attribute] == 'Code':
                    return body[8:8 + int.from_bytes(body[4:8], 'big')]
    raise ValueError('Missing carrier method')


def key_positions(code):
    positions, pos = [], 0
    while pos < len(code):
        opcode = code[pos]
        if opcode in (0xaa, 0xab):
            first = (pos + 4) & ~3
            if opcode == 0xab:
                if int.from_bytes(code[first + 4:first + 8], 'big') != 1:
                    raise ValueError('Expected a one-case lookup switch')
                positions.append(first + 8)
            else:
                if code[first + 4:first + 8] != code[first + 8:first + 12]:
                    raise ValueError('Expected a one-case table switch')
                positions.append(first + 4)
            pos = first + 16
        elif opcode in (0x1a, 0x03, 0xac, 0x04):
            pos += 1
        else:
            raise ValueError('Unexpected carrier bytecode: %02x' % opcode)
    return positions


def source(cells, words, constants=''):
    lines = ['/* Generated from bootstrap/search/carrier.S; do not edit. */',
             'final class NativeSearchCarrier {', constants,
             '    private static native void invoke();',
             '    static void call() { invoke(); }',
             '    static int carrier(int value) {']
    for (name, _), word in zip(cells, words):
        key = struct.unpack('>i', struct.pack('<I', word))[0]
        lines.append('        switch (value) { case %d: return 0; } // %s' % (key, name))
    return '\n'.join(lines + ['        return 1;', '    }', '}', ''])


def generate(args):
    directory = Path(args.output)
    directory.mkdir(parents=True, exist_ok=True)
    original = Path(args.assembly).read_text()
    parts = re.split(r'^@ cell (\w+)\s*$', original, flags=re.M)
    cells = list(zip(parts[1::2], parts[2::2]))
    java_path = directory / 'NativeSearchCarrier.java'
    classes = directory / 'carrier-classes'
    classes.mkdir(exist_ok=True)
    def compile_source(text):
        java_path.write_text(text)
        subprocess.run([args.java, '-cp', args.javac, 'j2me.thirdparty.legacyjavac.Main',
                        '-source', '1.3', '-target', '1.1', '-g:none', '-bootclasspath', args.sdk,
                        '-d', str(classes), str(java_path)], check=True)
        return method_code((classes / 'NativeSearchCarrier.class').read_bytes())
    code = compile_source(source(cells, [0xe7fdb5f0] * len(cells)))
    positions = key_positions(code)
    if len(positions) != len(cells):
        raise ValueError('Compiler changed switch count')
    assembly = [parts[0]]
    for (name, text), offset in zip(cells, positions):
        assembly += ['.org %d' % offset, text]
    asm = directory / 'carrier.S'
    obj = directory / 'carrier.o'
    binary = directory / 'carrier.bin'
    asm.write_text('\n'.join(assembly))
    subprocess.run([args.cc, '-target', 'arm-none-eabi', '-march=armv5te', '-c', str(asm),
                    '-o', str(obj)], check=True)
    subprocess.run([str(Path(args.llvm) / 'llvm-objcopy'), '-O', 'binary', '-j', '.text',
                    str(obj), str(binary)], check=True)
    native = binary.read_bytes()
    words = [struct.unpack_from('<I', native, offset)[0] for offset in positions]
    code = compile_source(source(cells, words))
    if key_positions(code) != positions:
        raise ValueError('Compiler changed switch geometry')
    for offset, word in zip(positions, words):
        if struct.unpack_from('<I', code, offset)[0] != word:
            raise ValueError('Native cell differs from assembled instructions')
    if len(code) % 4:
        raise ValueError('Carrier body is not word aligned')
    offsets = {name: offset for (name, _), offset in zip(cells, positions)}
    constants = '\n'.join([
        '    static final int SCAN_ENTRY = %d, SCAN_LITERAL = %d;' %
        (offsets['scan_entry'], offsets['scan_request'] + 4),
        '    static final int CACHE_ENTRY = %d, CACHE_LITERAL = %d;' %
        (offsets['cache_entry'], offsets['cache_request'] + 4),
        '    static final int BYTES = %d;' % len(code),
        '    static final int[] BODY = {%s};' % ','.join('0x%08x' % word for word in
                                                      struct.unpack('<%dI' % (len(code)//4), code))])
    if compile_source(source(cells, words, constants)) != code:
        raise ValueError('Generated constants changed carrier method')
    (directory / 'carrier-body.bin').write_bytes(code)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('java', 'javac', 'sdk', 'cc', 'llvm', 'assembly', 'output'):
        parser.add_argument('--' + name, required=True)
    generate(parser.parse_args())
