/* SPDX-License-Identifier: MIT */
/**
 * Bounded ARM/Thumb instruction operands for firmware relationships. Allocate
 * the decoder before forging; decode and target searches allocate nothing and
 * never change the resolver's error on an ordinary non-code candidate.
 */
final class FirmwareCode {
    static final int OTHER = 1, CONSTANT = 2, MOVE = 3, ADD = 4, SUB = 5, CMP = 6, LOGIC = 7,
                     SHIFT = 8, ADDRESS = 9, LITERAL = 10, LOAD = 11, STORE = 12, PUSH = 13,
                     POP = 14, CALL = 15, BRANCH = 16, RETURN = 17, INDIRECT = 18;
    static final int ALWAYS = 14;
    static final int CALL_CLOBBERS = 0x500f; // r0-r3, ip and lr; condition flags too.
    int address, size, kind, condition, rd, rn, rm, rs, operation, immediate, value, literalAddress;
    int target, fallthrough, writes, reads, registers, width, shift, shiftType;
    boolean setsFlags, writeback, postIndex, signedLoad, subtractOffset;

    private static boolean readable(FirmwareResolver r, int address, int bytes) {
        return r.rom(address, bytes) && r.rom(address & ~3, ((address & 3) + bytes + 3) & ~3);
    }

    /** Cheap first-word filter for exactly the veneer forms normalized below. */
    static boolean veneerHead(int pointer, int alignedWord) {
        int address = pointer & ~1;
        if ((pointer & 1) != 0) {
            int half = (alignedWord >>> ((address & 2) * 8)) & 65535;
            return (half & 0xf800) == 0xe000 || (address & 3) == 0 && alignedWord == 0x46c04778;
        }
        return (alignedWord & 0xff000000) == 0xea000000 || (alignedWord & 0xff7ff000) == 0xe51ff000;
    }

    /** Follow bounded direct interworking/tail veneers, preserving the ISA bit. */
    static int normalize(FirmwareResolver r, int pointer) {
        for (int depth = 0; depth < 8; ++depth) {
            int a = pointer & ~1;
            boolean thumb = (pointer & 1) != 0;
            if ((!thumb && (a & 3) != 0) || !readable(r, a, thumb ? 2 : 4))
                return 0;
            if (thumb) {
                int h = r.half(a);
                if ((h & 0xf800) == 0xe000) {
                    pointer = (a + 4 + ((h << 21) >> 20)) | 1;
                    continue;
                }
                if ((a & 3) == 0 && readable(r, a, 12) && r.word(a) == 0x46c04778
                        && r.word(a + 4) == 0xe51ff004) {
                    pointer = r.word(a + 8);
                    continue;
                }
            } else {
                int instruction = r.word(a);
                if ((instruction & 0xff000000) == 0xea000000) {
                    pointer = a + 8 + ((instruction << 8) >> 6);
                    continue;
                }
                if ((instruction & 0xff7ff000) == 0xe51ff000) {
                    int offset = instruction & 4095;
                    int slot = a + 8 + ((instruction & 0x800000) != 0 ? offset : -offset);
                    if ((slot & 3) != 0 || !readable(r, slot, 4))
                        return 0;
                    pointer = r.word(slot);
                    continue;
                }
            }
            return pointer;
        }
        return 0;
    }

    /** Direct calls to one target in a validated bank. -1 means invalid bounds/overflow. */
    static int findCallers(FirmwareResolver r, int destination, int start, int bytes, int[] sites) {
        return r.findCallers(destination, start, bytes, sites);
    }

    boolean decode(FirmwareResolver r, int pointer) {
        address = pointer & ~1;
        size = (pointer & 1) != 0 ? 2 : 4;
        kind = OTHER;
        condition = ALWAYS;
        rd = rn = rm = rs = -1;
        operation = -1;
        immediate = value = literalAddress = target = writes = reads = registers = width = shift =
                shiftType = 0;
        setsFlags = writeback = postIndex = signedLoad = subtractOffset = false;
        if ((size == 4 && (address & 3) != 0) || !readable(r, address, size))
            return false;
        boolean result = size == 2 ? thumb(r, r.half(address)) : arm(r, r.word(address));
        fallthrough = (address + size) | (pointer & 1);
        return result;
    }

    private void call() {
        kind = CALL;
        writes = CALL_CLOBBERS;
        setsFlags = true;
    }

    private void memory(boolean load) {
        kind = load ? LOAD : STORE;
        reads = (1 << rn) | (rm < 0 ? 0 : 1 << rm);
        if (load)
            writes = 1 << rd;
        else
            reads |= 1 << rd;
        if (writeback)
            writes |= 1 << rn;
    }

    private boolean literal(FirmwareResolver r, int slot) {
        literalAddress = slot;
        if (!readable(r, slot, width) || (slot & (width - 1)) != 0)
            return false;
        value = width == 4 ? r.word(slot) : width == 2 ? r.half(slot) : r.byteAt(slot);
        if (signedLoad)
            value = width == 1 ? (value << 24) >> 24 : (value << 16) >> 16;
        kind = LITERAL;
        return true;
    }

    private boolean thumb(FirmwareResolver r, int h) {
        if ((h & 0xf800) == 0xf000) {
            if (!readable(r, address, 4))
                return false;
            int second = r.half(address + 2), suffix = second & 0xf800;
            if (suffix != 0xf800 && suffix != 0xe800)
                return false;
            int displacement = (((h & 2047) << 12) | ((second & 2047) << 1));
            displacement = (displacement << 9) >> 9;
            int raw = address + 4 + displacement;
            target = normalize(r, suffix == 0xe800 ? raw & ~3 : raw | 1);
            size = 4;
            call();
            return target != 0;
        }
        if ((h & 0xf000) == 0xd000 || (h & 0xf800) == 0xe000) {
            kind = BRANCH;
            if ((h & 0xf000) == 0xd000) {
                condition = (h >>> 8) & 15;
                if (condition >= ALWAYS)
                    return false; // Undefined/SVC are not ordinary flow.
                target = (address + 4 + ((h << 24) >> 23)) | 1;
            } else {
                target = (address + 4 + ((h << 21) >> 20)) | 1;
            }
            return readable(r, target & ~1, 2);
        }
        if ((h & 0xfc00) == 0x4400) {
            int op = (h >>> 8) & 3;
            rd = (h & 7) | ((h >>> 4) & 8);
            rm = (h >>> 3) & 15;
            reads = 1 << rm;
            if (op == 3) {
                if ((h & 7) != 0)
                    return false;
                if ((h & 0x80) != 0)
                    call();
                else
                    kind = rm == 14 ? RETURN : INDIRECT;
                return true;
            }
            kind = op == 0 ? ADD : op == 1 ? CMP : MOVE;
            rn = op == 2 ? -1 : rd;
            reads |= rn < 0 ? 0 : 1 << rn;
            writes = op == 1 ? 0 : 1 << rd;
            setsFlags = op == 1;
            if (rd == 15 && op != 1)
                kind = op == 2 && rm == 14 ? RETURN : INDIRECT;
            return true;
        }
        if ((h & 0xf800) == 0x4800) {
            rd = (h >>> 8) & 7;
            rn = 15;
            immediate = (h & 255) * 4;
            writes = 1 << rd;
            reads = 1 << 15;
            width = 4;
            return literal(r, ((address + 4) & ~3) + immediate);
        }
        if ((h & 0xe000) == 0x2000) {
            int op = (h >>> 11) & 3;
            rd = (h >>> 8) & 7;
            rn = op == 0 ? -1 : rd;
            immediate = value = h & 255;
            kind = op == 0 ? CONSTANT : op == 1 ? CMP : op == 2 ? ADD : SUB;
            writes = op == 1 ? 0 : 1 << rd;
            reads = rn < 0 ? 0 : 1 << rn;
            setsFlags = true;
            return true;
        }
        if ((h & 0xf800) == 0x1800) {
            rd = h & 7;
            rn = (h >>> 3) & 7;
            if ((h & 0x400) != 0)
                immediate = (h >>> 6) & 7;
            else
                rm = (h >>> 6) & 7;
            kind = (h & 0x200) == 0 ? ADD : SUB;
            writes = 1 << rd;
            reads = (1 << rn) | (rm < 0 ? 0 : 1 << rm);
            setsFlags = true;
            return true;
        }
        if ((h & 0xe000) == 0) {
            rd = h & 7;
            rm = (h >>> 3) & 7;
            shiftType = (h >>> 11) & 3;
            shift = (h >>> 6) & 31;
            if (shiftType == 3)
                return false;
            if (shift == 0 && shiftType != 0)
                shift = 32;
            kind = shift == 0 ? MOVE : SHIFT;
            writes = 1 << rd;
            reads = 1 << rm;
            setsFlags = true;
            return true;
        }
        if ((h & 0xfc00) == 0x4000) {
            int op = (h >>> 6) & 15;
            rd = rn = h & 7;
            rm = (h >>> 3) & 7;
            kind = op == 8 || op == 10 || op == 11 ? CMP : LOGIC;
            operation = op == 9 ? 3 : op == 13 ? 16 : op;
            writes = kind == CMP ? 0 : 1 << rd;
            reads = (1 << rn) | (1 << rm);
            if ((op >= 2 && op <= 4) || op == 7) {
                kind = SHIFT;
                shiftType = op == 7 ? 3 : op - 2;
                shift = -1;
                rs = rm;
                rm = rd;
                rn = -1;
            }
            setsFlags = true;
            return true;
        }
        if ((h & 0xf000) == 0x5000) {
            int op = (h >>> 9) & 7;
            rd = h & 7;
            rn = (h >>> 3) & 7;
            rm = (h >>> 6) & 7;
            width = op == 0 || op == 4 ? 4 : op == 1 || op == 5 || op == 7 ? 2 : 1;
            signedLoad = op == 3 || op == 7;
            memory(op >= 3);
            return true;
        }
        if ((h & 0xe000) == 0x6000 || (h & 0xf000) == 0x8000) {
            rd = h & 7;
            rn = (h >>> 3) & 7;
            width = (h & 0xf000) == 0x8000 ? 2 : (h & 0x1000) != 0 ? 1 : 4;
            immediate = ((h >>> 6) & 31) * width;
            memory((h & 0x800) != 0);
            return true;
        }
        if ((h & 0xf000) == 0x9000) {
            rd = (h >>> 8) & 7;
            rn = 13;
            width = 4;
            immediate = (h & 255) * 4;
            memory((h & 0x800) != 0);
            return true;
        }
        if ((h & 0xf000) == 0xa000) {
            kind = ADDRESS;
            rd = (h >>> 8) & 7;
            rn = (h & 0x800) != 0 ? 13 : 15;
            immediate = (h & 255) * 4;
            value = rn == 15 ? ((address + 4) & ~3) + immediate : 0;
            writes = 1 << rd;
            reads = 1 << rn;
            return true;
        }
        if ((h & 0xff00) == 0xb000) {
            kind = (h & 0x80) != 0 ? SUB : ADD;
            rd = rn = 13;
            immediate = (h & 127) * 4;
            writes = reads = 1 << 13;
            return true;
        }
        if ((h & 0xf600) == 0xb400) {
            boolean pop = (h & 0x800) != 0;
            registers = h & 255;
            if ((h & 0x100) != 0)
                registers |= 1 << (pop ? 15 : 14);
            if (registers == 0)
                return false;
            rn = 13;
            kind = pop ? ((registers & 0x8000) != 0 ? RETURN : POP) : PUSH;
            writes = (1 << 13) | (pop ? registers : 0);
            reads = (1 << 13) | (pop ? 0 : registers);
            writeback = true;
            width = 4;
            return true;
        }
        if ((h & 0xf000) == 0xc000) {
            boolean load = (h & 0x800) != 0;
            rn = (h >>> 8) & 7;
            registers = h & 255;
            if (registers == 0)
                return false;
            kind = load ? LOAD : STORE;
            reads = (1 << rn) | (load ? 0 : registers);
            writes = load ? registers : 0;
            writeback = !load || (registers & (1 << rn)) == 0;
            if (writeback)
                writes |= 1 << rn;
            width = 4;
            return true;
        }
        if ((h & 0xff00) == 0xb200 || (h & 0xff00) == 0xba00) {
            rd = h & 7;
            rm = (h >>> 3) & 7;
            writes = 1 << rd;
            reads = 1 << rm;
            return true; // Extend/reverse: consumers invalidate the written register.
        }
        return h == 0xbf00; // NOP; reject IT, traps and unrecognized control instructions.
    }

    private boolean arm(FirmwareResolver r, int word) {
        condition = word >>> 28;
        if ((word & 0x0e000000) == 0x0a000000) {
            int raw = address + 8 + ((word << 8) >> 6);
            boolean exchange = condition == 15;
            if (exchange)
                raw = (raw + ((word >>> 23) & 2)) | 1;
            if (exchange || (word & 0x1000000) != 0) {
                target = normalize(r, raw);
                call();
                if (exchange)
                    condition = ALWAYS;
            } else {
                target = raw;
                kind = BRANCH;
            }
            return readable(r, target & ~1, (target & 1) != 0 ? 2 : 4);
        }
        if (condition == 15)
            return false;
        if ((word & 0x0ffffff0) == 0x012fff10 || (word & 0x0ffffff0) == 0x012fff30) {
            rm = word & 15;
            reads = 1 << rm;
            if ((word & 0x20) != 0)
                call();
            else
                kind = rm == 14 ? RETURN : INDIRECT;
            return true;
        }
        if ((word & 0x0e000000) == 0x08000000) {
            rn = (word >>> 16) & 15;
            registers = word & 65535;
            boolean load = (word & 0x100000) != 0;
            writeback = (word & 0x200000) != 0;
            postIndex = (word & 0x1000000) == 0;
            if (registers == 0 || rn == 15 || (word & 0x400000) != 0)
                return false;
            kind = load ? LOAD : STORE;
            if (rn == 13 && writeback && (word & 0x1800000) == (load ? 0x800000 : 0x1000000))
                kind = load ? POP : PUSH;
            if (load && (registers & 0x8000) != 0)
                kind = kind == POP ? RETURN : INDIRECT;
            reads = (1 << rn) | (load ? 0 : registers);
            writes = (writeback ? 1 << rn : 0) | (load ? registers : 0);
            width = 4;
            return true;
        }
        if ((word & 0x0c000000) == 0x04000000) {
            rd = (word >>> 12) & 15;
            rn = (word >>> 16) & 15;
            boolean load = (word & 0x100000) != 0;
            width = (word & 0x400000) != 0 ? 1 : 4;
            postIndex = (word & 0x1000000) == 0;
            writeback = postIndex || (word & 0x200000) != 0;
            if ((word & 0x2000000) == 0)
                immediate = word & 4095;
            else {
                if ((word & 0x10) != 0)
                    return false;
                rm = word & 15;
                shift = (word >>> 7) & 31;
                shiftType = (word >>> 5) & 3;
                if (shift == 0 && shiftType != 0)
                    shift = shiftType == 3 ? -1 : 32;
            }
            if ((word & 0x800000) == 0)
                immediate = -immediate;
            subtractOffset = (word & 0x800000) == 0;
            memory(load);
            if (load && rn == 15 && rm < 0 && !writeback) {
                if (!literal(r, address + 8 + immediate))
                    return false;
                if (rd == 15) {
                    target = normalize(r, value);
                    kind = BRANCH;
                    return target != 0;
                }
            } else if (load && rd == 15) {
                kind = INDIRECT;
            }
            return true;
        }
        if ((word & 0x0e000090) == 0x00000090) {
            int op = (word >>> 5) & 3;
            if (op == 0) {
                // Multiply variants are ordinary flow but not constant propagation.
                if ((word & 0x0f000000) != 0)
                    return false;
                rd = (word >>> 16) & 15;
                rm = word & 15;
                rn = (word >>> 8) & 15;
                writes = 1 << rd;
                reads = (1 << rm) | (1 << rn);
                if ((word & 0x800000) != 0)
                    writes |= 1 << ((word >>> 12) & 15);
                else if ((word & 0x200000) != 0)
                    reads |= 1 << ((word >>> 12) & 15);
                setsFlags = (word & 0x100000) != 0;
                return (writes & 0x8000) == 0;
            }
            boolean load = (word & 0x100000) != 0;
            if (!load && op != 1)
                return false; // Doubleword transfers need a distinct ABI decoder.
            rd = (word >>> 12) & 15;
            rn = (word >>> 16) & 15;
            width = op == 2 ? 1 : 2;
            signedLoad = op >= 2;
            postIndex = (word & 0x1000000) == 0;
            writeback = postIndex || (word & 0x200000) != 0;
            if ((word & 0x400000) != 0)
                immediate = ((word >>> 4) & 240) | (word & 15);
            else
                rm = word & 15;
            if ((word & 0x800000) == 0)
                immediate = -immediate;
            subtractOffset = (word & 0x800000) == 0;
            memory(load);
            if (rd == 15)
                return false;
            return !load || rn != 15 || rm >= 0 || writeback || literal(r, address + 8 + immediate);
        }
        if ((word & 0x0c000000) == 0) {
            int op = (word >>> 21) & 15;
            operation = op;
            rd = (word >>> 12) & 15;
            rn = (word >>> 16) & 15;
            boolean immediateOperand = (word & 0x2000000) != 0;
            if (immediateOperand) {
                int rotate = ((word >>> 8) & 15) * 2, n = word & 255;
                immediate = value = rotate == 0 ? n : (n >>> rotate) | (n << (32 - rotate));
            } else {
                rm = word & 15;
                shift = (word >>> 7) & 31;
                shiftType = (word >>> 5) & 3;
                if ((word & 0x10) != 0) {
                    rs = (word >>> 8) & 15;
                    reads |= 1 << rs;
                    shift = -1; // Register-controlled shift, not a constant operand.
                }
                if (shift == 0 && shiftType != 0)
                    shift = shiftType == 3 ? -1 : 32;
            }
            kind = op == 13               ? (immediateOperand ? CONSTANT : MOVE)
                    : op == 4             ? ADD
                    : op == 2             ? SUB
                    : op >= 8 && op <= 11 ? CMP
                                          : LOGIC;
            if (kind == MOVE && (shift != 0 || shiftType != 0))
                kind = SHIFT;
            if ((kind == ADD || kind == SUB) && rn == 15 && immediateOperand) {
                value = address + 8 + (kind == SUB ? -immediate : immediate);
                kind = ADDRESS;
            }
            setsFlags = (word & 0x100000) != 0;
            if (kind == CMP && !setsFlags)
                return false; // Miscellaneous/system encodings, not data processing.
            if (op == 13 || op == 15)
                rn = -1;
            reads |= (rn < 0 ? 0 : 1 << rn) | (rm < 0 ? 0 : 1 << rm);
            writes = kind == CMP ? 0 : 1 << rd;
            if (rd == 15 && kind != CMP)
                kind = op == 13 && rm == 14 && shift == 0 && !setsFlags ? RETURN : INDIRECT;
            return true;
        }
        return false;
    }
}
