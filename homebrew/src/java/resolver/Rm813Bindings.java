/* SPDX-License-Identifier: MIT */
/** RAPU-specific native-call, cache and foreground display relationships. */
final class Rm813Bindings {
    private static final RomRecipe WRAPPER = Rm813Patterns.NATIVE_WRAPPER();
    private static final RomRecipe CLEAN = Rm813Patterns.CLEAN();
    private static final RomRecipe INVALIDATE = Rm813Patterns.INVALIDATE();
    private Rm813Bindings() {}
    static void prepare() {}

    static boolean nativeCall(FirmwareResolver r) {
        int wrapper = r.armLiteral(r.found[ResolverPatterns.DISPATCH] + 100, 12);
        if ((wrapper & 1) == 0 || !r.matches(wrapper & ~1, WRAPPER))
            return false;
        int entry = wrapper & ~1;
        int ringIndex = r.literal(entry + 2), nesting = r.literal(entry + 4);
        int ring = r.literal(entry + 22);
        if (!r.ram(ringIndex) || !r.ram(nesting) || !r.ram(ring, 16 * 4) || ringIndex == nesting
                || ring == nesting)
            return false;
        int cache = r.found[ResolverPatterns.CACHE];
        int clean = r.armLiteral(cache + 4, 12), invalidate = r.armLiteral(cache + 20, 12);
        if (!r.matches(clean, CLEAN) || !r.matches(invalidate, INVALIDATE))
            return false;
        int outerClean = r.armBranch(clean + 44), outerInvalidate = r.armBranch(invalidate + 48);
        return r.rom(outerClean, 4) && r.rom(outerInvalidate, 4) && outerClean != outerInvalidate;
    }

    static boolean display(FirmwareResolver r) {
        int refresh = r.found[ResolverPatterns.UI_REFRESH];
        int copy = r.thumbCall(refresh + 94) & ~1;
        int signal = r.thumbCall(copy + 312) & ~1;
        int resource = r.export("os_resource_reserve"), release = r.export("os_resource_release");
        if (!r.patternAt(ResolverPatterns.UI_COPY, copy)
                || !r.patternAt(ResolverPatterns.UI_SIGNAL, signal)
                || !r.ram(r.literal(refresh + 22))
                || r.literal(refresh + 22) != r.literal(copy + 10)
                || r.thumbCall(refresh + 16) != resource || r.thumbCall(refresh + 106) != release
                || r.thumbCall(copy + 308) != release
                || r.thumbCall(copy + 180) != r.export("gdi_copy_area"))
            return false;
        // The master-update export only checks ownership on RAPU. Presentation
        // must use the Java foreground copy and painter notification above.
        int update = r.api[FirmwareApi.FW_GDI_DISPLAY_MASTER_UPDATE];
        if ((update & 1) == 0 || !r.patternAt(ResolverPatterns.LCD_UPDATE, update & ~1))
            return false;
        int owner = r.literal((update & ~1) + 2) - 8;
        if (!r.ram(owner))
            return false;
        r.api[FirmwareApi.FW_LCD_OWNER] = owner;
        r.uiRefresh = refresh | 1;
        r.found[ResolverPatterns.UI_COPY] = copy;
        r.found[ResolverPatterns.UI_SIGNAL] = signal;
        return true;
    }
}
