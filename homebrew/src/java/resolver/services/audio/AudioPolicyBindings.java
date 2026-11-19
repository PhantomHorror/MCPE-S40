/* SPDX-License-Identifier: MIT */
/** Device-addressed server-send, streaming and media-policy request contracts. */
final class AudioPolicyBindings {
    private AudioPolicyBindings() {}

    // SendToServer resolves the task endpoint and consumes the message on failure.
    private static final RomRecipe READER = AudioDevicePatterns.AUDIO_DEVICE_READER();
    private static final RomRecipe WAIT = AudioDevicePatterns.AUDIO_DEVICE_WAIT();
    private static final RomRecipe SEND = AudioPolicyPatterns.AUDIO_POLICY_CM_SEND();
    // The player wrapper crosses a bank veneer into the common streaming reader.
    private static final RomRecipe RAW_READER = AudioPolicyPatterns.AUDIO_POLICY_RAW_READER();
    // Stock 0BA0 request: application type/preference4, flags12, stream subblock.
    private static final RomRecipe POLICY = AudioPolicyPatterns.AUDIO_POLICY_POLICY();
    // Default preference4 with music/navigation manifest overrides.
    private static final RomRecipe PREFERENCE = AudioPolicyPatterns.AUDIO_POLICY_PREFERENCE();
    private static final RomSearch SEARCH =
            new RomSearch(new RomRecipe[] {SEND, RAW_READER, POLICY});

    private static final FirmwareFunction READY = new FirmwareFunction();

    static void prepare() {}

    static int send(FirmwareResolver r) {
        if (!SEARCH.resolve(r))
            return 0;
        int send = SEARCH.address(0);
        int context = r.literal(send + 10), task = r.thumbCall(send + 6);
        if (!READY.read(r, AudioClassBindings.ready, 512) || !r.ram(context, 4))
            return 0;
        int taskCalls = 0, contextLoads = 0;
        for (int i = 0; i < READY.callCount; i++)
            if (READY.callTarget(i) == task)
                ++taskCalls;
        for (int i = 0; i < READY.count; i++)
            if (READY.instruction(i) && READY.code.kind == FirmwareCode.LITERAL
                    && READY.code.value == context)
                ++contextLoads;
        if (taskCalls != 1 || contextLoads == 0)
            return 0;
        int tail = r.thumbBranch(send + 134);
        if (tail == 0 || r.half(tail) != 0xb01b || r.half(tail + 2) != 0xbdf0
                || r.thumbCall(send + 126) != AudioClassBindings.delete)
            return 0;
        int preference = r.thumbCall(SEARCH.address(2) + 150) & ~1;
        if (!r.matches(preference, PREFERENCE)
                || r.thumbCall(preference + 54) != r.thumbCall(preference + 66))
            return 0;
        int reader = r.thumbCall(SEARCH.address(1) + 20) & ~1;
        if (!r.matches(reader, READER))
            return 0;
        int wait = r.thumbCall(reader + 44) & ~1;
        if (!r.matches(wait, WAIT) || r.thumbCall(reader + 28) != r.thumbCall(wait + 22)
                || !r.rom(r.literal(wait + 4) & ~1, 4))
            return 0;
        return send | 1;
    }
}
