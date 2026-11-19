/* SPDX-License-Identifier: MIT */
/**
 * Optional native candidate enumeration over an already validated ROM span.
 * The accelerator returns locations, never resolved bindings. Callers retain
 * the metadata, instruction and ABI checks used by the Java scanner.
 *
 * Filters occupy four words. MASK is (kind, mask, value, alignment),
 * SELF_POINTER is (kind, 0, 0, 0), POINTER_INITIAL is
 * (kind, pointed-region-start, pointed-region-bytes, initial-byte), and
 * THUMB_BACKEDGE is (kind, maximum-backward-bytes, 0, 0). Backedges must
 * target a Thumb BL/BLX prefix within the supplied span.
 */
abstract class ScanAccelerator {
    static final int FILTER_WORDS = 4;
    static final int MASK = 1, SELF_POINTER = 2, POINTER_INITIAL = 3, THUMB_BACKEDGE = 4;
    // Results are (filter index, ROM address) pairs. cursor is the next byte
    // offset in the requested span; bytes means complete. A page always ends
    // between words, so output must hold two pairs per filter.
    int count, cursor;

    /** No allocation or callbacks into application code during this call. */
    abstract boolean scan(
            int start, int bytes, int from, int[] filters, int filterWords, int[] output);
}
