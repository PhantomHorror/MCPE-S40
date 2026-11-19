/* SPDX-License-Identifier: MIT */
/** Read-only battery services identified by their shared monitor/accounting state. */
final class BatteryBindings {
    private BatteryBindings() {}
    // This small arithmetic root is not exported. Everything downstream is
    // selected by reachable calls, effective addresses and the public field ABI.
    private static final RomSearch ROOT =
            new RomSearch(new RomRecipe[] {BatteryPatterns.BATTERY_CAPACITY()});
    private static final FirmwareFunction FUNCTION = new FirmwareFunction();
    private static final FirmwareFunction CALLEE = new FirmwareFunction();
    private static final FirmwareCode ENTRY = new FirmwareCode();
    private static final int[] CALLS = new int[64], SITES = new int[64], REFERENCES = new int[64];
    private static int monitor, charge, model;

    static void prepare() {}

    static boolean bind(FirmwareResolver r) {
        if (!"RM-443".equals(r.familyId()) || !ROOT.resolve(r))
            return false;
        int capacity = ROOT.address(0) | 1;
        if (!FUNCTION.read(r, capacity, 64) || FUNCTION.callCount != 3
                || FUNCTION.callTarget(1) != FUNCTION.callTarget(2))
            return false;
        int nominal = FUNCTION.callTarget(1);
        int nominalAddress = getter(r, nominal, 2);
        int estimate = 0;
        for (int i = 0; i < FUNCTION.count; i++) {
            int address = access(FUNCTION, i, FirmwareCode.LOAD, 4);
            if (address != 0) {
                if (estimate != 0)
                    return false;
                estimate = address;
            }
        }
        if (!r.ram(estimate, 4) || nominalAddress == 0)
            return false;
        // The model's nominal capacity is a halfword at +44. Its invalid flag
        // and the two double-precision energy accumulators are checked below.
        model = nominalAddress - 44;
        int resume = findMonitor(r, capacity, estimate);
        if (resume == 0 || !FUNCTION.read(r, resume, 768) || FUNCTION.callCount > CALLS.length)
            return false;
        int count = FUNCTION.callCount;
        for (int i = 0; i < count; i++)
            CALLS[i] = FUNCTION.callTarget(i);
        int delta = 0, energy = 0;
        charge = 0;
        for (int i = 0; i < count; i++) {
            int target = CALLS[i];
            boolean duplicate = false;
            for (int j = 0; j < i; j++)
                if (CALLS[j] == target)
                    duplicate = true;
            if (duplicate || target == 0)
                continue;
            int accounting = deltaState(r, target);
            if (accounting != 0) {
                if (delta != 0)
                    return false;
                delta = target;
                charge = accounting;
            }
            if (energyState(r, target, model)) {
                if (energy != 0)
                    return false;
                energy = target;
            }
        }
        if (delta == 0 || energy == 0 || !r.ram(charge, 32) || !r.ram(model - 64, 112))
            return false;
        int bars = findGetter(r, (capacity & ~1) - 128, 256, monitor + 4, 1);
        int voltage = findGetter(r, (capacity & ~1) - 128, 256, monitor + 38, 2);
        int complete = findGetter(r, (delta & ~1) - 2048, 4096, charge + 28, 1);
        if (bars == 0 || voltage == 0 || complete == 0)
            return false;
        int charger = statusCharger(r, capacity & ~1, bars);
        if (charger == 0 || r.error != 0)
            return false;
        int[] api = r.api;
        api[FirmwareApi.BATTERY_CAPACITY] = capacity;
        api[FirmwareApi.BATTERY_NOMINAL] = nominal;
        api[FirmwareApi.BATTERY_BARS] = bars;
        api[FirmwareApi.BATTERY_VOLTAGE] = voltage;
        api[FirmwareApi.BATTERY_CHARGER] = charger;
        api[FirmwareApi.BATTERY_ESTIMATE] = estimate;
        api[FirmwareApi.BATTERY_CHARGE] = charge + 12;
        api[FirmwareApi.BATTERY_ACCOUNTED] = charge + 20;
        api[FirmwareApi.BATTERY_COMPLETE] = charge + 28;
        api[FirmwareApi.BATTERY_PAUSED] = monitor + 15;
        api[FirmwareApi.BATTERY_USED_ENERGY] = model - 64;
        api[FirmwareApi.BATTERY_EMPTY_ENERGY] = model - 40;
        api[FirmwareApi.BATTERY_MODEL_INVALID] = model + 28;
        api[FirmwareApi.BATTERY_ABI] = FirmwareApi.BATTERY_ABI_RM443;
        return true;
    }

    /** A RAM load returned unchanged, without calls or a hidden caller frame. */
    private static int getter(FirmwareResolver r, int target, int width) {
        if (!CALLEE.read(r, target, 32) || CALLEE.callCount != 0 || CALLEE.returns != 1
                || !CALLEE.balancedReturns())
            return 0;
        int result = 0;
        for (int i = 0; i < CALLEE.count; i++) {
            if (!CALLEE.instruction(i) || CALLEE.code.kind != FirmwareCode.RETURN)
                continue;
            long value = CALLEE.before(i, 0);
            int load = FirmwareFunction.kind(value) - FirmwareFunction.LOADED;
            if (load < 0 || FirmwareFunction.offset(value) != 0 || !CALLEE.instruction(load)
                    || CALLEE.code.signedLoad)
                return 0;
            result = access(CALLEE, load, FirmwareCode.LOAD, width);
        }
        return r.ramBytes(result, width) ? result : 0;
    }

    private static int findGetter(
            FirmwareResolver r, int start, int bytes, int address, int width) {
        if (!r.rom(start, bytes))
            return 0;
        int result = 0;
        for (int at = start; at - start < bytes; at += 2) {
            if (!ENTRY.decode(r, at | 1) || ENTRY.kind != FirmwareCode.LITERAL)
                continue;
            if (getter(r, at | 1, width) != address)
                continue;
            if (result != 0)
                return 0;
            result = at | 1;
        }
        return result;
    }

    /** Absolute address of a scalar load/store; unknown provenance is rejected. */
    private static int access(FirmwareFunction f, int index, int kind, int width) {
        if (!f.instruction(index) || f.code.kind != kind || f.code.width != width
                || f.code.registers != 0)
            return 0;
        long address = f.memoryAddress(index);
        return FirmwareFunction.kind(address) == FirmwareFunction.CONSTANT
                ? FirmwareFunction.offset(address)
                : 0;
    }

    private static boolean has(FirmwareFunction f, int kind, int width, int address) {
        for (int i = 0; i < f.count; i++)
            if (access(f, i, kind, width) == address)
                return true;
        return false;
    }

    private static boolean writes(FirmwareFunction f, int width, int address, int value) {
        for (int i = 0; i < f.count; i++)
            if (access(f, i, FirmwareCode.STORE, width) == address
                    && FirmwareFunction.isConstant(f.storedValue(i), value))
                return true;
        return false;
    }

    private static boolean literalReference(FirmwareFunction f, int address) {
        for (int i = 0; i < f.count; i++)
            if (f.instruction(i) && f.code.kind == FirmwareCode.LITERAL && f.code.value == address)
                return true;
        return false;
    }

    /** Reach the transition setter through callers of the capacity getter. */
    private static int findMonitor(FirmwareResolver r, int capacity, int estimate) {
        int start = (capacity & ~1) - 4096;
        int count = FirmwareCode.findCallers(r, capacity, start, 36864, SITES);
        if (count < 0)
            return 0;
        int result = 0;
        for (int c = 0; c < count; c++) {
            if ((SITES[c] & 1) == 0)
                continue;
            int call = SITES[c] & ~1;
            for (int at = call - 384; at < call; at += 2) {
                if (!ENTRY.decode(r, at | 1) || ENTRY.kind != FirmwareCode.PUSH
                        || !FUNCTION.read(r, at | 1, 768) || FUNCTION.tails != 0
                        || FUNCTION.returns != 1)
                    continue;
                boolean reachesRoot = false;
                for (int i = 0; i < FUNCTION.callCount; i++)
                    if (FUNCTION.callSite(i) == SITES[c] && FUNCTION.callTarget(i) == capacity)
                        reachesRoot = true;
                if (!reachesRoot)
                    continue;
                for (int i = 0; i < FUNCTION.callCount; i++) {
                    int target = FUNCTION.callTarget(i);
                    if (target == 0 || target == result)
                        continue;
                    int candidate = monitorState(r, target, estimate);
                    if (candidate == 0)
                        continue;
                    if (result != 0)
                        return 0;
                    result = target;
                    monitor = candidate;
                }
            }
        }
        return result;
    }

    /** Called setter shares the estimate and owns the state/pause bytes. */
    private static int monitorState(FirmwareResolver r, int target, int estimate) {
        if (!CALLEE.read(r, target, 768) || CALLEE.tails != 0 || CALLEE.returns != 1
                || CALLEE.callCount < 3 || !literalReference(CALLEE, estimate)
                || !has(CALLEE, FirmwareCode.LOAD, 4, estimate)
                || !has(CALLEE, FirmwareCode.STORE, 4, estimate))
            return 0;
        int candidate = 0;
        for (int i = 0; i < CALLEE.count; i++) {
            int address = access(CALLEE, i, FirmwareCode.STORE, 1);
            if (address != 0 && FirmwareFunction.isArgument(CALLEE.storedValue(i), 0)) {
                if (candidate != 0)
                    return 0;
                candidate = address - 12;
            }
        }
        return r.ram(candidate, 64) && has(CALLEE, FirmwareCode.LOAD, 1, candidate + 12)
                        && has(CALLEE, FirmwareCode.LOAD, 1, candidate + 19)
                        && writes(CALLEE, 1, candidate + 15, 0)
                        && writes(CALLEE, 1, candidate + 15, 1)
                ? candidate
                : 0;
    }

    /** Charge delta reads current/accounted words, then advances the accounting record. */
    private static int deltaState(FirmwareResolver r, int target) {
        if (!CALLEE.read(r, target, 128) || CALLEE.callCount != 1 || CALLEE.returns != 1
                || !FirmwareFunction.isConstant(CALLEE.argument(0, 1), 3600))
            return 0;
        int result = 0;
        for (int i = 0; i < CALLEE.count; i++) {
            int address = access(CALLEE, i, FirmwareCode.STORE, 4);
            int candidate = address - 20;
            if (address == 0 || !r.ram(candidate, 32)
                    || !has(CALLEE, FirmwareCode.LOAD, 4, candidate + 12)
                    || !has(CALLEE, FirmwareCode.LOAD, 4, candidate + 16)
                    || !has(CALLEE, FirmwareCode.LOAD, 4, candidate + 20)
                    || !has(CALLEE, FirmwareCode.STORE, 4, candidate + 16))
                continue;
            if (result != 0)
                return 0;
            result = candidate;
        }
        return result;
    }

    /** Model invalid flag, double accumulators and the stock 1000/3600 conversion table. */
    private static boolean energyState(FirmwareResolver r, int target, int base) {
        if (!CALLEE.read(r, target, 384) || CALLEE.callCount < 5
                || !has(CALLEE, FirmwareCode.LOAD, 2, base + 28)
                || !has(CALLEE, FirmwareCode.LOAD, 4, base - 64)
                || !has(CALLEE, FirmwareCode.LOAD, 4, base - 60)
                || !has(CALLEE, FirmwareCode.LOAD, 4, base - 40)
                || !has(CALLEE, FirmwareCode.LOAD, 4, base - 36)
                || !has(CALLEE, FirmwareCode.STORE, 4, base - 64)
                || !has(CALLEE, FirmwareCode.STORE, 4, base - 60)
                || !has(CALLEE, FirmwareCode.STORE, 4, base + 16))
            return false;
        int constants = 0;
        for (int i = 0; i < CALLEE.count; i++) {
            if (!CALLEE.instruction(i) || CALLEE.code.kind != FirmwareCode.LITERAL)
                continue;
            int value = CALLEE.code.value;
            if (!r.rom(value, 40) || (value & 3) != 0 || r.word(value) != 0
                    || r.word(value + 4) != 0 || r.word(value + 24) != 0
                    || r.word(value + 28) != 0x408f4000 || r.word(value + 32) != 0
                    || r.word(value + 36) != 0x40ac2000)
                continue;
            if (constants != 0 && constants != value)
                return false;
            constants = value;
        }
        return constants != 0;
    }

    /** Stock notification fields 19 and 22 contain charger state and battery bars. */
    private static int statusCharger(FirmwareResolver r, int start, int bars) {
        int count = FirmwareCode.findCallers(r, bars, start, 32768, SITES);
        if (count < 0)
            return 0;
        int result = 0, status = 0;
        for (int c = 0; c < count; c++) {
            if ((SITES[c] & 1) == 0)
                continue;
            int call = SITES[c] & ~1;
            for (int at = call - 256; at < call; at += 2) {
                if (!ENTRY.decode(r, at | 1) || ENTRY.kind != FirmwareCode.PUSH
                        || !FUNCTION.read(r, at | 1, 512) || FUNCTION.returns != 1
                        || FUNCTION.tails != 0)
                    continue;
                int charger = 0, fields = 0;
                for (int i = 0; i < FUNCTION.callCount; i++) {
                    boolean barField = FirmwareFunction.isConstant(FUNCTION.argument(i, 1), 22)
                            && FirmwareFunction.isConstant(FUNCTION.argument(i, 2), 4);
                    long value = FUNCTION.argument(i, barField ? 3 : 2);
                    int producer = FirmwareFunction.kind(value) - FirmwareFunction.RESULT;
                    if (producer < 0 || producer >= FirmwareFunction.CAPACITY
                            || FirmwareFunction.offset(value) != 0
                            || !FUNCTION.instruction(producer)
                            || FUNCTION.code.kind != FirmwareCode.CALL)
                        continue;
                    int getter = FUNCTION.code.target;
                    if (getter == bars && barField)
                        fields |= 2;
                    if (FirmwareFunction.isConstant(FUNCTION.argument(i, 1), 19)
                            && getter(r, getter, 1) != 0) {
                        if (charger != 0) {
                            fields = 0;
                            break;
                        }
                        charger = getter;
                        fields |= 1;
                    }
                }
                if (fields != 3
                        || FirmwareCode.findCallers(r, at | 1, start - 8192, 40960, REFERENCES)
                                <= 0)
                    continue;
                if (status != 0 && status != at)
                    return 0;
                status = at;
                result = charger;
            }
        }
        return result;
    }
}
