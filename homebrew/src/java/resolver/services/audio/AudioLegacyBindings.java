/* SPDX-License-Identifier: MIT */
/** Legacy server-send contract; other services follow named methods and classes. */
final class AudioLegacyBindings {
    private AudioLegacyBindings() {}

    // SendToServer consumes the message through the class-derived destructor
    // when no server is registered. No firmware address selects the entry.
    private static final RomSearch SEND =
            new RomSearch(new RomRecipe[] {AudioLegacyPatterns.SEND()});

    static void prepare() {}

    static int send(FirmwareResolver r) {
        if (!SEND.resolve(r) || AudioClassBindings.free != r.api[FirmwareApi.FW_OS_BLOCK_DEALLOC])
            return 0;
        int send = SEND.address(0);
        return r.thumbCall(send + 32) == AudioClassBindings.delete ? send | 1 : 0;
    }
}
