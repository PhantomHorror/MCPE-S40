/* SPDX-License-Identifier: MIT */
/** Audio services reached through named ComMgr classes and their declared methods. */
final class AudioClassBindings {
    private static final FirmwareFunction METHOD = new FirmwareFunction();
    private static final FirmwareFunction CALLEE = new FirmwareFunction();
    private static final int INITIALIZE = 0xc004, DESTROY = 0xc005, UNREGISTER = 0xc006,
                             RECEIVE = 0xc009, CONSTRUCT = 0xc003;
    private static final int METHOD_WINDOW = 1024, LEAF_WINDOW = 256;
    private static final int[] RECEIVE_CALLS = new int[64];
    static int parent, source, producer, active, register, ready, unregister, delete;
    static int eof, classCall, free;

    static void prepare() {}

    static boolean bind(FirmwareResolver r, int sourceBytes) {
        parent = source = producer = active = register = ready = unregister = delete = 0;
        eof = classCall = free = 0;
        boolean device = sourceBytes == 120;
        int parentBytes = device ? 16 : 12;
        int indexField = sourceBytes == 96 ? 8 : device ? 12 : 10;
        int producerField = device ? 16 : 12;
        int clearField = device ? 36 : 32, stateField = device ? 64 : 55;
        parent = r.classes.find(r, RomClasses.CONNECTION, parentBytes);
        source = r.classes.find(r, RomClasses.SOURCE, sourceBytes);
        producer = r.classes.find(r, RomClasses.PRODUCER, device ? 24 : 20);
        active = r.classes.find(r, RomClasses.ACTIVE_SOURCE, sourceBytes + 12);
        if (parent == 0 || source == 0 || producer == 0 || active == 0
                || r.word(source + 4) != parent || r.word(producer + 4) != parent
                || r.word(active + 4) != source)
            return false;
        if (r.hasExports()) {
            // Names identify these services. Check the consumed object layout
            // in Ready, rather than rediscovering every named function through
            // the class constructor/destructor graph.
            register = r.api[FirmwareApi.AUDIO_REGISTER_OBJECT];
            ready = r.api[FirmwareApi.AUDIO_READY];
            unregister = r.api[FirmwareApi.AUDIO_UNREGISTER_OBJECT];
            delete = r.api[FirmwareApi.AUDIO_DELETE_MESSAGE];
            classCall = r.api[FirmwareApi.AUDIO_CLASS_CALL];
            free = r.api[FirmwareApi.FW_OS_BLOCK_DEALLOC];
            return free != 0 && CALLEE.read(r, ready, METHOD_WINDOW)
                    && loadsArgument(CALLEE, indexField, 2) && storesImmediate(CALLEE, 14, 1, 3);
        }
        int init = FirmwareClasses.firstDeclared(r, producer, INITIALIZE);
        if (!METHOD.read(r, init, METHOD_WINDOW))
            return false;
        int sourceStore = METHOD.store(0, producerField, 4);
        if (sourceStore < 0 || !FirmwareFunction.isArgument(METHOD.storedValue(sourceStore), 3))
            return false;
        for (int i = 0; i < METHOD.callCount; i++) {
            if (FirmwareFunction.isArgument(METHOD.argument(i, 0), 0)
                    && FirmwareFunction.isConstant(METHOD.argument(i, 1), 0)
                    && FirmwareFunction.isConstant(METHOD.argument(i, 2), 0)) {
                if (register != 0)
                    return false;
                register = METHOD.callTarget(i);
            }
        }
        for (int i = 0; i < METHOD.callCount; i++) {
            int target = METHOD.callTarget(i);
            if (target == 0 || target == register
                    || !FirmwareFunction.isArgument(METHOD.argument(i, 0), 0))
                continue;
            if (!CALLEE.read(r, target, METHOD_WINDOW) || !loadsArgument(CALLEE, indexField, 2)
                    || !storesImmediate(CALLEE, 14, 1, 3))
                continue;
            if (ready != 0)
                return false;
            ready = target;
        }
        int detach = FirmwareClasses.firstDeclared(r, parent, UNREGISTER);
        if (register == 0 || ready == 0 || !METHOD.read(r, detach, LEAF_WINDOW)
                || METHOD.callCount != 1 || !FirmwareFunction.isArgument(METHOD.argument(0, 0), 0))
            return false;
        unregister = METHOD.callTarget(0);
        if (!CALLEE.read(r, unregister, METHOD_WINDOW) || !loadsArgument(CALLEE, indexField, 2))
            return false;
        int receive = FirmwareClasses.firstDeclared(r, producer, RECEIVE);
        if (!METHOD.read(r, receive, METHOD_WINDOW) || METHOD.callCount > RECEIVE_CALLS.length)
            return false;
        int receiveCount = METHOD.callCount;
        for (int i = 0; i < receiveCount; i++) {
            int target = METHOD.callTarget(i);
            RECEIVE_CALLS[i] = target;
            if (FirmwareFunction.isArgument(METHOD.argument(i, 0), 0)
                    && FirmwareFunction.isConstant(METHOD.argument(i, 1), DESTROY)) {
                if (classCall != 0)
                    return false;
                classCall = target;
            }
            if (target == 0 || !CALLEE.read(r, target, METHOD_WINDOW))
                continue;
            int clear = CALLEE.store(0, clearField, 4);
            if (clear >= 0 && FirmwareFunction.isConstant(CALLEE.storedValue(clear), 0)
                    && CALLEE.store(0, stateField, 1) >= 0) {
                if (eof != 0)
                    return false;
                eof = target;
            }
        }
        // The producer and source receive methods share the message destructor.
        // It frees the allocation preceding the public message by eight bytes.
        int sourceReceive = FirmwareClasses.firstDeclared(r, source, RECEIVE);
        if (eof == 0 || classCall == 0 || !METHOD.read(r, sourceReceive, METHOD_WINDOW))
            return false;
        for (int i = 0; i < METHOD.callCount; i++) {
            int target = METHOD.callTarget(i);
            boolean shared = false;
            for (int j = 0; j < receiveCount; j++)
                if (target != 0 && target == RECEIVE_CALLS[j])
                    shared = true;
            if (!shared || !CALLEE.read(r, target, LEAF_WINDOW))
                continue;
            for (int j = 0; j < CALLEE.callCount; j++) {
                long argument = CALLEE.argument(j, 0);
                if (FirmwareFunction.kind(argument) != FirmwareFunction.ARG0
                        || FirmwareFunction.offset(argument) != -8)
                    continue;
                if (delete != 0)
                    return false;
                delete = target;
                free = CALLEE.callTarget(j);
            }
        }
        if (delete == 0 || free == 0)
            return false;
        return r.error == 0;
    }

    /** EOF owns the source's completion state and pending-consumer pointer. */
    static boolean eofLayout(FirmwareResolver r, int target, int sourceBytes) {
        if (!CALLEE.read(r, target, METHOD_WINDOW))
            return false;
        int clear = CALLEE.store(0, sourceBytes == 120 ? 36 : 32, 4);
        return clear >= 0 && FirmwareFunction.isConstant(CALLEE.storedValue(clear), 0)
                && CALLEE.store(0, sourceBytes == 120 ? 64 : 55, 1) >= 0;
    }

    /** CallClass2 uses the same method lookup as CallClass0 and forwards its payload. */
    static boolean dispatcher(FirmwareResolver r, int target) {
        int lookup = dispatcherLookup(r, classCall, false);
        return lookup != 0 && lookup == dispatcherLookup(r, target, true);
    }

    private static int dispatcherLookup(FirmwareResolver r, int entry, boolean payload) {
        // Some compilers branch to the preceding dispatcher's shared epilogue.
        int prefix = r.rom((entry & ~1) - 64, 2) ? 64 : 0;
        if (!CALLEE.readRange(r, entry, (entry & ~1) - prefix, LEAF_WINDOW + prefix)
                || !CALLEE.balancedReturns() || CALLEE.callCount != 2 || CALLEE.callTarget(0) == 0
                || CALLEE.callTarget(1) != 0)
            return 0;
        int lookup = CALLEE.callTarget(0);
        for (int i = 0; i < 2; i++)
            if (!FirmwareFunction.isArgument(CALLEE.argument(i, 0), 0)
                    || !FirmwareFunction.isArgument(CALLEE.argument(i, 1), 1))
                return 0;
        for (int argument = 2; argument < 4; argument++) {
            long value = CALLEE.argument(1, argument);
            if (payload ? !CALLEE.entryArgument(value, argument)
                        : !FirmwareFunction.isConstant(value, 0))
                return 0;
        }
        int invocation = CALLEE.callIndex(1);
        if (!CALLEE.instruction(invocation) || CALLEE.code.rm < 0)
            return 0;
        long method = CALLEE.before(invocation, CALLEE.code.rm);
        return FirmwareFunction.kind(method) == FirmwareFunction.RESULT + CALLEE.callIndex(0)
                        && FirmwareFunction.offset(method) == 0
                ? lookup
                : 0;
    }

    private static boolean loadsArgument(FirmwareFunction function, int field, int width) {
        for (int i = 0; i < function.count; i++) {
            if (!function.instruction(i) || function.code.kind != FirmwareCode.LOAD
                    || function.code.width != width)
                continue;
            long address = function.memoryAddress(i);
            if (FirmwareFunction.kind(address) == FirmwareFunction.ARG0
                    && FirmwareFunction.offset(address) == field)
                return true;
        }
        return false;
    }

    private static boolean storesImmediate(
            FirmwareFunction function, int offset, int width, int value) {
        for (int i = 0; i < function.count; i++) {
            if (function.instruction(i) && function.code.kind == FirmwareCode.STORE
                    && function.code.registers == 0 && function.code.rm < 0
                    && !function.code.postIndex && !function.code.writeback
                    && function.code.immediate == offset && function.code.width == width
                    && FirmwareFunction.isConstant(function.storedValue(i), value))
                return true;
        }
        return false;
    }
}
