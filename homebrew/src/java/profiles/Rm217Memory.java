/* SPDX-License-Identifier: MIT */
/** Older RAP mapping metadata for file, heap and clock service discovery. */
final class Rm217Memory extends FirmwareMemory {
    static final RomRecipe RANGE = Rm217MemoryPatterns.RANGE();

    Rm217Memory() {
        super("RM-217", 0xf0100400, 0xf2000000, 65536, 0, 0, 0xd8000000, 0xd9000000, false);
    }

    boolean discover(FirmwareResolver r) {
        int walker = r.findUnique(RANGE, romStart, bootBytes);
        if (walker == 0)
            return false;
        int end = r.romRangeEnd(r.literal(walker + 14));
        return end != 0 && r.setRomRegions(end - romStart, 0);
    }
}
