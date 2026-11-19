/* SPDX-License-Identifier: MIT */
/** Stock LCD transport relationships, expressed as calls and peripheral accesses. */
final class VideoLcdBindings {
    private static final FirmwareFunction ROOT = new FirmwareFunction();
    private static final FirmwareFunction DRIVER = new FirmwareFunction();
    private static final FirmwareFunction LEAF = new FirmwareFunction();
    private static final int CONTROL = 0xffd22208, DATA = 0xffd22210;
    private static final int GPIO = 0xffd31c00, IRQ_SET = 0xffc00088, IRQ_CLEAR = 0xffc0008c;

    private VideoLcdBindings() {}
    static void prepare() {}

    private static int constant(long value) {
        return FirmwareFunction.kind(value) == FirmwareFunction.CONSTANT
                ? FirmwareFunction.offset(value)
                : 0;
    }
    private static boolean argument(FirmwareFunction f, int call, int register, int value) {
        return FirmwareFunction.isConstant(f.argument(call, register), value);
    }
    private static boolean calls(FirmwareFunction f, int target) {
        for (int i = 0; i < f.callCount; i++)
            if (f.callTarget(i) == target)
                return true;
        return false;
    }
    private static boolean clockPair(FirmwareFunction f, int clock, int reset, int enabled) {
        int state = 0, pairs = 0, mode = -1;
        for (int i = 0; i < f.callCount; i++) {
            int target = f.callTarget(i);
            if (target != clock && target != reset)
                continue;
            if (target != (state == 0 ? clock : reset) || !argument(f, i, 0, 25)
                    || !argument(f, i, 2, 0))
                return false;
            if (state == 0) {
                if (argument(f, i, 1, enabled))
                    mode = enabled;
                else if (pairs != 0 && argument(f, i, 1, 0))
                    mode = 0; // Submit's error paths also release the peripheral.
                else
                    return false;
                state = 1;
            } else {
                if (!argument(f, i, 1, mode))
                    return false;
                state = 0;
                pairs++;
            }
        }
        return state == 0 && pairs != 0;
    }
    private static int access(FirmwareFunction f, int kind, int width, int address) {
        int result = 0;
        for (int i = 0; i < f.count; i++) {
            if (!f.instruction(i) || f.code.kind != kind || f.code.width != width)
                continue;
            if (FirmwareFunction.isConstant(f.memoryAddress(i), address))
                result++;
        }
        return result;
    }
    private static boolean writes(FirmwareFunction f, int width, int address, long value) {
        for (int i = 0; i < f.count; i++) {
            if (!f.instruction(i) || f.code.kind != FirmwareCode.STORE || f.code.width != width)
                continue;
            if (FirmwareFunction.isConstant(f.memoryAddress(i), address)
                    && f.storedValue(i) == value)
                return true;
        }
        return false;
    }
    private static boolean writesConstant(FirmwareFunction f, int width, int address, int value) {
        return writes(f, width, address, FirmwareFunction.value(FirmwareFunction.CONSTANT, value));
    }
    private static int ramLiteral(FirmwareResolver r, FirmwareFunction f, int bytes) {
        int result = 0;
        for (int i = 0; i < f.count; i++) {
            if (!f.instruction(i) || f.code.kind != FirmwareCode.LITERAL
                    || !r.ram(f.code.value, bytes))
                continue;
            int value = f.code.value;
            if (result != 0 && result != value)
                return 0;
            result = value;
        }
        return result;
    }
    private static int functionTable(FirmwareResolver r, FirmwareFunction f, int field) {
        int result = 0;
        for (int i = 0; i < f.count; i++) {
            if (!f.instruction(i) || f.code.kind != FirmwareCode.LITERAL)
                continue;
            int table = f.code.value;
            if ((table & 3) != 0 || !r.rom(table, field + 4))
                continue;
            int entry = r.word(table + field);
            if ((entry & 1) == 0 || !r.rom(entry & ~1, 4))
                continue;
            if (result != 0 && result != table)
                return 0;
            result = table;
        }
        return result;
    }
    private static int pinMode(FirmwareFunction f, int mode) {
        int target = 0, pins = 0;
        for (int i = 0; i < f.callCount; i++) {
            int pin = constant(f.argument(i, 0));
            if (pin < 16 || pin > 23 || !argument(f, i, 1, mode))
                continue;
            int candidate = f.callTarget(i);
            if (candidate == 0 || (target != 0 && target != candidate))
                return 0;
            target = candidate;
            pins |= 1 << (pin - 16);
        }
        return pins == 255 ? target : 0;
    }
    private static int direct(FirmwareFunction f, int register, int value) {
        int target = 0;
        for (int i = 0; i < f.callCount; i++) {
            if (!argument(f, i, register, value))
                continue;
            int candidate = f.callTarget(i);
            if (candidate == 0 || (target != 0 && target != candidate))
                return 0;
            target = candidate;
        }
        return target;
    }
    private static boolean window(FirmwareResolver r, int entry, int[] api) {
        if (!LEAF.read(r, entry, 256))
            return false;
        int command = direct(LEAF, 0, 0x2b), write = direct(LEAF, 1, 4);
        if (command == 0 || write == 0 || command != direct(LEAF, 0, 0x2a)
                || command != direct(LEAF, 0, 0x2c))
            return false;
        // Four incoming bounds are packed as bytes on the stack before the
        // paired 4-byte writes. This preserves the public row/column ABI.
        int fields = 0;
        for (int i = 0; i < LEAF.count; i++) {
            if (!LEAF.instruction(i) || LEAF.code.kind != FirmwareCode.STORE
                    || LEAF.code.width != 1)
                continue;
            long at = LEAF.memoryAddress(i), value = LEAF.storedValue(i);
            if (FirmwareFunction.kind(at) != FirmwareFunction.STACK)
                continue;
            for (int argument = 0; argument < 4; argument++)
                if (FirmwareFunction.isArgument(value, argument))
                    fields |= 1 << argument;
        }
        if (fields != 15)
            return false;
        api[FirmwareApi.VIDEO_LCD_WINDOW] = entry;
        api[FirmwareApi.VIDEO_LCD_COMMAND] = command;
        api[FirmwareApi.VIDEO_LCD_WRITE_BYTES] = write;
        return true;
    }

    private static int output(FirmwareResolver r, int start, int bytes, int width) {
        int result = 0;
        for (int offset = 0; offset < bytes; offset += 2) {
            int entry = (start + offset) | 1;
            // A local bus reader starts by establishing its MMIO base. Internal
            // basic blocks without the incoming output-pointer ABI are rejected.
            if ((r.half(entry & ~1) & 0xf800) != 0x4800 || !LEAF.read(r, entry, 192)
                    || LEAF.callCount != 0 || LEAF.returns != 1 || LEAF.store(0, 0, width) < 0
                    || access(LEAF, FirmwareCode.LOAD, 4, DATA) < 2)
                continue;
            if (result != 0)
                return 0;
            result = entry;
        }
        return result;
    }

    static boolean bind(FirmwareResolver r) {
        int[] api = r.api;
        int update = r.export("hw_lcd_color_update");
        if (!ROOT.read(r, update, 128))
            return false;
        int gate = direct(ROOT, 0, 1), hooks = ramLiteral(r, ROOT, 16);
        int table = functionTable(r, ROOT, 0);
        if (gate == 0 || hooks == 0 || table == 0
                || access(ROOT, FirmwareCode.LOAD, 4, hooks + 12) != 1
                || access(ROOT, FirmwareCode.LOAD, 1, hooks) != 1)
            return false;
        api[FirmwareApi.VIDEO_LCD_GATE] = gate;
        api[FirmwareApi.VIDEO_DISPLAY_HOOKS] = hooks;
        if (!ROOT.read(r, r.word(table), 128))
            return false;
        int pending = ramLiteral(r, ROOT, 12), setter = direct(ROOT, 0, 0);
        int driverTable = functionTable(r, ROOT, 48), publicComplete = 0;
        for (int i = 0; i < ROOT.callCount; i++)
            if (ROOT.callTarget(i) == 0 && FirmwareFunction.isArgument(ROOT.argument(i, 1), 1))
                publicComplete = constant(ROOT.argument(i, 0));
        if (pending == 0 || setter == 0 || driverTable == 0 || publicComplete == 0
                || access(ROOT, FirmwareCode.STORE, 4, pending + 4) != 1
                || !LEAF.read(r, setter, 128)
                || !writes(LEAF, 4, pending + 8, FirmwareFunction.value(FirmwareFunction.ARG1, 0))
                || !calls(LEAF, gate) || !ROOT.read(r, publicComplete, 32))
            return false;
        boolean tail = false;
        for (int i = 0; i < ROOT.count; i++) {
            if (!ROOT.instruction(i) || ROOT.code.kind != FirmwareCode.BRANCH
                    || ROOT.code.target != setter)
                continue;
            tail |= FirmwareFunction.isConstant(ROOT.before(i, 0), 2)
                    && FirmwareFunction.isConstant(ROOT.before(i, 1), 0);
        }
        if (!tail)
            return false;
        api[FirmwareApi.VIDEO_LCD_PENDING] = pending;
        api[FirmwareApi.VIDEO_LCD_SET_COMPLETION] = setter;
        api[FirmwareApi.VIDEO_LCD_PUBLIC_COMPLETE] = publicComplete;
        int submit = r.word(driverTable + 48);
        if (!DRIVER.read(r, submit, 2048) || access(DRIVER, FirmwareCode.STORE, 4, CONTROL) == 0
                || !writesConstant(DRIVER, 4, GPIO + 40, 65535)
                || !writesConstant(DRIVER, 4, GPIO + 36, 0x5555))
            return false;
        int gpio = pinMode(DRIVER, 2), dma = 0, dmaComplete = 0, watchdog = 0, timeout = 0;
        int clock = 0, reset = 0, lock = 0, unlock = 0;
        for (int i = 0; i < DRIVER.callCount; i++) {
            int target = DRIVER.callTarget(i);
            if (target == 0)
                continue;
            if (argument(DRIVER, i, 0, 25) && argument(DRIVER, i, 1, 1)
                    && argument(DRIVER, i, 2, 0)) {
                if (clock == 0)
                    clock = target;
                else if (reset == 0 && target != clock)
                    reset = target;
                else
                    return false;
            }
            if (argument(DRIVER, i, 1, 18)) {
                int callback = constant(DRIVER.argument(i, 3));
                if (dma != 0 && (dma != target || dmaComplete != callback))
                    return false;
                dma = target;
                dmaComplete = callback;
            }
            if (argument(DRIVER, i, 1, 0) && argument(DRIVER, i, 2, 80000)) {
                int callback = constant(DRIVER.argument(i, 0));
                if (watchdog != 0 && (watchdog != target || timeout != callback))
                    return false;
                watchdog = target;
                timeout = callback;
            }
            if (LEAF.read(r, target, 64) && LEAF.callCount == 0 && LEAF.returns == 1) {
                if (writesConstant(LEAF, 4, IRQ_SET, 1))
                    lock = target;
                if (writesConstant(LEAF, 4, IRQ_CLEAR, 1))
                    unlock = target;
            }
        }
        if (gpio == 0 || dma == 0 || dmaComplete == 0 || watchdog == 0 || timeout == 0 || clock == 0
                || reset == 0 || lock == 0 || unlock == 0 || !clockPair(DRIVER, clock, reset, 1)
                || !ROOT.read(r, timeout, 128))
            return false;
        int state = ramLiteral(r, ROOT, 0x49);
        if (state == 0 || !writesConstant(ROOT, 1, state + 1, 3) || !ROOT.read(r, dmaComplete, 512)
                || pinMode(ROOT, 32) != gpio || !clockPair(ROOT, clock, reset, 0)
                || !calls(ROOT, lock) || !calls(ROOT, unlock)
                || !writesConstant(ROOT, 1, state + 1, 0) || !writesConstant(ROOT, 1, state + 2, 0)
                || !LEAF.read(r, gate, 256) || !calls(LEAF, lock) || !calls(LEAF, unlock)
                || access(LEAF, FirmwareCode.LOAD, 4, hooks + 8) == 0)
            return false;
        int window = 0, arm = 0;
        for (int i = 0; i < DRIVER.callCount; i++) {
            int target = DRIVER.callTarget(i);
            if (target == 0)
                continue;
            if (argument(DRIVER, i, 2, 0) && argument(DRIVER, i, 3, 239)
                    && window(r, target, api)) {
                if (window != 0 && window != target)
                    return false;
                window = target;
            }
            if (argument(DRIVER, i, 1, 0) && argument(DRIVER, i, 2, 0) && LEAF.read(r, target, 512)
                    && LEAF.store(2, 0, 4) < 0) {
                for (int j = 0; j < LEAF.count; j++) {
                    if (!LEAF.instruction(j) || LEAF.code.kind != FirmwareCode.LOAD
                            || LEAF.code.width != 4)
                        continue;
                    if (FirmwareFunction.isArgument(LEAF.memoryAddress(j), 2)
                            && access(LEAF, FirmwareCode.STORE, 4, CONTROL) != 0) {
                        if (arm != 0 && arm != target)
                            return false;
                        arm = target;
                    }
                }
            }
        }
        if (window == 0 || arm == 0)
            return false;
        int command = api[FirmwareApi.VIDEO_LCD_COMMAND];
        if (!calls(DRIVER, command) || !calls(DRIVER, api[FirmwareApi.VIDEO_LCD_WRITE_BYTES])
                || !LEAF.read(r, command, 128)
                || !writes(LEAF, 4, DATA, FirmwareFunction.value(FirmwareFunction.ARG0, 0)))
            return false;
        int abort = 0;
        for (int at = command & ~1; at < (command & ~1) + 256; at += 2) {
            if ((r.half(at) & 0xf800) != 0x4800 || !LEAF.read(r, at | 1, 32) || LEAF.callCount != 0
                    || LEAF.returns != 1 || !writesConstant(LEAF, 4, CONTROL, 2))
                continue;
            if (abort != 0)
                return false;
            abort = at | 1;
        }
        api[FirmwareApi.VIDEO_LCD_ABORT] = abort;
        api[FirmwareApi.VIDEO_LCD_READ_BYTE] = output(r, command & ~1, 256, 1);
        api[FirmwareApi.VIDEO_LCD_READ_WORD] = output(r, arm & ~1, 512, 4);
        api[FirmwareApi.VIDEO_LCD_ARM] = arm;
        api[FirmwareApi.VIDEO_LCD_CONTROL] = CONTROL;
        api[FirmwareApi.VIDEO_GPIO] = GPIO;
        api[FirmwareApi.VIDEO_LCD_STATE] = state;
        api[FirmwareApi.VIDEO_GPIO_PIN_MODE] = gpio;
        api[FirmwareApi.VIDEO_IRQ_LOCK] = lock;
        api[FirmwareApi.VIDEO_IRQ_UNLOCK] = unlock;
        api[FirmwareApi.VIDEO_CLOCK_ENABLE] = clock;
        api[FirmwareApi.VIDEO_CLOCK_RESET] = reset;
        api[FirmwareApi.VIDEO_DMA_START] = dma;
        api[FirmwareApi.VIDEO_WATCHDOG_START] = watchdog;
        api[FirmwareApi.VIDEO_LCD_DMA_COMPLETE] = dmaComplete;
        api[FirmwareApi.VIDEO_LCD_TIMEOUT] = timeout;
        return abort != 0 && api[FirmwareApi.VIDEO_LCD_READ_BYTE] != 0
                && api[FirmwareApi.VIDEO_LCD_READ_WORD] != 0;
    }
}
