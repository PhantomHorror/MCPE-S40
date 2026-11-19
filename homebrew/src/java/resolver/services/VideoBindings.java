/* SPDX-License-Identifier: MIT */
/**
 * Optional RGB565 transport discovered from the stock LCD and Java task paths.
 * Recipes describe instruction layouts, never firmware addresses or versions.
 * Every search is bounded to a named export or already-resolved caller cluster.
 */
final class VideoBindings {
    private static final FirmwareFunction FUNCTION = new FirmwareFunction();
    private static final int[] CALLERS = new int[64];
    private VideoBindings() {}
    static void prepare() {
        ComMgrBindings.prepare();
        VideoLcdBindings.prepare();
    }

    private static final RomRecipe TIMER_START = VideoPatterns.TIMER_START();

    private static final RomRecipe TIMER_STOP = VideoPatterns.TIMER_STOP();

    // Timer records have stride 28; the state byte is at record+18 after a 20-byte table prefix.
    private static final RomRecipe TIMER_TABLE = VideoPatterns.TIMER_TABLE();

    private static final RomRecipe TIMER_STOP_STATE = VideoPatterns.TIMER_STOP_STATE();

    // Internal queues use a ROM descriptor pointing to a RAM circular-list tail; zero means empty.
    private static final RomRecipe CM_DISPATCH = VideoPatterns.CM_DISPATCH();

    private static final RomRecipe CM_POP = VideoPatterns.CM_POP();

    private static final RomRecipe CM_QUEUE = VideoPatterns.CM_QUEUE();

    // The ComMgr dirty flag is bit0 of queue byte60.
    private static final RomRecipe CM_SUBSCRIPTIONS = VideoPatterns.CM_SUBSCRIPTIONS();

    // The Java foreground object stores state 3 at byte 20.
    private static final RomRecipe FOREGROUND = VideoPatterns.FOREGROUND();

    // Keyboard messages E104..E106 are decoded into the existing Java event queue.
    private static final RomRecipe KEYBOARD = VideoPatterns.KEYBOARD();

    private static final RomRecipe JAVA_SERVER = VideoPatterns.JAVA_SERVER();

    private static final RomRecipe RESOURCE_TABLE = VideoPatterns.RESOURCE_TABLE();

    // OS resources use an eight-byte record and UINT32_MAX empty waiter-head sentinel.
    private static final RomRecipe RESOURCE_HEAD = VideoPatterns.RESOURCE_HEAD();

    /** The periodic LCD task receives messages and rearms its own one-second timer. */
    private static int periodicTimer(FirmwareResolver r, int update) {
        int count = FirmwareCode.findCallers(
                r, r.api[FirmwareApi.FW_OS_MSG_RECEIVE], update, 0x6000, CALLERS);
        if (count < 0)
            return 0;
        int timer = 0, start = 0;
        for (int n = 0; n < count; n++) {
            int receive = CALLERS[n] & ~1;
            for (int distance = 2; distance <= 64; distance += 2) {
                int entry = receive - distance;
                if (!r.rom(entry, 2) || (r.half(entry) & 0xfe00) != 0xb400
                        || !FUNCTION.read(r, entry | 1, 256) || FUNCTION.loops == 0
                        || FUNCTION.returns != 0 || FUNCTION.tails != 0)
                    continue;
                boolean deallocates = false, receives = false;
                int candidate = 0, target = 0;
                for (int i = 0; i < FUNCTION.callCount; i++) {
                    int callee = FUNCTION.callTarget(i);
                    receives |= (FUNCTION.callSite(i) & ~1) == receive;
                    deallocates |= callee == r.api[FirmwareApi.FW_OS_BLOCK_DEALLOC];
                    if (!FirmwareFunction.isConstant(FUNCTION.argument(i, 1), 1000))
                        continue;
                    long value = FUNCTION.argument(i, 0);
                    int number = FirmwareFunction.offset(value);
                    if (FirmwareFunction.kind(value) != FirmwareFunction.CONSTANT || number <= 0
                            || number >= 1024 || !r.matches(callee & ~1, TIMER_START))
                        continue;
                    if (candidate != 0 && (candidate != number || target != callee))
                        return 0;
                    candidate = number;
                    target = callee;
                }
                if (!receives || !deallocates || candidate == 0)
                    continue;
                if (timer != 0)
                    return 0;
                timer = candidate;
                start = target;
            }
        }
        r.api[FirmwareApi.VIDEO_TIMER_START] = start;
        return timer;
    }

    /** Resource selection must come from the caller's scratchpad index. */
    private static int scratchpad(FirmwareResolver r, int entry, int resourceCall) {
        if (!FUNCTION.read(r, entry, 128) || !FUNCTION.balancedReturns())
            return 0;
        int table = 0;
        for (int i = 0; i < FUNCTION.callCount; i++) {
            if (FUNCTION.callTarget(i) != resourceCall)
                continue;
            long argument = FUNCTION.argument(i, 0);
            int load = FirmwareFunction.kind(argument) - FirmwareFunction.LOADED;
            if (load < 0 || load >= FUNCTION.count || FirmwareFunction.offset(argument) != 0
                    || !FUNCTION.instruction(load) || FUNCTION.code.kind != FirmwareCode.LOAD
                    || FUNCTION.code.width != 1)
                return 0;
            long address = FUNCTION.memoryAddress(load);
            int candidate = FirmwareFunction.offset(address);
            if (FirmwareFunction.kind(address) != FirmwareFunction.ARG0 || !r.ramBytes(candidate, 2)
                    || table != 0 && table != candidate)
                return 0;
            table = candidate;
        }
        return table;
    }

    /** Find the task setup reaching the validated receive loop, without a prologue delta. */
    private static boolean javaTask(FirmwareResolver r, int contexts) {
        int receive = r.found[ResolverPatterns.TASK_LOOP], descriptor = 0, taskId = -1;
        int initializer = r.export("CM_ComMgr_Init");
        for (int distance = 2; distance <= 128; distance += 2) {
            int entry = receive - distance;
            if (!r.rom(entry, 2) || (r.half(entry) & 0xfe00) != 0xb400
                    || !FUNCTION.read(r, entry | 1, 2048))
                continue;
            boolean reaches = false;
            for (int i = 0; i < FUNCTION.callCount; i++)
                if ((FUNCTION.callSite(i) & ~1) == receive)
                    reaches = true;
            if (!reaches)
                continue;
            int candidate = 0, id = -1;
            for (int i = 0; i < FUNCTION.callCount; i++) {
                if ((FUNCTION.callSite(i) & ~1) >= receive)
                    continue;
                long value = FUNCTION.argument(i, 0);
                if (FirmwareFunction.kind(value) != FirmwareFunction.CONSTANT)
                    continue;
                int number = FirmwareFunction.offset(value);
                if (FUNCTION.callTarget(i) == initializer && r.rom(number, 24))
                    candidate = number;
                if (candidate == 0 && number >= 0 && number < 64) {
                    // The task-index lookup result is retained in the task's
                    // global context slot before ComMgr initialization.
                    long result = FirmwareFunction.value(
                            FirmwareFunction.RESULT + FUNCTION.callIndex(i), 0);
                    for (int n = 0; n < FUNCTION.count; n++) {
                        if (!FUNCTION.instruction(n) || FUNCTION.code.kind != FirmwareCode.STORE
                                || FUNCTION.code.width != 4 || FUNCTION.storedValue(n) != result)
                            continue;
                        long address = FUNCTION.memoryAddress(n);
                        if (FirmwareFunction.kind(address) == FirmwareFunction.CONSTANT
                                && r.ram(FirmwareFunction.offset(address), 4)) {
                            if (id >= 0 && id != number)
                                return false;
                            id = number;
                        }
                    }
                }
            }
            if (candidate == 0 || id < 0)
                continue;
            if (descriptor != 0)
                return false;
            descriptor = candidate;
            taskId = id;
        }
        if (descriptor == 0)
            return false;
        r.api[FirmwareApi.VIDEO_JAVA_TASK_ID] = taskId;
        r.api[FirmwareApi.VIDEO_JAVA_TASK_SLOT] = contexts + 4 * taskId;
        r.api[FirmwareApi.VIDEO_JAVA_TASK_DESCRIPTOR] = descriptor;
        r.api[FirmwareApi.VIDEO_JAVA_QUEUE] = r.word(descriptor);
        return true;
    }

    static boolean bind(FirmwareResolver r) {
        if (!"RM-443".equals(r.familyId()))
            return false;
        int[] api = r.api;
        if (!VideoLcdBindings.bind(r))
            return false;
        int update = r.export("hw_lcd_color_update") & ~1;

        // The periodic LCD task reasserts the normal pixel format. Derive its
        // timer ID and state byte rather than assuming IDs survive a new build.
        int timer = periodicTimer(r, update);
        if (timer == 0)
            return false;
        int stop = r.findUnique(TIMER_STOP, api[FirmwareApi.VIDEO_TIMER_START] & ~1, 0x600);
        if (stop == 0 || !r.matches(stop + 0x7c, TIMER_TABLE)
                || !r.matches(stop + 0x108, TIMER_STOP_STATE)
                || timer >= (r.half(stop + 0x22) & 255) + (r.half(stop + 0x26) & 255))
            return false;
        api[FirmwareApi.VIDEO_TIMER_STOP] = stop | 1;
        api[FirmwareApi.VIDEO_PERIODIC_TIMER_ID] = timer;
        api[FirmwareApi.VIDEO_PERIODIC_TIMER_STATE] = r.literal(stop + 0x7e) + 20 + 28 * timer + 18;

        int take = r.export("gdi_display_scratchpad_lock_enable") & ~1;
        int give = r.export("gdi_display_scratchpad_lock_disable") & ~1;
        int release = r.export("os_resource_release") & ~1;
        int resources = scratchpad(r, take | 1, r.export("os_resource_reserve"));
        if (resources == 0 || resources != scratchpad(r, give | 1, release | 1)
                || !r.matches(release + 0x68, RESOURCE_TABLE)
                || !r.matches(release + 0x108, RESOURCE_HEAD)
                || (r.half(release + 0x28) & 0xff00) != 0x2d00)
            return false;
        api[FirmwareApi.VIDEO_SCRATCHPAD_TAKE] = take | 1;
        api[FirmwareApi.VIDEO_SCRATCHPAD_GIVE] = give | 1;
        api[FirmwareApi.VIDEO_SCRATCHPAD_RESOURCES] = resources;
        api[FirmwareApi.VIDEO_OS_RESOURCES] = r.literal(release + 0x68);
        api[FirmwareApi.VIDEO_RESOURCE_COUNT] = r.half(release + 0x28) & 255;

        int contexts = ComMgrBindings.taskContexts(r);
        int process = api[FirmwareApi.FW_CM_COMMGR_PROCESSINTERNALQUEUE] & ~1;
        int scan = api[FirmwareApi.FW_CM_COMMGR_SCANISISUBSCRIPTIONS] & ~1;
        if (!r.matches(process, CM_QUEUE) || !r.matches(scan + 0x34, CM_SUBSCRIPTIONS))
            return false;
        int dispatch = r.thumbCall(process + 0x34) & ~1;
        if (!r.matches(dispatch, CM_DISPATCH)
                || !r.matches(r.thumbCall(dispatch + 10) & ~1, CM_POP))
            return false;
        if (contexts == 0 || !javaTask(r, contexts))
            return false;
        int appId = api[FirmwareApi.FW_APP_ID] & ~1;
        int foreground = r.findUnique(FOREGROUND, appId - 0x40000, 0x40000);
        int keyboard = r.findUnique(KEYBOARD, appId - 0x10000, 0x20000);
        if (foreground == 0 || keyboard == 0 || r.literal(keyboard + 2) != 0xffff1efc)
            return false;
        int server = r.findUnique(JAVA_SERVER, keyboard - 0x4000, 0x4000);
        if (server == 0 || r.thumbCall(server + 6) != r.export("CM_ISIMes_New_Zero"))
            return false;
        api[FirmwareApi.VIDEO_FOREGROUND_SLOT] = r.literal(foreground) + 4;
        api[FirmwareApi.VIDEO_KEYBOARD_DECODE] = keyboard | 1;
        api[FirmwareApi.VIDEO_JAVA_SERVER] = r.literal(server + 2);
        api[FirmwareApi.VIDEO_ISI_DELETE] = r.export("CM_ISIMes_Delete");
        api[FirmwareApi.VIDEO_CM_SEND_SERVER] = r.export("CM_ComMgr_SendToServer");
        if (!r.ram(api[FirmwareApi.VIDEO_LCD_STATE], 0x49)
                || !r.ram(api[FirmwareApi.VIDEO_LCD_PENDING], 8)
                || !r.ram(api[FirmwareApi.VIDEO_DISPLAY_HOOKS], 16)
                || !r.ram(api[FirmwareApi.VIDEO_FOREGROUND_SLOT], 4)
                || !r.ram(api[FirmwareApi.VIDEO_JAVA_SERVER], 12)
                || !r.ram(api[FirmwareApi.VIDEO_JAVA_TASK_SLOT], 4)
                || !r.ram(api[FirmwareApi.VIDEO_JAVA_QUEUE], 61)
                || !r.ramBytes(api[FirmwareApi.VIDEO_SCRATCHPAD_RESOURCES], 2)
                || !r.ram(api[FirmwareApi.VIDEO_OS_RESOURCES],
                        8 * api[FirmwareApi.VIDEO_RESOURCE_COUNT])
                || !r.ramBytes(api[FirmwareApi.VIDEO_PERIODIC_TIMER_STATE], 1))
            return false;
        api[FirmwareApi.VIDEO_RAM_START] = r.ramStart;
        api[FirmwareApi.VIDEO_RAM_END] = r.ramLimit;
        for (int i = FirmwareApi.VIDEO_FIRST + 1; i < FirmwareApi.VIDEO_LIMIT; i++)
            if (api[i] == 0)
                return false;
        api[FirmwareApi.VIDEO_ABI] = FirmwareApi.VIDEO_ABI_RM443;
        return r.error == 0;
    }
}
