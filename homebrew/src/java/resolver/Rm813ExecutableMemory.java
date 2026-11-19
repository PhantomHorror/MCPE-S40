/* SPDX-License-Identifier: MIT */
/** Discover the VM's executable-page allocator and its matching kernel release. */
final class Rm813ExecutableMemory {
    private static final RomRecipe ALLOCATE = Rm813ExecutablePatterns.ALLOCATE();
    private static final RomRecipe ATTRIBUTES = Rm813ExecutablePatterns.ATTRIBUTES();
    private static final RomRecipe IRQ_LOCK = Rm813ExecutablePatterns.IRQ_LOCK();
    private static final RomRecipe IRQ_UNLOCK = Rm813ExecutablePatterns.IRQ_UNLOCK();
    private Rm813ExecutableMemory() {}
    static void prepare() {}

    private static int irqLeaf(FirmwareResolver r, int entry, RomRecipe leaf) {
        if ((entry & 1) == 0 || !r.rom(entry & ~1, 8))
            return 0;
        int wrapper = entry & ~1;
        if (r.half(wrapper) != 0xb510 || r.half(wrapper + 6) != 0xbd10)
            return 0;
        int target = r.thumbCall(wrapper + 2);
        if ((target & 1) == 0 || !r.matches(target & ~1, leaf)
                || r.literal(target & ~1) != 0xffc00080)
            return 0;
        return target & ~1;
    }

    static boolean resolve(FirmwareResolver r) {
        int pages = r.found[Rm813Profile.CODE_PAGES], free = r.found[Rm813Profile.FREE_PAGES];
        if (!r.patternAt(Rm813Profile.CODE_PAGES, pages)
                || !r.patternAt(Rm813Profile.FREE_PAGES, free))
            return false;
        // The VM brackets kernel allocation with the ordinary interrupt API,
        // then applies the exact executable page attributes described by CODE_PAGES.
        int lock = r.thumbCall(pages + 12), allocate = r.thumbCall(pages + 18);
        int unlock = r.thumbCall(pages + 24), attributes = r.thumbCall(pages + 58);
        if ((allocate & 1) == 0 || !r.matches(allocate & ~1, ALLOCATE) || (attributes & 1) == 0
                || !r.matches(attributes & ~1, ATTRIBUTES))
            return false;
        int alloc = allocate & ~1;
        int pool = r.literal(alloc + 26);
        if (!r.ram(pool - 12, 32) || pool != r.literal(free + 14) || r.literal(alloc) != 0x7fffffff
                || r.literal(free + 6) != 0x7fffffff || r.thumbCall(free + 226) != attributes
                || r.thumbCall(free + 254) != r.thumbCall(alloc + 90))
            return false;
        int lockLeaf = irqLeaf(r, lock, IRQ_LOCK), unlockLeaf = irqLeaf(r, unlock, IRQ_UNLOCK);
        if (lockLeaf == 0 || unlockLeaf == 0 || lockLeaf == unlockLeaf
                || r.thumbCall(lockLeaf + 8) != r.thumbCall(unlockLeaf + 8) || r.error != 0)
            return false;
        r.api[FirmwareApi.EXEC_ALLOCATE] = allocate;
        r.api[FirmwareApi.EXEC_FREE] = free | 1;
        r.api[FirmwareApi.EXEC_ATTRIBUTES] = attributes;
        r.api[FirmwareApi.EXEC_IRQ_LOCK] = lock;
        r.api[FirmwareApi.EXEC_IRQ_UNLOCK] = unlock;
        return true;
    }
}
