/* SPDX-License-Identifier: MIT */
/** RAP service context without a KVM launcher or display contract. */
final class Rm443Memory extends FirmwareMemory {
    private static final RomRecipe RANGE = Rm443Patterns.RANGE();

    Rm443Memory() {
        super("RM-443", 0xf0100400, 0xf2000000, 65536, 0, 0, 0xd8000000, 0xda000000, true);
    }

    boolean discover(FirmwareResolver r) {
        int walker = r.findUnique(RANGE, romStart, bootBytes);
        if (walker == 0)
            return false;
        int end = r.romRangeEnd(r.literal(walker + 14));
        return end != 0 && r.setRomRegions(end - romStart, 0);
    }
}
