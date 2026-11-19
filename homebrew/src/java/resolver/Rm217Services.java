/* SPDX-License-Identifier: MIT */
/** File, heap and clock services reached through named ROMized Java natives. */
final class Rm217Services {
    private Rm217Services() {}

    private static final FirmwareFunction READ = new FirmwareFunction();
    private static final FirmwareFunction WRITE = new FirmwareFunction();
    private static final FirmwareFunction CLOSE = new FirmwareFunction();
    private static final FirmwareFunction NATIVE = new FirmwareFunction();
    private static final FirmwareFunction ADAPTER = new FirmwareFunction();
    private static final FirmwareFunction WORK = new FirmwareFunction();
    private static final FirmwareCode CODE = new FirmwareCode();
    private static final int[] readThunks = new int[2], writeThunks = new int[2];

    static void prepare() {}

    private static boolean function(FirmwareResolver r, FirmwareFunction f, int entry) {
        // File natives share a short earlier stack-release/pop epilogue.
        return f.readRange(r, entry, (entry & ~1) - 1024, 2048) && !f.indirect && f.tails == 0;
    }

    private static boolean thunk(FirmwareResolver r, int entry) {
        if (!CODE.decode(r, entry) || CODE.kind != FirmwareCode.PUSH || CODE.registers != 0x4010)
            return false;
        int next = CODE.fallthrough;
        if (!CODE.decode(r, next) || CODE.kind != FirmwareCode.CALL || CODE.target == 0)
            return false;
        next = CODE.fallthrough;
        return CODE.decode(r, next) && CODE.kind == FirmwareCode.RETURN && CODE.registers == 0x8010;
    }

    private static int thunks(FirmwareResolver r, FirmwareFunction f, int[] output) {
        int count = 0;
        for (int i = 0; i < f.callCount; i++) {
            int target = f.callTarget(i);
            if (!thunk(r, target))
                continue;
            for (int j = 0; j < count; j++)
                if (output[j] == target)
                    return -1;
            if (count == output.length)
                return -1;
            output[count++] = target;
        }
        return count;
    }

    private static int call(FirmwareFunction f, int target) {
        int found = -1;
        for (int i = 0; i < f.callCount; i++) {
            if (f.callTarget(i) != target)
                continue;
            if (found >= 0)
                return -1;
            found = i;
        }
        return found;
    }

    private static boolean heapEntry(FirmwareResolver r, int entry, boolean allocate) {
        if (!CODE.decode(r, entry) || CODE.kind != FirmwareCode.PUSH || CODE.registers != 0x40f0)
            return false;
        if (!CODE.decode(r, CODE.fallthrough) || CODE.kind != FirmwareCode.ADD || CODE.rn != 0
                || CODE.rm != -1 || CODE.immediate != 0 || CODE.rd != (allocate ? 6 : 5))
            return false;
        if (allocate
                && (!CODE.decode(r, CODE.fallthrough) || CODE.kind != FirmwareCode.CONSTANT
                        || CODE.rd != 0 || CODE.value != 0))
            return false;
        if (!CODE.decode(r, CODE.fallthrough) || CODE.kind != FirmwareCode.SUB || CODE.rd != 13
                || CODE.rn != 13 || CODE.immediate != 52)
            return false;
        return allocate
                || CODE.decode(r, CODE.fallthrough) && CODE.kind == FirmwareCode.BRANCH
                && CODE.condition == 0;
    }

    private static int heap(FirmwareResolver r, boolean allocate) {
        int result = 0;
        for (int i = 0; i < READ.callCount; i++) {
            int candidate = READ.callTarget(i);
            if (call(WRITE, candidate) < 0 || !heapEntry(r, candidate, allocate))
                continue;
            if (result != 0)
                return 0;
            result = candidate;
        }
        return result;
    }

    private static boolean copiedBuffer(FirmwareFunction f, int alloc, int free, int io) {
        int allocation = call(f, alloc), release = call(f, free), transfer = call(f, io);
        if (allocation < 0 || release < 0 || transfer < 0)
            return false;
        long buffer = FirmwareFunction.value(FirmwareFunction.RESULT + f.callIndex(allocation), 0);
        return f.argument(transfer, 1) == buffer && f.argument(release, 0) == buffer;
    }

    private static boolean pathAdapter(
            FirmwareResolver r, int target, int free, int conversion, int gate) {
        if (!ADAPTER.read(r, target, 160) || ADAPTER.tails != 0 || ADAPTER.callCount < 4
                || ADAPTER.callTarget(0) != conversion || ADAPTER.callTarget(1) != gate
                || call(ADAPTER, free) < 0)
            return false;
        // Every adapter passes the converted path to its release operation.
        int release = call(ADAPTER, free);
        return ADAPTER.argument(release, 0)
                == FirmwareFunction.value(FirmwareFunction.RESULT + ADAPTER.callIndex(0), 0);
    }

    private static int open(FirmwareResolver r) {
        if (!function(r, NATIVE, r.natives.entry(RomNatives.FILES, RomNatives.FILE_OPEN)))
            return 0;
        int result = 0;
        for (int i = 0; i < NATIVE.callCount; i++) {
            if (!FirmwareFunction.isConstant(NATIVE.argument(i, 2), 384))
                continue;
            if (result != 0)
                return 0;
            result = NATIVE.callTarget(i);
        }
        return result;
    }

    private static int mkdir(FirmwareResolver r, int free, int conversion, int gate) {
        if (!function(r, NATIVE, r.natives.entry(RomNatives.FILES, RomNatives.FILE_MKDIR)))
            return 0;
        int result = 0;
        for (int i = 0; i < NATIVE.callCount; i++) {
            int target = NATIVE.callTarget(i);
            if (!pathAdapter(r, target, free, conversion, gate))
                continue;
            if (result != 0)
                return 0;
            result = target;
        }
        return result;
    }

    private static int unlink(FirmwareResolver r, int free, int conversion, int gate) {
        if (!function(r, NATIVE, r.natives.entry(RomNatives.FILES, RomNatives.FILE_DELETE)))
            return 0;
        int field = -1, getter = -1;
        for (int i = 0; i < NATIVE.callCount; i++) {
            long name = NATIVE.argument(i, 1);
            if (FirmwareFunction.kind(name) == FirmwareFunction.CONSTANT
                    && r.textAt(FirmwareFunction.offset(name), "isFile")) {
                if (field >= 0)
                    return 0;
                field = i;
            }
        }
        if (field < 0)
            return 0;
        long fieldID = FirmwareFunction.value(FirmwareFunction.RESULT + NATIVE.callIndex(field), 0);
        for (int i = 0; i < NATIVE.callCount; i++)
            if (NATIVE.argument(i, 1) == fieldID) {
                if (getter >= 0)
                    return 0;
                getter = i;
            }
        if (getter < 0)
            return 0;
        long isFile = FirmwareFunction.value(FirmwareFunction.RESULT + NATIVE.callIndex(getter), 0);
        int first = 0, limit = 0;
        for (int i = 0; i < NATIVE.count; i++) {
            if (!NATIVE.instruction(i) || NATIVE.code.kind != FirmwareCode.CMP
                    || NATIVE.code.rm >= 0 || NATIVE.code.immediate != 0)
                continue;
            int reg = NATIVE.code.rn, next = NATIVE.code.fallthrough;
            if (NATIVE.before(i, reg) != isFile || !CODE.decode(r, next)
                    || CODE.kind != FirmwareCode.BRANCH || CODE.condition != 0
                    || (CODE.target & ~1) <= (CODE.fallthrough & ~1))
                continue;
            if (first != 0)
                return 0;
            first = CODE.fallthrough & ~1;
            limit = CODE.target & ~1;
        }
        int result = 0;
        for (int i = 0; first != 0 && i < NATIVE.callCount; i++) {
            int site = NATIVE.callSite(i) & ~1, target = NATIVE.callTarget(i);
            if (site < first || site >= limit || !pathAdapter(r, target, free, conversion, gate))
                continue;
            if (result != 0)
                return 0;
            result = target;
        }
        return result;
    }

    private static int clock(FirmwareResolver r) {
        if (!NATIVE.read(r, r.natives.entry(RomNatives.TIME, RomNatives.TIME_MILLIS), 64)
                || NATIVE.callCount != 1 || NATIVE.indirect || NATIVE.tails != 0)
            return 0;
        if (!WORK.read(r, NATIVE.callTarget(0), 96) || WORK.callCount != 2 || WORK.tails != 0)
            return 0;
        int result = 0;
        for (int i = 0; i < WORK.callCount; i++) {
            if (!ADAPTER.read(r, WORK.callTarget(i), 96) || ADAPTER.callCount != 1
                    || ADAPTER.tails != 0 || !thunk(r, ADAPTER.callTarget(0)))
                continue;
            int mask = 0, base = 0;
            for (int j = 0; j < ADAPTER.count; j++) {
                if (!ADAPTER.instruction(j) || ADAPTER.code.kind != FirmwareCode.STORE
                        || ADAPTER.code.width != 4)
                    continue;
                long address = ADAPTER.memoryAddress(j);
                if (FirmwareFunction.kind(address) != FirmwareFunction.CONSTANT
                        || !r.ram(FirmwareFunction.offset(address)))
                    continue;
                int at = FirmwareFunction.offset(address);
                if (base == 0 || at < base)
                    base = at;
            }
            if (base == 0)
                continue;
            for (int j = 0; j < ADAPTER.count; j++) {
                if (!ADAPTER.instruction(j) || ADAPTER.code.kind != FirmwareCode.STORE)
                    continue;
                long address = ADAPTER.memoryAddress(j);
                if (FirmwareFunction.isConstant(address, base))
                    mask |= 1;
                if (FirmwareFunction.isConstant(address, base + 8))
                    mask |= 2;
                if (FirmwareFunction.isConstant(address, base + 12))
                    mask |= 4;
            }
            if (mask != 7)
                continue;
            CODE.decode(r, ADAPTER.callTarget(0));
            CODE.decode(r, CODE.fallthrough);
            if (result != 0)
                return 0;
            result = CODE.target;
        }
        if (result == 0 || !NATIVE.read(r, result, 128) || NATIVE.indirect || NATIVE.tails != 0)
            return 0;
        // Millisecond conversion uses microsecond scale, a 15-bit shift, then
        // unsigned 64-bit division by 1000; distinguish nearby raw tick helpers.
        int scale = 0, shift = 0, divisor = 0;
        for (int i = 0; i < NATIVE.callCount; i++) {
            if (FirmwareFunction.isConstant(NATIVE.argument(i, 2), 1000000))
                ++scale;
            if (FirmwareFunction.isConstant(NATIVE.argument(i, 2), 15))
                ++shift;
        }
        for (int i = 0; i < NATIVE.count; i++) {
            if (!NATIVE.instruction(i) || NATIVE.code.kind != FirmwareCode.LOAD
                    || NATIVE.code.registers != 12)
                continue;
            long location = NATIVE.before(i, NATIVE.code.rn);
            int address = FirmwareFunction.offset(location);
            if (FirmwareFunction.kind(location) == FirmwareFunction.CONSTANT && r.rom(address, 8)
                    && r.word(address) == 1000 && r.word(address + 4) == 0)
                ++divisor;
        }
        return scale == 1 && shift == 1 && divisor == 1 ? result : 0;
    }

    static boolean bind(FirmwareResolver r, boolean cached) {
        if (!r.nativeMethods(cached)
                || !function(r, READ, r.natives.entry(RomNatives.FILES, RomNatives.FILE_READ))
                || !function(r, WRITE, r.natives.entry(RomNatives.FILES, RomNatives.FILE_WRITE))
                || !function(r, CLOSE, r.natives.entry(RomNatives.FILES, RomNatives.FILE_CLOSE))
                || thunks(r, READ, readThunks) != 2 || thunks(r, WRITE, writeThunks) != 2)
            return false;
        int seek = 0, read = 0, write = 0;
        for (int i = 0; i < 2; i++) {
            if (readThunks[i] == writeThunks[0] || readThunks[i] == writeThunks[1]) {
                if (seek != 0)
                    return false;
                seek = readThunks[i];
            } else
                read = readThunks[i];
        }
        for (int i = 0; i < 2; i++)
            if (writeThunks[i] != seek)
                write = writeThunks[i];
        if (seek == 0 || read == 0 || write == 0 || thunks(r, CLOSE, readThunks) != 1)
            return false;
        int close = readThunks[0], alloc = heap(r, true), free = heap(r, false);
        if (alloc == 0 || free == 0 || !copiedBuffer(READ, alloc, free, read)
                || !copiedBuffer(WRITE, alloc, free, write))
            return false;
        int open = open(r);
        if (open == 0 || !ADAPTER.read(r, open, 128) || ADAPTER.callCount < 4)
            return false;
        int conversion = ADAPTER.callTarget(0), gate = ADAPTER.callTarget(1);
        if (!pathAdapter(r, open, free, conversion, gate))
            return false;
        int mkdir = mkdir(r, free, conversion, gate), unlink = unlink(r, free, conversion, gate);
        int clock = clock(r);
        if (mkdir == 0 || unlink == 0 || clock == 0 || r.error != 0)
            return false;
        int[] api = r.api;
        api[FirmwareApi.FW_FILESYS_OPEN] = open;
        api[FirmwareApi.FW_FILESYS_CLOSE] = close;
        api[FirmwareApi.FW_FILESYS_READ] = read;
        api[FirmwareApi.FW_FILESYS_WRITE] = write;
        api[FirmwareApi.FW_FILESYS_LSEEK] = seek;
        api[FirmwareApi.FW_FILESYS_UNLINK] = unlink;
        api[FirmwareApi.FW_FILESYS_MKDIR] = mkdir;
        api[FirmwareApi.FW_OS_BLOCK_ALLOC_NO_WAIT] = alloc;
        api[FirmwareApi.FW_OS_BLOCK_DEALLOC] = free;
        api[FirmwareApi.FW_OS_CURRENT_TIME_READ_IN_MS] = clock;
        return true;
    }
}
