/* SPDX-License-Identifier: MIT */
/** Owns a temporary native loader in VM-allocated executable method storage. */
final class RapuLoaderMemory {
    private final NativeLoaderStorage owner = new NativeLoaderStorage();
    private final int[] saved = new int[NativeProtocol.LOADER_MAX_BYTES / 4];
    private static boolean prepared;
    private boolean changed;
    private int[] view;
    private int base, savedWords;
    int entry, release;

    boolean prepare() {
        // Restored bytecode must never execute as Java after its cache lines
        // held native code. The immutable release carrier remains Java-safe.
        if (!prepared) {
            if (NativeLoaderStorage.storage(-1, 0) != 1)
                return false;
            prepared = true;
        }
        return NativeLoaderStorage.carrier(0) == 1;
    }

    boolean find(int[] memory, int origin, Object[] pointers, int pointerWord,
            FirmwareResolver resolver) {
        view = memory;
        base = origin;
        entry = release = 0;
        Object previous = pointers[0];
        int object;
        try {
            pointers[0] = owner;
            object = memory[pointerWord];
        } finally {
            pointers[0] = previous;
        }
        if (!resolver.ram(object, 4))
            return false;
        int klass = read(object);
        if (!resolver.ram(klass, KvmLayout.CLASS_BYTES))
            return false;
        int table = read(klass + KvmLayout.CLASS_METHOD_TABLE);
        if (!resolver.ram(table, 4))
            return false;
        int count = read(table);
        if (count < 1 || count > KvmLayout.METHOD_MAX_COUNT
                || !resolver.ram(table, 4 + KvmLayout.METHOD_BYTES * count))
            return false;
        for (int i = 0; i < count; i++) {
            int method = table + 4 + KvmLayout.METHOD_BYTES * i;
            if (read(method + KvmLayout.METHOD_OWNER) != klass
                    || (read(method + KvmLayout.METHOD_FLAGS) & 0x0508) != KvmLayout.FLAGS_STATIC)
                continue;
            int code = read(method + KvmLayout.METHOD_CODE);
            int bytes = read(method + KvmLayout.METHOD_CODE_LENGTH) & 65535;
            int args = read(method + KvmLayout.METHOD_SIGNATURE) >>> KvmLayout.METHOD_ARGUMENT_SHIFT;
            if (args == 2 && bytes == NativeLoaderStorage.STORAGE_BYTES
                    && body(code, NativeLoaderStorage.STORAGE_BODY, bytes)) {
                if (entry != 0)
                    return false;
                entry = code + 12;
            }
            if (args == 1 && bytes == NativeLoaderStorage.RELEASE_BYTES
                    && body(code, NativeLoaderStorage.RELEASE_BODY, bytes)) {
                if (release != 0)
                    return false;
                release = (code + NativeLoaderStorage.RELEASE_ENTRY) | 1;
            }
        }
        return entry != 0 && release != 0;
    }

    static boolean methodRange(int[] memory, int origin, int address, int bytes) {
        int index = (address - origin) >>> 2;
        return address != 0 && (address & 3) == 0 && bytes >= 0 && index <= memory.length
                && (bytes + 3) / 4 <= memory.length - index;
    }

    private boolean body(int address, int[] expected, int bytes) {
        if (!methodRange(view, base, address, bytes))
            return false;
        for (int i = 0; i < bytes; i++) {
            int want = (expected[i / 4] >>> ((i & 3) * 8)) & 255;
            int actual = (read(address + (i & ~3)) >>> ((i & 3) * 8)) & 255;
            if (actual != want && !(i == bytes - 1 && want == 0xac
                        && (actual == 0xd5 || actual == 0xd6)))
                return false;
        }
        return true;
    }

    boolean install(int[] code, int bytes) {
        if (entry == 0 || bytes <= 0 || (bytes & 3) != 0 || bytes / 4 > saved.length)
            return false;
        savedWords = bytes / 4;
        for (int i = 0; i < savedWords; i++)
            saved[i] = read(entry + i * 4);
        changed = true;
        for (int i = 0; i < savedWords; i++)
            view[(entry + i * 4 - base) >>> 2] = code[i];
        for (int i = 0; i < savedWords; i++)
            if (read(entry + i * 4) != code[i])
                return false;
        return true;
    }

    void restore() {
        if (changed) {
            for (int i = 0; i < savedWords; i++)
                view[(entry + i * 4 - base) >>> 2] = saved[i];
            changed = false;
        }
        view = null;
    }

    private int read(int address) { return view[(address - base) >>> 2]; }
}
