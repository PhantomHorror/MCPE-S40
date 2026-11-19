/* SPDX-License-Identifier: MIT */
/** Asha 302 RAPU mapping and foreground Java display policy. */
final class Rm813Profile {
    static final int CODE_PAGES = ResolverPatterns.COUNT, FREE_PAGES = CODE_PAGES + 1;
    private Rm813Profile() {}

    static FirmwareProfile create() {
        FirmwareProfile.Layout l = new FirmwareProfile.Layout();
        l.useKvmDiscovery();
        l.useLibraryDescriptors();
        l.romStart = 0xf0100400;
        l.romLimit = 0xf1000000;
        l.ramStart = 0xd8000000;
        l.ramLimit = 0xe0000000;
        l.bootBytes = 128 * 1024;
        l.displayWidth = 320;
        l.displayHeight = 240;
        l.canvasLayout = FirmwareApi.CANVAS_CURRENT;
        l.inputLayout = FirmwareApi.INPUT_QWERTY;
        l.timerMessageLast = 611;
        l.ignoredTimer = -1;
        l.specialTimer = 222;
        l.kniReturnSpLdrOffset = 4;
        Rm813Bindings.prepare();
        Rm813ExecutableMemory.prepare();
        return new FirmwareProfile("RM-813", FirmwareProfiles.RAPU_BOOTSTRAP,
                new String[] {"Nokia302", "Nokia3020", "NokiaAsha302"}, patterns(), l);
    }

    private static FirmwareResolver.Pattern[] patterns() {
        FirmwareResolver.Pattern[] p = new FirmwareResolver.Pattern[FREE_PAGES + 1];
        FirmwareResolver.Pattern[] common = Rm443Profile.createPatterns();
        System.arraycopy(common, 0, p, 0, common.length);
        p[ResolverPatterns.RANGE] =
                new FirmwareResolver.Pattern(Rm813MemoryPatterns.RAPU_MEMORY_RANGES());
        p[ResolverPatterns.CACHE] = Rm813Patterns.CACHE();
        p[ResolverPatterns.APP_ID] = Rm813Patterns.APP_ID();
        p[ResolverPatterns.EVENT_POP] = Rm813Patterns.EVENT_POP();
        p[ResolverPatterns.DISPATCH] = Rm813Patterns.DISPATCH();
        p[ResolverPatterns.VM_TIMER] = Rm813Patterns.VM_TIMER();
        p[ResolverPatterns.MSG_COUNT] = Rm813Patterns.MSG_COUNT();
        p[ResolverPatterns.SPECIAL_TIMER] = Rm813Patterns.SPECIAL_TIMER();
        p[ResolverPatterns.LCD_RESERVE] = null;
        p[ResolverPatterns.LCD_UPDATE] = Rm813Patterns.LCD_UPDATE();
        p[ResolverPatterns.UI_REFRESH] = Rm813Patterns.UI_REFRESH();
        p[ResolverPatterns.UI_COPY] = Rm813Patterns.UI_COPY();
        p[ResolverPatterns.UI_SIGNAL] = Rm813Patterns.UI_SIGNAL();
        p[CODE_PAGES] = Rm813ExecutablePatterns.CODE_PAGES();
        p[FREE_PAGES] = Rm813ExecutablePatterns.FREE();
        return p;
    }
}
