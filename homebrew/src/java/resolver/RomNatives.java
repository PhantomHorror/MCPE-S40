/* SPDX-License-Identifier: MIT */
/**
 * Counted ROMized KVM method tables, selected by complete groups of native names.
 * An owner is an opaque VM class pointer, not a class name. Name-only matches in
 * unrelated tables are deliberately insufficient. Construct before forging.
 */
final class RomNatives {
    static final int FILES = 0, TIME = 1, AUDIO = 2, SOURCE = 3;
    static final int FILE_OPEN = 0, FILE_CLOSE = 1, FILE_READ = 2, FILE_WRITE = 3, FILE_MKDIR = 4,
                     FILE_DELETE = 5;
    static final int TIME_MILLIS = 0;
    static final int AUDIO_INIT = 0, AUDIO_CLOSE = 1, AUDIO_PAUSE = 2, AUDIO_RESUME = 3,
                     AUDIO_LEVEL = 4, AUDIO_OPEN_DATA = 5, AUDIO_PROPERTY = 6;
    static final int SOURCE_ACTIVE = 0, SOURCE_WRITE = 1, SOURCE_EOF = 2, SOURCE_RAM = 3,
                     SOURCE_FILE = 4;

    static RomNatives catalog(boolean files, boolean audio) {
        if (!files && !audio)
            return null;
        return new RomNatives(
                new String[][] {files
                                ? new String[] {"filesys_open", "filesys_close", "filesys_read",
                                          "filesys_write", "filesys_mkdir", "filesys_delete"}
                                : new String[0],
                        files ? new String[] {"currentTimeMillis"} : new String[0],
                        audio ? new String[] {"nInitAudio", "nCloseAudioSession", "nPauseAudio",
                                        "nResumeAudio", "nSetLevel", "nOpenDataSession",
                                        "nSetProperty"}
                              : new String[0],
                        audio ? new String[] {"createActiveSource", "writeData", "setEOF",
                                        "createRAMSource", "createFileSource"}
                              : new String[0]},
                AUTO_LAYOUT);
    }

    static final int NEXT_LENGTH_KEY = 0, LENGTH_KEY_NEXT = 1, AUTO_LAYOUT = 2;
    private static final int METHOD_BYTES = 32, MAX_METHODS = 4096;
    private static final int NATIVE = 0x100, ABSTRACT = 0x400, VALID_FLAGS = 0xddff;
    private static final int MAX_TABLES = 1024;
    private final String[][] groups;
    private final int layout;
    private final int[] tables, owners, counts, matches, groupStart;
    private final int[][] entries, records;
    private final String[] names;
    // First-word filters keep the ROM loop independent of the total
    // number of unrelated VM strings. IDs in the linked buckets start at one.
    final int[] prefixHeads = new int[256];
    final int[] nameNext, prefixes, prefixMasks;
    private final int[] headers, keys, keyHeads = new int[256], keyNext;
    private final int[] candidateRecords, candidateCounts;
    private final int[] collected = new int[MAX_TABLES];
    private final int[] scanFilters, scanNames;
    private final int[] scanHits;
    private int collectedCount;
    private boolean overflow;
    private FirmwareResolver cachedResolver;
    private int first, firstBytes, second, secondBytes;

    RomNatives(String[][] requested) {
        this(requested, NEXT_LENGTH_KEY);
    }

    RomNatives(String[][] requested, int utfLayout) {
        if (requested == null || requested.length == 0
                || (utfLayout != NEXT_LENGTH_KEY && utfLayout != LENGTH_KEY_NEXT
                        && utfLayout != AUTO_LAYOUT))
            throw new IllegalArgumentException("Native method groups and UTF layout required");
        groups = requested;
        layout = utfLayout;
        tables = new int[groups.length];
        owners = new int[groups.length];
        counts = new int[groups.length];
        matches = new int[groups.length];
        entries = new int[groups.length][];
        records = new int[groups.length][];
        groupStart = new int[groups.length];
        int total = 0;
        for (int i = 0; i < groups.length; i++) {
            if (groups[i] == null)
                throw new IllegalArgumentException("Empty native method group");
            groupStart[i] = total;
            total += groups[i].length;
            entries[i] = new int[groups[i].length];
            records[i] = new int[groups[i].length];
        }
        // The optional native engine emits candidates only. Both paths use
        // the same Java metadata and group validators below.
        scanFilters = new int[total * 4];
        scanNames = new int[total];
        scanHits = new int[total > 128 ? total * 4 : 512];
        names = new String[total + 1];
        nameNext = new int[total + 1];
        prefixes = new int[total + 1];
        prefixMasks = new int[total + 1];
        headers = new int[total + 1];
        keys = new int[total + 1];
        keyNext = new int[total + 1];
        candidateRecords = new int[total + 1];
        candidateCounts = new int[total + 1];
        for (int group = 0; group < groups.length; group++) {
            for (int member = 0; member < groups[group].length; member++) {
                int id = groupStart[group] + member + 1;
                String name = groups[group][member];
                int length = name.length();
                if (length < 1 || length > 255)
                    throw new IllegalArgumentException("Native method name length");
                names[id] = name;
                int n = length < 4 ? length : 4;
                for (int j = 0; j < n; j++)
                    prefixes[id] |= name.charAt(j) << (j * 8);
                prefixMasks[id] = n == 4 ? -1 : (1 << (n * 8)) - 1;
                int bucket = prefixes[id] & 255;
                nameNext[id] = prefixHeads[bucket];
                prefixHeads[bucket] = id;
            }
        }
    }

    int entry(int group, int member) {
        return entries[group][member];
    }
    int table(int group) {
        return tables[group];
    }
    int owner(int group) {
        return owners[group];
    }

    /** Names must be declared in the group before discovery. */
    int entry(FirmwareResolver r, int group, String name) {
        if (cachedResolver != r || tables[group] == 0)
            return 0;
        for (int i = 0; i < groups[group].length; i++)
            if (groups[group][i].equals(name))
                return entries[group][i];
        return 0;
    }

    boolean resolve(FirmwareResolver r) {
        return resolve(r, r.reused);
    }
    boolean resolve(FirmwareResolver r, boolean cached) {
        resolveAvailable(r, cached);
        for (int i = 0; i < groups.length; i++)
            if (groups[i].length != 0 && tables[i] == 0) {
                clear();
                return false;
            }
        return true;
    }

    /** Keep independent capabilities available when another native group is absent. */
    void resolveAvailable(FirmwareResolver r, boolean cached) {
        if (cached && cachedResolver == r && first == r.romStart && firstBytes == r.romBytes
                && second == r.secondaryStart && secondBytes == r.secondaryBytes) {
            boolean valid = true;
            for (int group = 0; group < groups.length; group++)
                if (tables[group] != 0 && !revalidate(r, group))
                    valid = false;
            if (valid)
                return;
        }
        clear();
        if (r.accelerator == null)
            r.scanNatives(this, layout);
        else if (!accelerated(r)) {
            clear();
            return;
        }
        if (overflow) {
            clear();
            return;
        }
        for (int id = 1; id < names.length; id++)
            for (int other = 1; other < id; other++)
                if (keys[id] != 0 && keys[id] == keys[other] && !names[id].equals(names[other]))
                    headers[id] = headers[other] = -1;
        for (int id = 1; id < names.length; id++) {
            if (headers[id] == 0 || headers[id] == -1)
                continue;
            int key = keys[id], bucket = key & 255;
            keyNext[id] = keyHeads[bucket];
            keyHeads[bucket] = id;
        }
        for (int i = 0; i < collectedCount; i++)
            select(r, collected[i]);
        for (int i = 0; i < groups.length; i++)
            if (matches[i] != 1)
                clearGroup(i);
        cachedResolver = r;
        first = r.romStart;
        firstBytes = r.romBytes;
        second = r.secondaryStart;
        secondBytes = r.secondaryBytes;
    }

    /**
     * Discover name keys first, then use those keys to find native records.
     * The native engine knows only word masks; it receives no KVM layout or
     * firmware service addresses. Counted owner tables are recovered here.
     */
    private boolean accelerated(FirmwareResolver r) {
        int queries = 0;
        for (int id = 1; id < names.length; id++) {
            scanNames[queries] = id;
            int q = queries++ * 4;
            scanFilters[q] = ScanAccelerator.MASK;
            scanFilters[q + 1] = prefixMasks[id];
            scanFilters[q + 2] = prefixes[id];
            scanFilters[q + 3] = 4;
        }
        if (!scan(r, queries, true))
            return false;
        queries = 0;
        for (int id = 1; id < names.length; id++) {
            if (headers[id] == 0 || headers[id] == -1)
                continue;
            scanNames[queries] = id;
            int q = queries++ * 4;
            scanFilters[q] = ScanAccelerator.MASK;
            scanFilters[q + 1] = 65535;
            scanFilters[q + 2] = keys[id];
            scanFilters[q + 3] = 4;
        }
        return scan(r, queries, false);
    }

    private boolean scan(FirmwareResolver r, int queries, boolean strings) {
        if (queries == 0)
            return true;
        ScanAccelerator scanner = r.accelerator;
        for (int bank = 0; bank < 2; bank++) {
            int start = bank == 0 ? r.romStart : r.secondaryStart;
            int bytes = bank == 0 ? r.romBytes : r.secondaryBytes;
            if (bytes < 4)
                continue;
            ++r.scanPasses;
            r.scanned += bytes;
            int cursor = 0;
            while (cursor < bytes) {
                if (!scanner.scan(start, bytes, cursor, scanFilters, queries * 4, scanHits)
                        || scanner.count < 0 || scanner.count > scanHits.length / 2
                        || scanner.cursor <= cursor || scanner.cursor > bytes)
                    return false;
                for (int i = 0; i < scanner.count; i++) {
                    int query = scanHits[i * 2], address = scanHits[i * 2 + 1];
                    int offset = address - start;
                    if (query < 0 || query >= queries || (address & 3) != 0 || offset < cursor
                            || offset > bytes - 4)
                        return false;
                    int id = scanNames[query];
                    if (strings) {
                        if (offset < 8)
                            continue;
                        if (layout != LENGTH_KEY_NEXT)
                            nameCandidate(r, address - 8, r.word(address - 4), NEXT_LENGTH_KEY, id);
                        if (layout != NEXT_LENGTH_KEY)
                            nameCandidate(r, address - 8, r.word(address - 8), LENGTH_KEY_NEXT, id);
                    } else if (r.half(address) == keys[id] && !collectMethod(r, address)) {
                        return false;
                    }
                }
                cursor = scanner.cursor;
            }
        }
        return true;
    }

    /** A named native record anchors its counted same-owner method table. */
    private boolean collectMethod(FirmwareResolver r, int record) {
        if (!r.rom(record, METHOD_BYTES) || (r.word(record + 20) & NATIVE) == 0)
            return true;
        int owner = r.word(record + 24);
        if ((owner & 3) != 0 || (!r.ram(owner) && !r.rom(owner, 4))
                || !methodShape(r, record, owner))
            return true;
        int firstRecord = record;
        for (int i = 1; i < MAX_METHODS; i++) {
            int previous = firstRecord - METHOD_BYTES;
            if (!r.rom(previous, METHOD_BYTES) || r.word(previous + 24) != owner)
                break;
            firstRecord = previous;
        }
        int table = firstRecord - 4;
        if (!r.rom(table, 4))
            return true;
        int count = r.word(table);
        if (count < 1 || count > MAX_METHODS || record - firstRecord >= count * METHOD_BYTES
                || !r.rom(firstRecord, count * METHOD_BYTES))
            return true;
        for (int i = 0; i < collectedCount; i++)
            if (collected[i] == table)
                return true;
        if (collectedCount == collected.length) {
            overflow = true;
            return false;
        }
        collected[collectedCount++] = table;
        return true;
    }

    private void clearGroup(int group) {
        tables[group] = owners[group] = counts[group] = matches[group] = 0;
        for (int j = 0; j < entries[group].length; j++)
            entries[group][j] = records[group][j] = 0;
    }
    private void clear() {
        cachedResolver = null;
        collectedCount = 0;
        overflow = false;
        for (int i = 0; i < groups.length; i++)
            clearGroup(i);
        for (int i = 0; i < keyHeads.length; i++)
            keyHeads[i] = 0;
        for (int i = 0; i < names.length; i++)
            headers[i] = keys[i] = keyNext[i] = 0;
    }

    /** The low alignment bit records which UTF header layout supplied the name. */
    private boolean namedHeader(FirmwareResolver r, int header, int id) {
        int address = header & ~1, order = header & 1;
        if (!r.rom(address, 8))
            return false;
        int packed = r.word(address + (order == NEXT_LENGTH_KEY ? 4 : 0));
        int next = r.word(address + (order == NEXT_LENGTH_KEY ? 0 : 4));
        return (packed & 65535) == names[id].length() && (packed >>> 16) != 0
                && (next == 0 || (next & 3) == 0 && r.rom(next, 8))
                && r.textAt(address + 8, names[id]);
    }

    void nameCandidate(FirmwareResolver r, int header, int packed, int order, int id) {
        if ((packed & 65535) != names[id].length() || (packed >>> 16) == 0)
            return;
        header |= order;
        if (!namedHeader(r, header, id))
            return;
        int key = packed >>> 16;
        if (headers[id] == 0) {
            headers[id] = header;
            keys[id] = key;
        } else if (headers[id] != -1 && (keys[id] != key || (headers[id] & 1) != order))
            headers[id] = -1;
    }

    private boolean methodShape(FirmwareResolver r, int record, int owner) {
        int flags = r.word(record + 20), access = flags & 7;
        if ((flags & ~VALID_FLAGS) != 0 || access != 0 && access != 1 && access != 2 && access != 4
                || r.word(record + 24) != owner || r.half(record) == 0)
            return false;
        int code = r.word(record + 4), lengths = r.word(record + 16);
        if ((flags & NATIVE) != 0)
            return code != 0 && ((code & 1) != 0 || (code & 3) == 0)
                    && r.rom(code & ~1, (code & 1) != 0 ? 2 : 4) && r.word(record + 8) == 0
                    && r.word(record + 12) == 0 && lengths == 0 && r.half(record + 28) == 0;
        if ((flags & ABSTRACT) != 0)
            return code == 0 && lengths == 0;
        int n = lengths & 65535;
        return r.rom(code, n == 0 ? 1 : n);
    }

    private boolean validateTable(FirmwareResolver r, int table, int count, int owner) {
        if ((table & 3) != 0 || count < 1 || count > MAX_METHODS
                || !r.rom(table, 4 + count * METHOD_BYTES) || (owner & 3) != 0
                || (!r.ram(owner) && !r.rom(owner, 4))
                || r.rom(table - 28, METHOD_BYTES) && r.word(table - 4) == owner)
            return false;
        for (int i = 0; i < count; i++)
            if (!methodShape(r, table + 4 + i * METHOD_BYTES, owner))
                return false;
        return true;
    }

    private boolean revalidate(FirmwareResolver r, int group) {
        int table = tables[group];
        if (!r.rom(table, 4) || r.word(table) != counts[group]
                || !validateTable(r, table, counts[group], owners[group]))
            return false;
        for (int member = 0; member < groups[group].length; member++) {
            int id = groupStart[group] + member + 1, record = records[group][member];
            if (!namedHeader(r, headers[id], id)
                    || r.half((headers[id] & ~1) + ((headers[id] & 1) == NEXT_LENGTH_KEY ? 6 : 2))
                            != keys[id]
                    || r.half(record) != keys[id] || (r.word(record + 20) & NATIVE) == 0
                    || r.word(record + 4) != entries[group][member])
                return false;
        }
        return true;
    }

    /** Find complete requested groups before doing the full record validation. */
    private void select(FirmwareResolver r, int table) {
        for (int id = 1; id < names.length; id++)
            candidateCounts[id] = candidateRecords[id] = 0;
        int count = r.word(table);
        for (int i = 0; i < count; i++) {
            int record = table + 4 + i * METHOD_BYTES, key = r.half(record);
            for (int id = keyHeads[key & 255]; id != 0; id = keyNext[id]) {
                if (key != keys[id] || (r.word(record + 20) & NATIVE) == 0)
                    continue;
                candidateRecords[id] = record;
                ++candidateCounts[id];
            }
        }
        boolean validated = false;
        int owner = r.word(table + 28);
        for (int group = 0; group < groups.length; group++) {
            if (groups[group].length == 0)
                continue;
            boolean complete = true;
            for (int member = 0; member < groups[group].length; member++)
                if (candidateCounts[groupStart[group] + member + 1] != 1)
                    complete = false;
            if (!complete)
                continue;
            if (!validated && !validateTable(r, table, count, owner))
                return;
            validated = true;
            ++matches[group];
            tables[group] = table;
            counts[group] = count;
            owners[group] = owner;
            for (int member = 0; member < groups[group].length; member++) {
                int record = candidateRecords[groupStart[group] + member + 1];
                records[group][member] = record;
                entries[group][member] = r.word(record + 4);
            }
        }
    }

    /** A small candidate list avoids a second full-ROM pass after names are known. */
    boolean collectCandidate(FirmwareResolver r, int table, int count) {
        if (!r.rom(table + 4, count * METHOD_BYTES))
            return true;
        int owner = r.word(table + 28);
        if ((owner & 3) != 0 || (!r.ram(owner) && !r.rom(owner, 4))
                || r.rom(table - 28, METHOD_BYTES) && r.word(table - 4) == owner
                || !methodShape(r, table + 4, owner))
            return true;
        for (int i = 0; i < count; i++) {
            int record = table + 4 + i * METHOD_BYTES;
            if (r.word(record + 24) != owner)
                return true;
            if ((r.word(record + 20) & NATIVE) == 0)
                continue;
            if (collectedCount == collected.length) {
                overflow = true;
                return false;
            }
            collected[collectedCount++] = table;
            return true;
        }
        return true;
    }
}
