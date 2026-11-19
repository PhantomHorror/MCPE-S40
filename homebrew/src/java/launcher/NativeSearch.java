/* SPDX-License-Identifier: MIT */
/**
 * Optional, allocation-free native candidate producer for firmware discovery.
 * Its immutable Java switch cells locate the cache API before any ROM address
 * is known. The VM loaded/synchronized those cells through the normal Java
 * path. A checked cache call then makes the generic PIC scanner executable.
 * All objects/resources are prepared before the arbitrary-read window opens.
 */
final class NativeSearch extends ScanAccelerator {
    private static final int HEADER_WORDS = 12, FILTER_WORDS_MAX = 256;
    private static final int OUTPUT_WORD = HEADER_WORDS + FILTER_WORDS_MAX;
    private static final int OUTPUT_PAIRS = 1024;
    final NativeSearchCarrier owner = new NativeSearchCarrier();
    private final int[] exchange = new int[OUTPUT_WORD + OUTPUT_PAIRS * 2];
    private final int[] code;
    private final FirmwareProfile profile;
    private final int entryOffset, requestOffset;
    private int[] view;
    private int base, method, carrier, savedScanLiteral, savedCacheLiteral;
    private int exchangeAddress, codeAddress, first, firstBytes, second, secondBytes;
    private int cache, bytecodeSync;
    private boolean patched, ready;

    NativeSearch(FirmwareProfile selected, byte[] image) {
        profile = selected;
        int size = image == null || image.length < 20 ? 0 : little(image, 16);
        if (size <= 0 || (size & 3) != 0 || size > 16384 || image.length != size + 20
                || little(image, 0) != 0x5343414e || little(image, 4) != 1)
            throw new IllegalArgumentException("Invalid search image");
        entryOffset = little(image, 8);
        requestOffset = little(image, 12);
        if (((entryOffset | requestOffset) & 3) != 0 || entryOffset < 0 || entryOffset >= size
                || requestOffset < 0 || requestOffset > size - 4)
            throw new IllegalArgumentException("Invalid search entry");
        code = new int[size / 4];
        for (int i = 0; i < code.length; ++i)
            code[i] = little(image, 20 + i * 4);
        // Execute the ordinary Java path before any forged-array interval.
        if (NativeSearchCarrier.carrier(0) != 1 || NativeSearchCarrier.BODY.length == 0)
            throw new IllegalArgumentException("Invalid search carrier");
        RomRanges.prepare();
        CarrierCache.prepare();
    }

    private static int little(byte[] bytes, int at) {
        return (bytes[at] & 255) | ((bytes[at + 1] & 255) << 8) | ((bytes[at + 2] & 255) << 16)
                | (bytes[at + 3] << 24);
    }

    /** False leaves no binding installed; the caller uses its Java scanner. */
    boolean open(int[] memory, int origin, Object[] pointers, int pointerWord) {
        view = memory;
        base = origin;
        Object previous = pointers[0];
        try {
            pointers[0] = owner;
            int object = memory[pointerWord];
            pointers[0] = exchange;
            int requestObject = memory[pointerWord];
            pointers[0] = code;
            int codeObject = memory[pointerWord];
            if (!ram(object, 4) || !ram(requestObject, KvmLayout.ARRAY_DATA + exchange.length * 4)
                    || !ram(codeObject, KvmLayout.ARRAY_DATA + code.length * 4))
                return false;
            exchangeAddress = requestObject + KvmLayout.ARRAY_DATA;
            codeAddress = codeObject + KvmLayout.ARRAY_DATA;
            if (!methods(object) || !bounds())
                return false;
            savedScanLiteral = read(carrier + NativeSearchCarrier.SCAN_LITERAL);
            savedCacheLiteral = read(carrier + NativeSearchCarrier.CACHE_LITERAL);
            patched = true;
            write(carrier + NativeSearchCarrier.SCAN_LITERAL, exchangeAddress);
            write(carrier + NativeSearchCarrier.CACHE_LITERAL, exchangeAddress);
            write(method + KvmLayout.METHOD_CODE, (carrier + NativeSearchCarrier.SCAN_ENTRY) | 1);
            if (!recipeAt(ResolverPatterns.CACHE, cache))
                cache = locate(profile.patterns[ResolverPatterns.CACHE]);
            RomRecipe sync = profile.patterns.length > ResolverPatterns.BYTECODE_SYNC
                    ? profile.patterns[ResolverPatterns.BYTECODE_SYNC]
                    : null;
            if (sync != null && !recipeAt(ResolverPatterns.BYTECODE_SYNC, bytecodeSync))
                bytecodeSync = locate(sync);
            if (!CarrierCache.validate(profile, view, base, first, firstBytes, second, secondBytes,
                        cache, bytecodeSync))
                return false;
            code[requestOffset / 4] = exchangeAddress;
            exchange[0] = codeAddress;
            exchange[1] = code.length * 4;
            exchange[2] = cache;
            write(method + KvmLayout.METHOD_CODE, (carrier + NativeSearchCarrier.CACHE_ENTRY) | 1);
            NativeSearchCarrier.call();
            write(method + KvmLayout.METHOD_CODE, codeAddress + entryOffset);
            ready = true;
            return true;
        } finally {
            pointers[0] = previous;
            if (!ready)
                close();
        }
    }

    private boolean methods(int object) {
        int klass = read(object);
        if (!ram(klass, KvmLayout.CLASS_BYTES))
            return false;
        int table = read(klass + KvmLayout.CLASS_METHOD_TABLE);
        if (!ram(table, KvmLayout.METHOD_TABLE_HEADER))
            return false;
        int n = read(table);
        if (n < 1 || n > KvmLayout.METHOD_MAX_COUNT
                || !ram(table, KvmLayout.METHOD_TABLE_HEADER + n * KvmLayout.METHOD_BYTES))
            return false;
        method = carrier = 0;
        for (int i = 0; i < n; ++i) {
            int at = table + KvmLayout.METHOD_TABLE_HEADER + i * KvmLayout.METHOD_BYTES;
            if (read(at + KvmLayout.METHOD_OWNER) != klass)
                continue;
            int address = read(at + KvmLayout.METHOD_CODE);
            int flags = read(at + KvmLayout.METHOD_FLAGS);
            int args = read(at + KvmLayout.METHOD_SIGNATURE) >>> KvmLayout.METHOD_ARGUMENT_SHIFT;
            if (address == 0 && (flags & 65535) == KvmLayout.FLAGS_PRIVATE_STATIC_NATIVE_VOID
                    && args == 0) {
                if (method != 0)
                    return false;
                method = at;
            }
            if ((flags & 0x0508) == KvmLayout.FLAGS_STATIC && args == 1
                    && (read(at + KvmLayout.METHOD_CODE_LENGTH) & 65535)
                            == NativeSearchCarrier.BYTES
                    && ram(address, NativeSearchCarrier.BYTES) && body(address)) {
                if (carrier != 0)
                    return false;
                carrier = address;
            }
        }
        return method != 0 && carrier != 0;
    }

    private boolean body(int address) {
        int[] expected = NativeSearchCarrier.BODY;
        for (int i = 0; i < expected.length; ++i) {
            int actual = read(address + i * 4);
            if (i == expected.length - 1) {
                // KVM quickens the executed final ireturn; native cells never change.
                int opcode = actual >>> 24;
                if ((actual & 0xffffff) != (expected[i] & 0xffffff)
                        || (opcode != 0xac && opcode != 0xd5 && opcode != 0xd6))
                    return false;
            } else if (actual != expected[i])
                return false;
        }
        return true;
    }

    private boolean bounds() {
        first = profile.romStart;
        second = secondBytes = 0;
        int[] windows = profile.scanWindows;
        if (windows != null) {
            if (windows.length != 4 || windows[0] != first || windows[1] - first <= 0
                    || windows[1] - first > profile.romLimit - first || windows[2] - windows[1] <= 0
                    || windows[3] - windows[2] <= 0
                    || ((windows[0] | windows[1] | windows[2] | windows[3]) & 3) != 0)
                return false;
            firstBytes = windows[1] - first;
            second = windows[2];
            secondBytes = windows[3] - second;
            return true;
        }
        RomRecipe range = profile.patterns[ResolverPatterns.RANGE];
        int walker = 0;
        for (int offset = 0; offset <= profile.bootBytes - range.size; offset += 2) {
            int at = first + offset + range.anchorOffset;
            int word = read(at & ~3);
            if ((at & 2) != 0)
                word = (word >>> 16) | (read((at & ~3) + 4) << 16);
            if (word == range.anchor
                    && range.matches(
                            view, base, first + offset, first, first + profile.bootBytes)) {
                if (walker != 0)
                    return false;
                walker = first + offset;
            }
        }
        if (walker == 0)
            return false;
        int ldr = walker + profile.rangeTableLdrOffset;
        int instruction = (read(ldr & ~3) >>> ((ldr & 2) * 8)) & 65535;
        if ((instruction & 0xf800) != 0x4800)
            return false;
        int ranges = read(((ldr + 4) & ~3) + ((instruction & 255) << 2));
        int end = RomRanges.readEnd(view, base, first, profile.bootBytes, profile.romLimit - first,
                ranges, profile.romPageMask, profile.rangeEntryBytes, profile.rangeEndOffset,
                profile.rangeMinTableBytes, profile.rangeMaxEntries, profile.rangeRegionMask,
                profile.rangeRomRegion);
        firstBytes = end - first;
        return end != 0;
    }

    private boolean recipeAt(int index, int at) {
        RomRecipe recipe = profile.patterns[index];
        return at != 0 && recipe != null
                && (recipe.matches(view, base, at, first, first + firstBytes)
                        || secondBytes != 0
                                && recipe.matches(view, base, at, second, second + secondBytes));
    }

    private int locate(RomRecipe recipe) {
        if (recipe == null || recipe.alignment != 4 || (recipe.anchorOffset & 3) != 0)
            return 0;
        int found = 0;
        // A second adjacent word rejects common instruction anchors without
        // repeating full scans. The tiny carrier returns the next hit only.
        int half = recipe.anchorOffset / 2 + 2;
        int secondMask = half + 1 < recipe.masks.length
                ? recipe.masks[half] | (recipe.masks[half + 1] << 16)
                : 0;
        int secondWord = half + 1 < recipe.words.length
                ? recipe.words[half] | (recipe.words[half + 1] << 16)
                : 0;
        for (int bank = 0; bank < (secondBytes == 0 ? 1 : 2); ++bank) {
            int start = bank == 0 ? first : second;
            int end = start + (bank == 0 ? firstBytes : secondBytes);
            int position = start;
            while (end - position >= 8) {
                exchange[0] = position;
                exchange[1] = end - position - 4;
                exchange[2] = recipe.anchor;
                exchange[3] = -1;
                exchange[4] = exchange[5] = 0;
                exchange[6] = secondWord & secondMask;
                exchange[7] = secondMask;
                NativeSearchCarrier.call();
                if (exchange[5] == 0)
                    break;
                int hit = exchange[4];
                if (exchange[5] != 1 || hit - position < 0 || hit - position > end - position - 8)
                    return 0;
                int candidate = hit - recipe.anchorOffset;
                if (recipe.matches(view, base, candidate, start, end)) {
                    if (found != 0)
                        return 0;
                    found = candidate;
                }
                position = hit + 4;
            }
        }
        return found;
    }

    boolean scan(int start, int bytes, int from, int[] filters, int filterWords, int[] output) {
        if (!ready || filterWords <= 0 || filterWords > FILTER_WORDS_MAX || (filterWords & 3) != 0
                || filterWords > filters.length)
            return false;
        int capacity = output.length / 2;
        if (capacity > OUTPUT_PAIRS)
            capacity = OUTPUT_PAIRS;
        if (capacity < filterWords / 2)
            return false;
        for (int i = 0; i < filterWords; ++i)
            exchange[HEADER_WORDS + i] = filters[i];
        exchange[0] = 1;
        exchange[1] = start;
        exchange[2] = bytes;
        exchange[3] = from;
        exchange[4] = exchangeAddress + HEADER_WORDS * 4;
        exchange[5] = filterWords;
        exchange[6] = exchangeAddress + OUTPUT_WORD * 4;
        exchange[7] = capacity;
        exchange[8] = exchange[9] = 0;
        NativeSearchCarrier.call();
        count = exchange[8];
        cursor = exchange[3];
        if (exchange[9] != 1 || count < 0 || count > capacity || cursor < from || cursor > bytes)
            return false;
        for (int i = 0; i < count * 2; ++i)
            output[i] = exchange[OUTPUT_WORD + i];
        return true;
    }

    /** Restore all owned metadata while the forged memory view still exists. */
    void close() {
        ready = false;
        if (patched) {
            write(method + KvmLayout.METHOD_CODE, 0);
            write(carrier + NativeSearchCarrier.SCAN_LITERAL, savedScanLiteral);
            write(carrier + NativeSearchCarrier.CACHE_LITERAL, savedCacheLiteral);
            patched = false;
        }
        view = null;
    }

    private boolean ram(int address, int bytes) {
        return (address & 3) == 0 && bytes >= 0 && address - profile.ramStart >= 0
                && address - profile.ramStart <= profile.ramLimit - profile.ramStart - bytes;
    }
    private int read(int at) {
        return view[(at - base) >>> 2];
    }
    private void write(int at, int value) {
        view[(at - base) >>> 2] = value;
    }
}
