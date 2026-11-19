/* SPDX-License-Identifier: MIT */
/** ComMgr routing derived from exported callers and the object/task ABI. */
final class ComMgrBindings {
    private static final FirmwareFunction CALLER = new FirmwareFunction();
    private static final FirmwareFunction TARGET = new FirmwareFunction();
    private static final FirmwareCode CODE = new FirmwareCode();

    private ComMgrBindings() {}
    static void prepare() {}

    /** Both queue services index the same task table using os_task_own_id_read. */
    static int taskContexts(FirmwareResolver r) {
        int queue = contexts(r, r.api[FirmwareApi.FW_CM_COMMGR_PROCESSINTERNALQUEUE]);
        int subscriptions = contexts(r, r.api[FirmwareApi.FW_CM_COMMGR_SCANISISUBSCRIPTIONS]);
        return queue != 0 && queue == subscriptions ? queue : 0;
    }

    private static int contexts(FirmwareResolver r, int entry) {
        if (!CALLER.read(r, entry, 2048))
            return 0;
        int result = 0;
        for (int i = 0; i < CALLER.callCount; i++) {
            if (CALLER.callTarget(i) != r.api[FirmwareApi.FW_OS_TASK_OWN_ID_READ])
                continue;
            int next = (CALLER.callSite(i) & ~1) + 4;
            // The result indexes 32-bit context pointers. Decode operands so
            // register allocation and literal-pool placement are immaterial.
            if (!CODE.decode(r, next | 1) || CODE.kind != FirmwareCode.LITERAL)
                continue;
            int table = CODE.value, tableRegister = CODE.rd;
            next = CODE.fallthrough;
            if (!CODE.decode(r, next) || CODE.kind != FirmwareCode.SHIFT || CODE.rm != 0
                    || CODE.shiftType != 0 || CODE.shift != 2)
                continue;
            int index = CODE.rd;
            next = CODE.fallthrough;
            if (!CODE.decode(r, next) || CODE.kind != FirmwareCode.LOAD || CODE.width != 4
                    || CODE.rn != tableRegister || CODE.rm != index || !r.ram(table, 64 * 4))
                continue;
            if (result != 0 && result != table)
                return 0;
            result = table;
        }
        return result;
    }

    /** The exported object sender calls the device/task decoder directly. */
    static int objectTask(FirmwareResolver r) {
        int send = r.export("CM_ComMgr_SendToObject");
        if (send == 0 || !CALLER.read(r, send, 2048))
            return 0;
        int result = 0;
        for (int i = 0; i < CALLER.callCount; i++) {
            int entry = CALLER.callTarget(i);
            if (entry == 0 || device(r, entry) == 0)
                continue;
            if (result != 0 && result != entry)
                return 0;
            result = entry;
        }
        return result;
    }

    static int deviceAddress(FirmwareResolver r, int objectTask) {
        return device(r, objectTask);
    }

    private static int device(FirmwareResolver r, int entry) {
        if (!TARGET.read(r, entry, 256))
            return 0;
        boolean ownTask = false, taskBits = false, deviceBits = false;
        int result = 0;
        for (int i = 0; i < TARGET.callCount; i++)
            if (TARGET.callTarget(i) == r.api[FirmwareApi.FW_OS_TASK_OWN_ID_READ])
                ownTask = true;
        for (int i = 0; i < TARGET.count; i++) {
            if (!TARGET.instruction(i))
                return 0;
            int kind = TARGET.code.kind;
            if (kind == FirmwareCode.SHIFT) {
                int source = TARGET.code.rm, mode = TARGET.code.shiftType;
                int shift = TARGET.code.shift;
                if (FirmwareFunction.isArgument(TARGET.before(i, source), 0)) {
                    taskBits |= mode == 0 && shift == 22;
                    deviceBits |= mode == 1 && shift == 8;
                }
            } else if (kind == FirmwareCode.LOAD && TARGET.code.width == 1) {
                long address = TARGET.memoryAddress(i);
                if (FirmwareFunction.kind(address) != FirmwareFunction.CONSTANT
                        || !r.ramBytes(FirmwareFunction.offset(address), 1))
                    continue;
                int candidate = FirmwareFunction.offset(address);
                if (result != 0 && result != candidate)
                    return 0;
                result = candidate;
            }
        }
        return ownTask && taskBits && deviceBits ? result : 0;
    }
}
