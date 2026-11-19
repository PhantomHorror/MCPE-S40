/* SPDX-License-Identifier: MIT */
/**
 * Bounded reachable instructions and conservative register provenance.
 * This is deliberately not a general analyzer: disagreeing joins, unknown writes
 * and unsupported arithmetic lose the value. Consumers reject missing facts.
 * Allocate before opening a forged memory view; all queries reuse fixed storage.
 */
final class FirmwareFunction {
    static final int CAPACITY = 512;
    static final int UNKNOWN = 0, CONSTANT = 1, ARG0 = 2, ARG1 = 3, ARG2 = 4, ARG3 = 5, STACK = 6,
                     LINK = 7, RESULT = 256, LOADED = 1024;
    final FirmwareCode code = new FirmwareCode();
    private final int[] pointers = new int[CAPACITY];
    private static final int MAX_PREDECESSORS = 4;
    private final int[] predecessors = new int[CAPACITY * MAX_PREDECESSORS];
    private final int[] incoming = new int[CAPACITY];
    private final int[] sizes = new int[CAPACITY];
    private final int[] calls = new int[CAPACITY];
    private FirmwareResolver reader;
    int entry, count, callCount, returns, tails, loops;
    boolean indirect;
    private int first, bytes;
    private int provenanceBudget;
    private static final long CYCLE = 0x7fffffff00000000L;
    private final int[] activeValues = new int[CAPACITY * 2];
    private int activeCount;
    private final byte[] spillPaths = new byte[CAPACITY];
    private int spillBudget;

    /** Decode reachable code in [entry, entry+maxBytes); calls are not followed. */
    boolean read(FirmwareResolver r, int function, int maxBytes) {
        return readRange(r, function, function & ~1, maxBytes);
    }

    /** Explicit window for firmware functions with a shared nearby return block. */
    boolean readRange(FirmwareResolver r, int function, int start, int maxBytes) {
        reader = r;
        entry = function;
        first = start;
        bytes = maxBytes;
        count = callCount = returns = tails = loops = 0;
        indirect = false;
        if (maxBytes < 2 || !r.rom(first, 2) || add(function, -1) < 0)
            return false;
        for (int cursor = 0; cursor < count; cursor++) {
            if (!instruction(cursor))
                return invalid();
            sizes[cursor] = code.size;
            for (int i = 0; i < count; i++) {
                int delta = (pointers[i] & ~1) - code.address;
                if (i != cursor && delta > 0 && delta < code.size)
                    return invalid();
            }
            int kind = code.kind, target = code.target, next = code.fallthrough;
            int condition = code.condition;
            if (kind == FirmwareCode.CALL)
                calls[callCount++] = cursor;
            if (kind == FirmwareCode.RETURN) {
                returns++;
                if (condition == FirmwareCode.ALWAYS)
                    continue;
            } else if (kind == FirmwareCode.INDIRECT) {
                // Tail callbacks are visible but never guessed or followed.
                indirect = true;
                tails++;
                if (condition == FirmwareCode.ALWAYS)
                    continue;
            } else if (kind == FirmwareCode.BRANCH) {
                int offset = (target & ~1) - first;
                if (offset < 0 || offset >= bytes) {
                    tails++;
                } else {
                    if ((target & ~1) - code.address <= 0)
                        loops++;
                    if (add(target, cursor) < 0)
                        return invalid();
                }
                if (condition == FirmwareCode.ALWAYS)
                    continue;
            }
            if (add(next, cursor) < 0)
                return invalid();
        }
        // Queries use address order rather than work-list visitation order.
        for (int i = 1; i < callCount; i++) {
            int item = calls[i], j = i;
            while (j > 0 && pointers[calls[j - 1]] - first > pointers[item] - first) {
                calls[j] = calls[j - 1];
                j--;
            }
            calls[j] = item;
        }
        return returns != 0 || tails != 0 || loops != 0;
    }

    private boolean invalid() {
        count = callCount = 0;
        return false;
    }

    private int add(int pointer, int previous) {
        int offset = (pointer & ~1) - first;
        if ((pointer & 1) != (entry & 1) || offset < 0 || offset >= bytes)
            return -1;
        for (int i = 0; i < count; i++) {
            int delta = (pointer & ~1) - (pointers[i] & ~1);
            if (delta > 0 && delta < sizes[i])
                return -1;
            if (pointers[i] != pointer)
                continue;
            if (previous >= 0) {
                if (incoming[i] > MAX_PREDECESSORS)
                    return i;
                for (int j = 0; j < incoming[i]; j++)
                    if (predecessors[i * MAX_PREDECESSORS + j] == previous)
                        return i;
                if (incoming[i] < MAX_PREDECESSORS)
                    predecessors[i * MAX_PREDECESSORS + incoming[i]] = previous;
                incoming[i]++;
            }
            return i;
        }
        if (count == CAPACITY)
            return -1;
        pointers[count] = pointer;
        predecessors[count * MAX_PREDECESSORS] = previous;
        incoming[count] = 1;
        sizes[count] = 0;
        return count++;
    }

    boolean instruction(int index) {
        return index >= 0 && index < count && code.decode(reader, pointers[index]);
    }

    int pointer(int index) {
        return pointers[index];
    }
    int callIndex(int index) {
        return calls[index];
    }
    int callSite(int index) {
        return pointers[calls[index]];
    }
    int callTarget(int index) {
        return instruction(calls[index]) ? code.target : 0;
    }

    /** One straight-line block between two nodes, with no alternate entry. */
    boolean sameBlock(int a, int b) {
        if (a < 0 || b < 0 || a >= count || b >= count)
            return false;
        if (pointers[a] > pointers[b]) {
            int swap = a;
            a = b;
            b = swap;
        }
        for (int steps = 0; steps < CAPACITY; steps++) {
            if (a == b)
                return true;
            if (incoming[b] != 1)
                return false;
            int previous = predecessors[b * MAX_PREDECESSORS];
            if (previous < 0 || !instruction(previous) || code.fallthrough != pointers[b]
                    || code.condition != FirmwareCode.ALWAYS || code.kind == FirmwareCode.BRANCH
                    || code.kind == FirmwareCode.CALL || code.kind == FirmwareCode.RETURN
                    || code.kind == FirmwareCode.INDIRECT)
                return false;
            b = previous;
        }
        return false;
    }

    /** Encoded value: kind in high word, constant or root-relative offset in low word. */
    static int kind(long value) {
        return (int) (value >>> 32);
    }
    static int offset(long value) {
        return (int) value;
    }
    static long value(int kind, int offset) {
        return ((long) kind << 32) | (offset & 0xffffffffL);
    }
    static boolean isConstant(long value, int expected) {
        return kind(value) == CONSTANT && offset(value) == expected;
    }
    static boolean isArgument(long value, int argument) {
        return kind(value) == ARG0 + argument && offset(value) == 0;
    }

    /**
     * Recognize an argument reloaded from the first instruction's PUSH.
     * This does not propagate arbitrary stack contents: the exact saved word
     * must survive every path to the load, without a frame pointer escaping.
     */
    boolean entryArgument(long candidate, int argument) {
        if (argument < 0 || argument > 3)
            return false;
        if (isArgument(candidate, argument))
            return true;
        int load = kind(candidate) - LOADED;
        if (offset(candidate) != 0 || !instruction(load) || code.kind != FirmwareCode.LOAD
                || code.width != 4 || code.registers != 0 || code.writeback
                || code.condition != FirmwareCode.ALWAYS)
            return false;
        long address = memoryAddress(load);
        if (kind(address) != STACK || !instruction(0) || pointers[0] != entry
                || code.kind != FirmwareCode.PUSH || code.condition != FirmwareCode.ALWAYS
                || code.rn != 13 || (code.registers & 0xa000) != 0
                || (code.registers & (1 << argument)) == 0 || incoming[0] != 1
                || predecessors[0] != -1)
            return false;
        int slot = 0;
        // PUSH writes increasing register numbers at increasing addresses.
        for (int bits = code.registers >>> argument; bits != 0; bits >>>= 1)
            slot -= 4 * (bits & 1);
        if (offset(address) != slot)
            return false;
        for (int i = 0; i < count; i++)
            spillPaths[i] = 0;
        spillBudget = CAPACITY * 8;
        return spillPathSafe(load, slot, 0);
    }

    private boolean spillPathSafe(int at, int slot, int depth) {
        if (--spillBudget < 0 || depth >= 64 || incoming[at] > MAX_PREDECESSORS)
            return false;
        if (at == 0)
            return true;
        if (spillPaths[at] != 0)
            return spillPaths[at] == 2; // A cycle is not an unchanged straight spill lifetime.
        spillPaths[at] = 1;
        for (int i = 0; i < incoming[at]; i++) {
            int previous = predecessors[at * MAX_PREDECESSORS + i];
            if (previous < 0 || !instruction(previous))
                return false;
            int type = code.kind, base = code.rn, index = code.rm;
            int width = code.width, registers = code.registers, stored = code.rd;
            if (previous != 0
                    && (type == FirmwareCode.PUSH || type == FirmwareCode.POP
                            || type == FirmwareCode.RETURN))
                return false;
            // A frame pointer written to memory can escape through a later
            // callee's stack arguments or through an object passed to it.
            if (type == FirmwareCode.STORE && (registers != 0 || frameValue(previous, stored, 0)))
                return false;
            if (type == FirmwareCode.STORE
                    && (frameValue(previous, base, 0)
                            || index >= 0 && frameValue(previous, index, 0))) {
                long address = memoryAddress(previous);
                if (registers != 0 || width < 1 || width > 4 || kind(address) != STACK)
                    return false;
                int offset = offset(address);
                if (offset < slot + 4 && offset >= slot - width + 1)
                    return false;
            }
            if (type == FirmwareCode.CALL) {
                long stack = before(previous, 13);
                if (kind(stack) != STACK || offset(stack) > slot)
                    return false;
                // Normal callees use their own frame below SP. An explicit
                // frame-derived argument could expose the saved word to them.
                for (int register = 0; register < 4; register ++)
                    if (frameValue(previous, register, 0))
                        return false;
            }
            if (!spillPathSafe(previous, slot, depth + 1))
                return false;
        }
        spillPaths[at] = 2;
        return true;
    }

    /** Only a possible alias with this invocation's frame, not a pointer value. */
    private boolean frameValue(int at, int register, int depth) {
        if (--spillBudget < 0 || depth >= 48 || register < 0 || register > 15
                || incoming[at] > MAX_PREDECESSORS)
            return true;
        for (int i = 0; i < incoming[at]; i++) {
            int previous = predecessors[at * MAX_PREDECESSORS + i];
            if (previous < 0) {
                if (register >= 4 && register != 14 && register != 15)
                    return true;
                continue;
            }
            if (!instruction(previous))
                return true;
            if ((code.writes & (1 << register)) == 0) {
                if (frameValue(previous, register, depth + 1))
                    return true;
                continue;
            }
            int type = code.kind, reads = code.reads;
            if (code.condition != FirmwareCode.ALWAYS && frameValue(previous, register, depth + 1))
                return true;
            if (type == FirmwareCode.CONSTANT || type == FirmwareCode.LITERAL)
                continue;
            if (type == FirmwareCode.CALL) {
                if (register != 0)
                    return true;
                continue; // No frame-derived arguments are allowed at calls above.
            }
            if (type != FirmwareCode.MOVE && type != FirmwareCode.ADD && type != FirmwareCode.SUB
                    && type != FirmwareCode.ADDRESS && type != FirmwareCode.SHIFT
                    && type != FirmwareCode.LOGIC)
                return true;
            for (int source = 0; source < 16; source++)
                if ((reads & (1 << source)) != 0 && frameValue(previous, source, depth + 1))
                    return true;
        }
        return false;
    }

    long argument(int call, int register) {
        return before(calls[call], register);
    }
    long before(int instruction, int register) {
        if (instruction < 0 || instruction >= count)
            return 0;
        provenanceBudget = 4096;
        activeCount = 0;
        long result = before(instruction, register, 0);
        return result == CYCLE ? 0 : result;
    }

    private long before(int at, int register, int depth) {
        int watermark = activeCount;
        try {
            return walkBefore(at, register, depth);
        } finally {
            activeCount = watermark;
        }
    }

    private long walkBefore(int at, int register, int depth) {
        if (register < 0 || register > 15 || depth >= 48)
            return 0;
        for (int steps = 0; steps < CAPACITY; steps++) {
            if (--provenanceBudget < 0 || incoming[at] > MAX_PREDECESSORS)
                return 0;
            int state = at * 16 + register;
            for (int i = 0; i < activeCount; i++)
                if (activeValues[i] == state)
                    return CYCLE;
            if (activeCount == activeValues.length)
                return 0;
            activeValues[activeCount++] = state;
            if (incoming[at] != 1) {
                long merged = 0;
                boolean established = false;
                for (int i = 0; i < incoming[at]; i++) {
                    int previous = predecessors[at * MAX_PREDECESSORS + i];
                    long candidate =
                            previous < 0 ? input(register) : after(previous, register, depth + 1);
                    if (candidate == CYCLE)
                        continue;
                    if (kind(candidate) == UNKNOWN || established && candidate != merged)
                        return 0;
                    merged = candidate;
                    established = true;
                }
                return established ? merged : CYCLE;
            }
            int previous = predecessors[at * MAX_PREDECESSORS];
            if (previous < 0)
                return input(register);
            if (!instruction(previous))
                return 0;
            if ((code.writes & (1 << register)) == 0) {
                at = previous;
                continue;
            }
            return written(previous, register, depth);
        }
        return 0;
    }

    private static long input(int register) {
        if (register < 4)
            return value(ARG0 + register, 0);
        return register == 13 ? value(STACK, 0) : register == 14 ? value(LINK, 0) : 0;
    }

    private long after(int previous, int register, int depth) {
        if (!instruction(previous))
            return 0;
        return (code.writes & (1 << register)) == 0 ? before(previous, register, depth + 1)
                                                    : written(previous, register, depth + 1);
    }

    private long written(int previous, int register, int depth) {
        if (depth >= 48 || code.condition != FirmwareCode.ALWAYS)
            return 0;
        int type = code.kind, source = code.rm, left = code.rn, immediate = code.immediate;
        if (type == FirmwareCode.CONSTANT || type == FirmwareCode.LITERAL)
            return value(CONSTANT, code.value);
        if (type == FirmwareCode.ADDRESS) {
            if (left == 15)
                return value(CONSTANT, code.value);
            long base = before(previous, left, depth + 1);
            if (base == CYCLE)
                return immediate == 0 ? CYCLE : 0;
            return kind(base) == UNKNOWN ? 0 : value(kind(base), offset(base) + immediate);
        }
        if (type == FirmwareCode.MOVE)
            return before(previous, source, depth + 1);
        if (type == FirmwareCode.CALL)
            return register == 0 ? value(RESULT + previous, 0) : 0;
        if (type == FirmwareCode.LOAD && code.rd == register && !code.writeback)
            return value(LOADED + previous, 0);
        if ((type == FirmwareCode.PUSH || type == FirmwareCode.POP || type == FirmwareCode.RETURN)
                && register == 13) {
            int registers = code.registers, total = 0;
            while (registers != 0) {
                total += registers & 1;
                registers >>>= 1;
            }
            long base = before(previous, 13, depth + 1);
            int delta = type == FirmwareCode.PUSH ? -4 * total : 4 * total;
            return kind(base) == STACK ? value(STACK, offset(base) + delta) : 0;
        }
        if (type == FirmwareCode.ADD || type == FirmwareCode.SUB) {
            if (code.rs >= 0 || code.shift != 0)
                return 0;
            long a = before(previous, left, depth + 1);
            long b = source < 0 ? value(CONSTANT, immediate) : before(previous, source, depth + 1);
            if (a == CYCLE || b == CYCLE)
                return a == CYCLE && isConstant(b, 0) ? CYCLE : 0;
            if (kind(a) != UNKNOWN && kind(b) == CONSTANT)
                return value(
                        kind(a), offset(a) + (type == FirmwareCode.ADD ? offset(b) : -offset(b)));
            if (type == FirmwareCode.ADD && kind(a) == CONSTANT && kind(b) != UNKNOWN)
                return value(kind(b), offset(a) + offset(b));
            return 0;
        }
        if (type == FirmwareCode.SHIFT && code.rs < 0) {
            int shift = code.shift, mode = code.shiftType;
            long a = before(previous, source, depth + 1);
            if (kind(a) != CONSTANT)
                return 0;
            int v = offset(a);
            if (mode == 0)
                v = shift >= 32 ? 0 : v << shift;
            else if (mode == 1)
                v = shift >= 32 ? 0 : v >>> shift;
            else if (mode == 2)
                v = shift >= 32 ? v >> 31 : v >> shift;
            else
                return 0;
            return value(CONSTANT, v);
        }
        return 0;
    }

    /** Effective address of a decoded load/store, before applying writeback. */
    long memoryAddress(int index) {
        if (!instruction(index) || code.registers != 0
                || (code.kind != FirmwareCode.LOAD && code.kind != FirmwareCode.STORE))
            return 0;
        int baseRegister = code.rn, indexRegister = code.rm, immediate = code.immediate;
        int shift = code.shift;
        if (indexRegister >= 0 && code.shiftType != 0)
            return 0;
        boolean subtract = code.subtractOffset, post = code.postIndex;
        long base = before(index, baseRegister);
        if (kind(base) == UNKNOWN)
            return 0;
        if (post)
            return base;
        if (indexRegister >= 0) {
            long delta = before(index, indexRegister);
            if (kind(delta) != CONSTANT || shift >= 32)
                return 0;
            immediate = offset(delta) << shift;
        }
        return value(kind(base),
                offset(base) + (indexRegister >= 0 && subtract ? -immediate : immediate));
    }

    /** Unique reachable store to an argument-relative field. */
    int store(int argument, int field, int width) {
        int result = -1;
        for (int i = 0; i < count; i++) {
            if (!instruction(i) || code.kind != FirmwareCode.STORE || code.width != width)
                continue;
            long address = memoryAddress(i);
            if (kind(address) == ARG0 + argument && offset(address) == field) {
                if (result >= 0)
                    return -1;
                result = i;
            }
        }
        return result;
    }

    long storedValue(int index) {
        if (!instruction(index) || code.kind != FirmwareCode.STORE)
            return 0;
        return before(index, code.rd);
    }

    /**
     * Reject entry guesses in the middle of a stack frame. This checks stack
     * restoration and saved nonvolatile registers, not a complete calling ABI.
     */
    boolean balancedReturns() {
        if (returns == 0 || tails != 0)
            return false;
        int saved = 0, changed = 0;
        for (int i = 0; i < count; i++) {
            if (!instruction(i))
                return false;
            if (code.kind == FirmwareCode.PUSH)
                saved |= code.registers & 0x0ff0;
            // High-register MOV r8,r8 is the Thumb-1 NOP. Identity moves
            // and zero-distance shifts do not modify a nonvolatile value.
            if (!((code.kind == FirmwareCode.MOVE && code.rd == code.rm)
                        || (code.kind == FirmwareCode.SHIFT && code.rd == code.rm
                                && code.shiftType == 0 && code.shift == 0)))
                changed |= code.writes & 0x0ff0;
            if (code.kind != FirmwareCode.RETURN)
                continue;
            int mask = code.registers, pop = 0;
            for (int bits = mask; bits != 0; bits >>>= 1)
                pop += bits & 1;
            long stack = before(i, 13);
            if (kind(stack) != STACK || offset(stack) != -4 * pop)
                return false;
            if (mask == 0 && before(i, 14) != value(LINK, 0))
                return false;
            if ((mask & 0x0ff0) != saved)
                return false;
        }
        return (changed & ~saved) == 0;
    }
}
