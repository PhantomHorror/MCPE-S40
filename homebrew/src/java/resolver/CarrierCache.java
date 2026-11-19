/* SPDX-License-Identifier: MIT */
/** Cache maintenance contract shared by the first carrier and normal discovery. */
final class CarrierCache {
    private CarrierCache() {}

    /** Resolve this class before the caller opens a forged memory view. */
    static void prepare() {}

    /** No allocation or resolver state is needed while the ROM view is active. */
    static boolean validate(FirmwareProfile profile, int[] view, int viewBase, int firstStart,
            int firstBytes, int secondStart, int secondBytes, int cache, int bytecodeSync) {
        if (!mapped(view, viewBase, firstStart, firstBytes)
                || (secondBytes != 0 && !mapped(view, viewBase, secondStart, secondBytes)))
            return false;
        FirmwareResolver.Pattern[] patterns = profile.patterns;
        if (!matches(patterns[ResolverPatterns.CACHE], view, viewBase, firstStart, firstBytes,
                    secondStart, secondBytes, cache))
            return false;
        // Inline cache implementations are completely described by CACHE.
        if (patterns.length <= ResolverPatterns.BYTECODE_SYNC
                || patterns[ResolverPatterns.BYTECODE_SYNC] == null)
            return true;
        // The loader synchronizes method.code using its actual code length.
        if (!matches(patterns[ResolverPatterns.BYTECODE_SYNC], view, viewBase, firstStart,
                    firstBytes, secondStart, secondBytes, bytecodeSync)
                || armBranch(view, viewBase, bytecodeSync + 8) != cache
                || !contains(firstStart, firstBytes, secondStart, secondBytes, cache, 52))
            return false;
        int dataVeneer = word(view, viewBase, cache + 44);
        int instructionVeneer = word(view, viewBase, cache + 48);
        if ((dataVeneer & 1) == 0 || (instructionVeneer & 1) == 0
                || !matches(patterns[ResolverPatterns.DCACHE_VENEER], view, viewBase, firstStart,
                        firstBytes, secondStart, secondBytes, dataVeneer & ~1)
                || !matches(patterns[ResolverPatterns.ICACHE_VENEER], view, viewBase, firstStart,
                        firstBytes, secondStart, secondBytes, instructionVeneer & ~1))
            return false;
        int dataRange = thumbCall(view, viewBase, firstStart, firstBytes, secondStart, secondBytes,
                (dataVeneer & ~1) + 2);
        int instructionRange = thumbCall(view, viewBase, firstStart, firstBytes, secondStart,
                secondBytes, (instructionVeneer & ~1) + 2);
        int drain = thumbCall(view, viewBase, firstStart, firstBytes, secondStart, secondBytes,
                (dataVeneer & ~1) + 6);
        if (!matches(patterns[ResolverPatterns.DCACHE_RANGE], view, viewBase, firstStart,
                    firstBytes, secondStart, secondBytes, dataRange)
                || !matches(patterns[ResolverPatterns.ICACHE_RANGE], view, viewBase, firstStart,
                        firstBytes, secondStart, secondBytes, instructionRange)
                || !matches(patterns[ResolverPatterns.WRITE_BUFFER], view, viewBase, firstStart,
                        firstBytes, secondStart, secondBytes, drain))
            return false;
        // Large images use the whole-D-cache path instead of the range loop.
        int threshold = dataRange + 8 + (word(view, viewBase, dataRange) & 4095);
        return contains(firstStart, firstBytes, secondStart, secondBytes, threshold, 4)
                && (threshold & 3) == 0 && word(view, viewBase, threshold) == 32767
                && matches(patterns[ResolverPatterns.DCACHE_ALL], view, viewBase, firstStart,
                        firstBytes, secondStart, secondBytes,
                        armBranch(view, viewBase, dataRange + 12));
    }

    private static boolean mapped(int[] view, int base, int start, int bytes) {
        int index = (start - base) >>> 2;
        return ((base | start | bytes) & 3) == 0 && bytes >= 0 && index <= view.length
                && (bytes >>> 2) <= view.length - index;
    }

    private static boolean contains(int firstStart, int firstBytes, int secondStart,
            int secondBytes, int address, int bytes) {
        int first = address - firstStart, second = address - secondStart;
        return bytes >= 0
                && ((first >= 0 && first <= firstBytes - bytes)
                        || (secondBytes != 0 && second >= 0 && second <= secondBytes - bytes));
    }

    private static int word(int[] view, int base, int address) {
        return view[(address - base) >>> 2];
    }

    private static int half(int[] view, int base, int address) {
        return (word(view, base, address) >>> ((address & 2) * 8)) & 65535;
    }

    private static boolean matches(FirmwareResolver.Pattern pattern, int[] view, int base,
            int firstStart, int firstBytes, int secondStart, int secondBytes, int address) {
        for (; pattern != null; pattern = pattern.alternative) {
            if ((address & (pattern.alignment - 1)) != 0
                    || !contains(firstStart, firstBytes, secondStart, secondBytes, address,
                            pattern.size))
                continue;
            int i = 0;
            while (i < pattern.words.length
                    && (half(view, base, address + 2 * i) & pattern.masks[i]) == pattern.words[i])
                i++;
            if (i == pattern.words.length)
                return true;
        }
        return false;
    }

    // The surrounding recipes already establish the ARM branch and Thumb call opcodes.
    private static int armBranch(int[] view, int base, int address) {
        return address + 8 + ((word(view, base, address) << 8) >> 6);
    }

    private static int thumbCall(int[] view, int base, int firstStart, int firstBytes,
            int secondStart, int secondBytes, int address) {
        int first = half(view, base, address), second = half(view, base, address + 2);
        int displacement = ((first & 2047) << 12) | ((second & 2047) << 1);
        int target = address + 4 + ((displacement << 9) >> 9);
        target = (second & 0xf800) == 0xe800 ? target & ~3 : target | 1;
        // Follow the same bounded ARM/Thumb interworking veneers as normal calls.
        for (int depth = 0; depth < 4; depth++) {
            int entry = target & ~1;
            if (((target & 1) == 0 && (target & 3) != 0)
                    || !contains(firstStart, firstBytes, secondStart, secondBytes, entry, 8))
                return 0;
            if ((target & 1) != 0 && (entry & 3) == 0
                    && contains(firstStart, firstBytes, secondStart, secondBytes, entry, 12)
                    && word(view, base, entry) == 0x46c04778
                    && word(view, base, entry + 4) == 0xe51ff004) {
                target = word(view, base, entry + 8);
            } else if ((target & 3) == 0 && word(view, base, target) == 0xe51ff004) {
                target = word(view, base, target + 4);
            } else {
                return target;
            }
        }
        return 0;
    }
}
