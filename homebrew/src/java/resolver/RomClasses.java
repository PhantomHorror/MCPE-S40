/* SPDX-License-Identifier: MIT */
/**
 * Named ComMgr class records collected alongside the ordinary ROM walk.
 * The record's self pointer is the cheap filter; names, method tables and
 * callable pointers establish identity. No instruction bytes participate.
 */
final class RomClasses {
    static final int CONNECTION = 0, SOURCE = 1, PRODUCER = 2, ACTIVE_SOURCE = 3, PANEL = 4;
    private static final String[] NAMES = {
            "ConnLayer", "CM_Source", "CM_Source_Producer", "Active_Source", "MessageParser"};
    private final int[] addresses = new int[NAMES.length];
    private final int[] counts = new int[NAMES.length];

    void reset() {
        for (int i = 0; i < counts.length; i++) {
            addresses[i] = 0;
            counts[i] = 0;
        }
    }

    /** Called only when an aligned ROM word equals its own address. */
    void candidate(FirmwareResolver r, int address) {
        if (!r.rom(address, 20))
            return;
        int name = r.word(address + 16);
        if (!r.rom(name, 1))
            return;
        for (int i = 0; i < NAMES.length; i++) {
            if (!r.textAt(name, NAMES[i]) || !FirmwareClasses.valid(r, address))
                continue;
            addresses[i] = address;
            if (counts[i] < 2)
                counts[i]++;
        }
    }

    /** Recheck metadata on every use, including the warm resolver path. */
    int find(FirmwareResolver r, int role, int objectBytes) {
        if (role < 0 || role >= counts.length || counts[role] != 1)
            return 0;
        int address = addresses[role];
        return FirmwareClasses.classAt(r, address, objectBytes, NAMES[role])
                        && FirmwareClasses.valid(r, address)
                ? address
                : 0;
    }
}
