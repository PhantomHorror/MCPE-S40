/* SPDX-License-Identifier: MIT */
/** Firmware relationships for resident protocol hooks. */
final class BridgeBindings {
    private BridgeBindings() {}

    // The hook copies this complete, named class table and the stock object ABI.
    // Register allocation and the receive method's local stack frame are immaterial.
    private static final int PANEL_OBJECT_BYTES = 284, PANEL_CLASS_LAYOUT = 0x011c000d;
    private static final int INITIALIZE = 0xc004, RECEIVE = 0xc009;
    private static final FirmwareFunction CONSTRUCTOR = new FirmwareFunction();

    static void prepare() {
        FirmwareClasses.prepare();
        ComMgrBindings.prepare();
    }

    static boolean bind(FirmwareResolver r) {
        if (!"RM-443".equals(r.familyId()))
            return false;
        int klass = r.classes.find(r, RomClasses.PANEL, PANEL_OBJECT_BYTES);
        if (klass == 0 || r.word(klass + 12) != PANEL_CLASS_LAYOUT)
            return false;
        int initialize = FirmwareClasses.firstDeclared(r, klass, INITIALIZE);
        int receive = FirmwareClasses.firstDeclared(r, klass, RECEIVE);
        int register = FirmwareCode.normalize(r, r.export("CM_ComMgr_Register"));
        if (initialize == 0 || receive == 0 || register == 0
                || !CONSTRUCTOR.read(r, initialize, 1024) || !CONSTRUCTOR.balancedReturns())
            return false;
        int pointer = 0, initializeCalls = 0;
        for (int i = 0; i < CONSTRUCTOR.callCount; i++) {
            if (FirmwareFunction.isConstant(CONSTRUCTOR.argument(i, 0), klass)
                    && FirmwareFunction.isConstant(CONSTRUCTOR.argument(i, 2), INITIALIZE)
                    && FirmwareFunction.isConstant(CONSTRUCTOR.argument(i, 3), 0))
                initializeCalls++;
            if (CONSTRUCTOR.callTarget(i) != register)
                continue;
            // Panel registers its singleton for protocol resource 0x53, object 14.
            // The loaded object, rather than an adjacent literal, identifies the
            // RAM slot replaced by the resident bridge.
            if (!FirmwareFunction.isConstant(CONSTRUCTOR.argument(i, 1), 0x53)
                    || !FirmwareFunction.isConstant(CONSTRUCTOR.argument(i, 2), 14))
                return false;
            long object = CONSTRUCTOR.argument(i, 0);
            int producer = FirmwareFunction.kind(object) - FirmwareFunction.LOADED;
            if (producer < 0 || FirmwareFunction.offset(object) != 0
                    || !CONSTRUCTOR.instruction(producer)
                    || CONSTRUCTOR.code.kind != FirmwareCode.LOAD || CONSTRUCTOR.code.width != 4)
                return false;
            long slot = CONSTRUCTOR.memoryAddress(producer);
            if (pointer != 0 || FirmwareFunction.kind(slot) != FirmwareFunction.CONSTANT)
                return false;
            pointer = FirmwareFunction.offset(slot);
        }
        int contexts = ComMgrBindings.taskContexts(r), objectTask = ComMgrBindings.objectTask(r);
        if (initializeCalls != 1 || !r.ram(pointer, 4) || contexts == 0 || objectTask == 0)
            return false;
        int messageNew = r.export("CM_ISIMes_New_Zero"),
            messageDelete = r.export("CM_ISIMes_Delete");
        int call = r.export("_CallClass3");
        if (messageNew == 0 || messageDelete == 0 || call == 0 || r.error != 0)
            return false;
        int[] api = r.api;
        api[FirmwareApi.BRIDGE_PANEL_POINTER] = pointer;
        api[FirmwareApi.BRIDGE_ORIGINAL_CLASS] = klass;
        api[FirmwareApi.BRIDGE_ORIGINAL_RX] = receive;
        api[FirmwareApi.BRIDGE_CLASS_SIZES] = r.word(klass + 12);
        api[FirmwareApi.BRIDGE_TASK_CONTEXTS] = contexts;
        api[FirmwareApi.BRIDGE_DEVICE] = ComMgrBindings.deviceAddress(r, objectTask);
        api[FirmwareApi.BRIDGE_OBJECT_TASK] = objectTask;
        api[FirmwareApi.BRIDGE_MESSAGE_NEW] = messageNew;
        api[FirmwareApi.BRIDGE_MESSAGE_DELETE] = messageDelete;
        api[FirmwareApi.BRIDGE_CALL_CLASS3] = call;
        api[FirmwareApi.BRIDGE_RAM_START] = r.ramStart;
        api[FirmwareApi.BRIDGE_RAM_END] = r.ramLimit;
        api[FirmwareApi.BRIDGE_ROM_START] = r.romStart;
        api[FirmwareApi.BRIDGE_ROM_END] = r.romStart + r.romBytes;
        api[FirmwareApi.BRIDGE_ABI] = FirmwareApi.BRIDGE_ABI_RM443;
        return r.error == 0;
    }
}
