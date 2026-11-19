/* SPDX-License-Identifier: MIT */
/** Named audio services, checked source layouts and Java media entry points. */
final class AudioBindings {
    private AudioBindings() {}

    private static final String[] EXPORT_NAMES = {"CM_ComMgr_Register", "CM_ComMgr_SetReady",
            "CM_ComMgr_UnRegister", "CM_ISIMes_Delete", "CM_Source_Factory_Return",
            "CM_Source_Factory_Forget", "CM_Fragment_Init", "CM_Source_WriteData", "_CallClass0"};
    private static final int[] EXPORT_SLOTS = {FirmwareApi.AUDIO_REGISTER_OBJECT,
            FirmwareApi.AUDIO_READY, FirmwareApi.AUDIO_UNREGISTER_OBJECT,
            FirmwareApi.AUDIO_DELETE_MESSAGE, FirmwareApi.AUDIO_SOURCE_ID,
            FirmwareApi.AUDIO_SOURCE_FORGET, FirmwareApi.AUDIO_FRAGMENT_INIT,
            FirmwareApi.AUDIO_SOURCE_WRITE, FirmwareApi.AUDIO_CLASS_CALL};

    static void prepare() {
        FirmwareClasses.prepare();
        AudioClassBindings.prepare();
        AudioNativeBindings.prepare();
        AudioLegacyBindings.prepare();
        AudioPolicyBindings.prepare();
    }

    static boolean bind(FirmwareResolver r) {
        int sourceBytes, exportedSource = 0;
        if (r.hasExports()) {
            exportedSource = r.exportObject("CCM_Source");
            sourceBytes = FirmwareClasses.classAt(r, exportedSource, 108, "CM_Source") ? 108
                    : FirmwareClasses.classAt(r, exportedSource, 120, "CM_Source")     ? 120
                                                                                       : 0;
        } else {
            sourceBytes = "RM-217".equals(r.familyId()) ? 96
                    : "RM-839".equals(r.familyId())     ? 120
                                                        : 0;
        }
        if (r.hasExports()) {
            for (int i = 0; i < EXPORT_NAMES.length; i++) {
                int entry = r.export(EXPORT_NAMES[i]);
                if (entry == 0)
                    return false;
                r.api[EXPORT_SLOTS[i]] = entry;
            }
        }
        if (sourceBytes == 0 || !AudioClassBindings.bind(r, sourceBytes)
                || !AudioNativeBindings.bind(r, sourceBytes))
            return false;
        int send, abi;
        if (r.hasExports()) {
            if (exportedSource != AudioClassBindings.source)
                return false;
            send = r.export("CM_ComMgr_SendToServer");
            if (send == 0)
                return false;
            abi = sourceBytes == 120 ? FirmwareApi.AUDIO_ABI_DEVICE_IHF
                                     : FirmwareApi.AUDIO_ABI_CLASSIC;
        } else if (sourceBytes == 96) {
            send = AudioLegacyBindings.send(r);
            abi = FirmwareApi.AUDIO_ABI_LEGACY;
        } else {
            send = AudioPolicyBindings.send(r);
            abi = FirmwareApi.AUDIO_ABI_DEVICE_MEDIA;
        }
        if (send == 0 || r.error != 0)
            return false;
        int[] api = r.api;
        api[FirmwareApi.AUDIO_PARENT_CLASS] = AudioClassBindings.parent;
        api[FirmwareApi.AUDIO_REGISTER_OBJECT] = AudioClassBindings.register;
        api[FirmwareApi.AUDIO_READY] = AudioClassBindings.ready;
        api[FirmwareApi.AUDIO_UNREGISTER_OBJECT] = AudioClassBindings.unregister;
        api[FirmwareApi.AUDIO_SEND] = send;
        api[FirmwareApi.AUDIO_DELETE_MESSAGE] = AudioClassBindings.delete;
        api[FirmwareApi.AUDIO_SOURCE_CREATE] = AudioNativeBindings.create;
        api[FirmwareApi.AUDIO_SOURCE_SHARE] = AudioNativeBindings.share;
        api[FirmwareApi.AUDIO_SOURCE_LIMITS] = AudioNativeBindings.limits;
        api[FirmwareApi.AUDIO_SOURCE_ID] = AudioNativeBindings.id;
        api[FirmwareApi.AUDIO_SOURCE_FORGET] = AudioNativeBindings.forget;
        api[FirmwareApi.AUDIO_SOURCE_EOF] = AudioClassBindings.eof;
        api[FirmwareApi.AUDIO_FRAGMENT_INIT] = AudioNativeBindings.fragment;
        api[FirmwareApi.AUDIO_SOURCE_WRITE] = AudioNativeBindings.write;
        api[FirmwareApi.AUDIO_CLASS_CALL] = AudioClassBindings.classCall;
        api[FirmwareApi.AUDIO_VOLUME_SCALE] = AudioNativeBindings.volume;
        api[FirmwareApi.AUDIO_ABI] = abi;
        return true;
    }
}
