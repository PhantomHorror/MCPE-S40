/* SPDX-License-Identifier: MIT */
/** Native audio services reached from the stock Java source and player interfaces. */
final class AudioNativeBindings {
    private static final FirmwareFunction FUNCTION = new FirmwareFunction();
    private static final FirmwareFunction CALLEE = new FirmwareFunction();
    private static final int WINDOW = 2048;
    static int create, limits, share, id, forget, fragment, write, volume;

    static void prepare() {}

    static boolean bind(FirmwareResolver r, int sourceBytes) {
        create = limits = share = id = forget = fragment = write = volume = 0;
        if (!r.nativeMethods(r.reused) || r.natives == null)
            return false;
        if (r.hasExports())
            return bindExported(r, sourceBytes);
        int active = r.natives.entry(RomNatives.SOURCE, RomNatives.SOURCE_ACTIVE);
        if (!FUNCTION.read(r, active, WINDOW))
            return false;
        int producerField = sourceBytes == 120 ? 48 : 44;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i);
            if (target == 0 || !callee(r, target))
                continue;
            if (CALLEE.callCount == 1 && CALLEE.callTarget(0) == AudioClassBindings.classCall
                    && FirmwareFunction.isConstant(CALLEE.argument(0, 0), AudioClassBindings.active)
                    && FirmwareFunction.isConstant(CALLEE.argument(0, 1), 0xc003)
                    && CALLEE.balancedReturns()) {
                if (create != 0 && create != target)
                    return false;
                create = target;
            }
            int low = CALLEE.store(0, sourceBytes, 4), high = CALLEE.store(0, sourceBytes + 4, 4);
            if (low >= 0 && high >= 0 && FirmwareFunction.isArgument(CALLEE.storedValue(low), 1)
                    && FirmwareFunction.isArgument(CALLEE.storedValue(high), 2)
                    && CALLEE.balancedReturns()) {
                if (limits != 0 && limits != target)
                    return false;
                limits = target;
            }
            int producerStore = CALLEE.store(0, producerField, 4);
            for (int j = 0; j < CALLEE.callCount; j++) {
                if (producerStore >= 0
                        && FirmwareFunction.isConstant(
                                CALLEE.argument(j, 0), AudioClassBindings.producer)
                        && FirmwareFunction.isConstant(CALLEE.argument(j, 1), 0xc003)
                        && FirmwareFunction.isConstant(CALLEE.argument(j, 2), 0)
                        && FirmwareFunction.isArgument(CALLEE.argument(j, 3), 0)
                        && result(CALLEE.storedValue(producerStore), CALLEE.callIndex(j))
                        && AudioClassBindings.dispatcher(r, CALLEE.callTarget(j))) {
                    if (share != 0 && share != target)
                        return false;
                    share = target;
                }
                if (CALLEE.callTarget(j) == AudioClassBindings.unregister
                        && FirmwareFunction.isArgument(CALLEE.argument(j, 0), 0)) {
                    if (id != 0 && id != target)
                        return false;
                    id = target;
                }
            }
        }
        // All four operations act on the very source returned by construction.
        int construction = uniqueCall(FUNCTION, create);
        if (create == 0 || limits == 0 || share == 0 || id == 0 || construction < 0
                || !consumes(FUNCTION, share, construction, 0)
                || !consumes(FUNCTION, limits, construction, 0)
                || !consumes(FUNCTION, id, construction, 0))
            return false;
        if (!FUNCTION.read(r, r.natives.entry(RomNatives.SOURCE, RomNatives.SOURCE_EOF), WINDOW)
                || uniqueCall(FUNCTION, AudioClassBindings.eof) < 0)
            return false;
        if (!FUNCTION.read(r, r.natives.entry(RomNatives.SOURCE, RomNatives.SOURCE_WRITE), WINDOW))
            return false;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i);
            if (target == 0 || !FirmwareFunction.isConstant(FUNCTION.argument(i, 0), 0)
                    || !FirmwareFunction.isConstant(FUNCTION.argument(i, 3), 0)
                    || !callee(r, target) || !fragmentFields(CALLEE))
                continue;
            if (fragment != 0 && fragment != target)
                return false;
            fragment = target;
        }
        int init = uniqueCall(FUNCTION, fragment);
        if (fragment == 0 || init < 0)
            return false;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i);
            if (target == 0 || !result(FUNCTION.argument(i, 1), FUNCTION.callIndex(init))
                    || !callee(r, target))
                continue;
            int head = CALLEE.store(0, sourceBytes == 120 ? 16 : 12, 4);
            if (head < 0 || !FirmwareFunction.isArgument(CALLEE.storedValue(head), 1)
                    || CALLEE.store(0, sourceBytes == 120 ? 52 : 48, 4) < 0
                    || CALLEE.store(0, sourceBytes == 120 ? 56 : 52, 2) < 0)
                continue;
            if (write != 0 && write != target)
                return false;
            write = target;
        }
        if (write == 0
                || !FUNCTION.read(
                        r, r.natives.entry(RomNatives.AUDIO, RomNatives.AUDIO_OPEN_DATA), WINDOW))
            return false;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i);
            if (target == 0 || !callee(r, target))
                continue;
            for (int j = 0; j < CALLEE.callCount; j++) {
                if (CALLEE.callTarget(j) == AudioClassBindings.classCall
                        && FirmwareFunction.isConstant(CALLEE.argument(j, 1), 0xc005)) {
                    if (forget != 0 && forget != target)
                        return false;
                    forget = target;
                }
            }
        }
        volume = volume(r);
        return forget != 0 && volume != 0 && r.error == 0;
    }

    /** Named services already have identities; follow only the unnamed wrappers. */
    private static boolean bindExported(FirmwareResolver r, int sourceBytes) {
        id = r.api[FirmwareApi.AUDIO_SOURCE_ID];
        forget = r.api[FirmwareApi.AUDIO_SOURCE_FORGET];
        fragment = r.api[FirmwareApi.AUDIO_FRAGMENT_INIT];
        write = r.api[FirmwareApi.AUDIO_SOURCE_WRITE];
        int classCall2 = r.export("_CallClass2");
        if (classCall2 == 0
                || !FUNCTION.read(
                        r, r.natives.entry(RomNatives.SOURCE, RomNatives.SOURCE_ACTIVE), WINDOW))
            return false;
        int publication = uniqueCall(FUNCTION, id);
        if (publication < 0)
            return false;
        long source = FUNCTION.argument(publication, 0);
        int construction = -1;
        for (int i = 0; i < FUNCTION.callCount; i++)
            if (result(source, FUNCTION.callIndex(i)))
                construction = i;
        if (construction < 0)
            return false;
        create = FUNCTION.callTarget(construction);
        if (!callee(r, create) || CALLEE.callCount != 1
                || CALLEE.callTarget(0) != AudioClassBindings.classCall
                || !FirmwareFunction.isConstant(CALLEE.argument(0, 0), AudioClassBindings.active)
                || !FirmwareFunction.isConstant(CALLEE.argument(0, 1), 0xc003))
            return false;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i);
            if (target == 0 || target == id
                    || !result(FUNCTION.argument(i, 0), FUNCTION.callIndex(construction))
                    || !callee(r, target))
                continue;
            int low = CALLEE.store(0, sourceBytes, 4), high = CALLEE.store(0, sourceBytes + 4, 4);
            if (low >= 0 && high >= 0 && FirmwareFunction.isArgument(CALLEE.storedValue(low), 1)
                    && FirmwareFunction.isArgument(CALLEE.storedValue(high), 2)) {
                if (limits != 0 && limits != target)
                    return false;
                limits = target;
            }
            int store = CALLEE.store(0, sourceBytes == 120 ? 48 : 44, 4);
            if (store < 0)
                continue;
            for (int j = 0; j < CALLEE.callCount; j++)
                if (CALLEE.callTarget(j) == classCall2
                        && FirmwareFunction.isConstant(
                                CALLEE.argument(j, 0), AudioClassBindings.producer)
                        && FirmwareFunction.isConstant(CALLEE.argument(j, 1), 0xc003)
                        && FirmwareFunction.isConstant(CALLEE.argument(j, 2), 0)
                        && FirmwareFunction.isArgument(CALLEE.argument(j, 3), 0)
                        && result(CALLEE.storedValue(store), CALLEE.callIndex(j))) {
                    if (share != 0 && share != target)
                        return false;
                    share = target;
                }
        }
        if (limits == 0 || share == 0
                || !FUNCTION.read(
                        r, r.natives.entry(RomNatives.SOURCE, RomNatives.SOURCE_EOF), WINDOW))
            return false;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            int target = FUNCTION.callTarget(i),
                kind = FirmwareFunction.kind(FUNCTION.argument(i, 0));
            if (target == 0 || kind < FirmwareFunction.RESULT
                    || !AudioClassBindings.eofLayout(r, target, sourceBytes))
                continue;
            if (AudioClassBindings.eof != 0 && AudioClassBindings.eof != target)
                return false;
            AudioClassBindings.eof = target;
        }
        // Native code reads the queue fields and supplies its own 28-byte fragment.
        if (AudioClassBindings.eof == 0 || !callee(r, fragment) || !fragmentFields(CALLEE)
                || !callee(r, write))
            return false;
        int head = CALLEE.store(0, sourceBytes == 120 ? 16 : 12, 4);
        if (head < 0 || !FirmwareFunction.isArgument(CALLEE.storedValue(head), 1)
                || CALLEE.store(0, sourceBytes == 120 ? 52 : 48, 4) < 0
                || CALLEE.store(0, sourceBytes == 120 ? 56 : 52, 2) < 0)
            return false;
        volume = volume(r);
        return volume != 0 && r.error == 0;
    }

    private static boolean callee(FirmwareResolver r, int target) {
        // Compilers share return epilogues with preceding functions. Only the
        // reachable graph is decoded, inside this bounded implementation window.
        return CALLEE.readRange(r, target, (target & ~1) - 1024, 3072);
    }

    private static boolean result(long value, int callNode) {
        return FirmwareFunction.kind(value) == FirmwareFunction.RESULT + callNode
                && FirmwareFunction.offset(value) == 0;
    }

    private static int uniqueCall(FirmwareFunction function, int target) {
        int found = -1;
        if (target == 0)
            return -1;
        for (int i = 0; i < function.callCount; i++) {
            if (function.callTarget(i) != target)
                continue;
            if (found >= 0)
                return -1;
            found = i;
        }
        return found;
    }

    private static boolean consumes(
            FirmwareFunction function, int target, int construction, int argument) {
        int call = uniqueCall(function, target);
        return call >= 0
                && result(function.argument(call, argument), function.callIndex(construction));
    }

    /**
     * The optional fragment allocation merges r0 with a new allocation. Check
     * the data/length/flags stores against one unchanged base register instead
     * of pretending that merged pointer is still the caller's r0.
     */
    static boolean fragmentFields(FirmwareFunction function) {
        for (int i = 0; i < function.count; i++) {
            if (!function.instruction(i) || function.code.kind != FirmwareCode.STORE
                    || function.code.width != 4 || function.code.rm >= 0
                    || function.code.registers != 0 || function.code.postIndex
                    || function.code.writeback || function.code.immediate != 4)
                continue;
            int base = function.code.rn;
            if (!FirmwareFunction.isArgument(function.storedValue(i), 1))
                continue;
            boolean length = false, flags = false;
            // These fields are initialized in the same straight-line block.
            for (int j = 0; j < function.count; j++) {
                if (!function.instruction(j) || function.code.kind != FirmwareCode.STORE
                        || function.code.width != 4 || function.code.rn != base
                        || function.code.rm >= 0 || function.code.registers != 0
                        || function.code.postIndex || function.code.writeback)
                    continue;
                int offset = function.code.immediate;
                if (offset != 12 && offset != 16)
                    continue;
                if (!sameBase(function, i, j, base))
                    continue;
                if (offset == 12 && FirmwareFunction.isArgument(function.storedValue(j), 2))
                    length = true;
                if (offset == 16 && function.entryArgument(function.storedValue(j), 3))
                    flags = true;
            }
            if (length && flags)
                return true;
        }
        return false;
    }

    private static boolean sameBase(FirmwareFunction function, int a, int b, int register) {
        if (!function.sameBlock(a, b))
            return false;
        int start = Math.min(function.pointer(a) & ~1, function.pointer(b) & ~1);
        int end = Math.max(function.pointer(a) & ~1, function.pointer(b) & ~1);
        for (int i = 0; i < function.count; i++) {
            int address = function.pointer(i) & ~1;
            if (address < start || address >= end)
                continue;
            if (!function.instruction(i) || (function.code.writes & (1 << register)) != 0
                    || function.code.kind == FirmwareCode.BRANCH
                    || function.code.kind == FirmwareCode.CALL
                    || function.code.condition != FirmwareCode.ALWAYS)
                return false;
        }
        return true;
    }

    /** nSetLevel maps [0,100], then stores that call's result in the player. */
    private static int volume(FirmwareResolver r) {
        if (!FUNCTION.read(r, r.natives.entry(RomNatives.AUDIO, RomNatives.AUDIO_LEVEL), WINDOW))
            return 0;
        int found = 0;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            if (!FirmwareFunction.isConstant(FUNCTION.argument(i, 1), 0)
                    || !FirmwareFunction.isConstant(FUNCTION.argument(i, 2), 100))
                continue;
            int target = FUNCTION.callTarget(i);
            if (target == 0)
                continue;
            boolean stored = false;
            for (int j = 0; j < FUNCTION.count; j++) {
                if (!FUNCTION.instruction(j) || FUNCTION.code.kind != FirmwareCode.STORE
                        || FUNCTION.code.width != 4 || FUNCTION.code.registers != 0)
                    continue;
                long value = FUNCTION.storedValue(j), address = FUNCTION.memoryAddress(j);
                if (result(value, FUNCTION.callIndex(i))
                        && FirmwareFunction.kind(address) >= FirmwareFunction.RESULT)
                    stored = true;
            }
            if (!stored)
                continue;
            if (found != 0 && found != target)
                return 0;
            found = target;
        }
        return found;
    }
}
