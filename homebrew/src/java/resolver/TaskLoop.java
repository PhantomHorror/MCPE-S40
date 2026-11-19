/* SPDX-License-Identifier: MIT */
/**
 * Identify the Java task by its named message services and queue-drain graph.
 * Register allocation, local instruction spacing and call displacement are not
 * identities. Every reachable edge must remain in this bounded, closed loop.
 */
final class TaskLoop {
    static final int BYTES = 256;
    private static final int NODES = BYTES / 2, MAX_CALLERS = 256;
    private final FirmwareCode code = new FirmwareCode();
    private final int[] callers = new int[MAX_CALLERS];
    // Collected during the resolver's existing ROM pass, before exports are
    // available. A closed task loop has a short backedge to its receive call.
    // Overflow falls back to a caller search rather than limiting firmware size.
    private final int[] loopCandidates;
    private int candidateCount;
    private boolean collected, candidateOverflow;
    private final int[] state = new int[NODES], kind = new int[NODES], targets = new int[NODES];
    private final int[] next = new int[NODES], taken = new int[NODES], condition = new int[NODES];
    private final int[] pending = new int[NODES], visited = new int[NODES], callAt = new int[NODES];
    private final int[] calls = new int[16], callTargets = new int[16];
    private final int[] expression = new int[16], constant = new int[16];
    private int work, count, base, serial;
    int entry, vmTimer, messageCount, specialHandler;

    TaskLoop() {
        this(true);
    }

    TaskLoop(boolean collect) {
        loopCandidates = new int[collect ? 8192 : 0];
    }

    void beginCollection() {
        candidateCount = 0;
        candidateOverflow = collected = false;
    }

    void collectBackedge(int[] data, int origin, int bankStart, int address, int instruction) {
        int target = address + 4 + ((instruction & 2047) - 2048) * 2;
        if (target < bankStart || target >= address || address - target >= BYTES)
            return;
        int index = (target - origin) >>> 2;
        int word = data[index];
        int first = word >>> ((target & 2) * 8);
        if ((first & 0xf800) != 0xf000)
            return;
        int second = (target & 2) == 0 ? word >>> 16 : data[index + 1];
        int suffix = second & 0xf800;
        if (suffix != 0xf800 && suffix != 0xe800)
            return;
        if (candidateCount == loopCandidates.length) {
            candidateOverflow = true;
            return;
        }
        loopCandidates[candidateCount++] = target;
    }

    void finishCollection() {
        collected = !candidateOverflow;
    }

    boolean resolve(FirmwareResolver r, boolean cached) {
        int old = entry;
        entry = vmTimer = messageCount = specialHandler = 0;
        if (cached && old != 0 && inspect(r, old)) {
            entry = old;
            return true;
        }
        int match = 0, timer = 0, messages = 0, special = 0;
        if (collected) {
            int receive = FirmwareCode.normalize(r, r.api[FirmwareApi.FW_OS_MSG_RECEIVE]);
            for (int i = 0; i < candidateCount; i++) {
                int candidate = loopCandidates[i];
                if (candidate == match || !code.decode(r, candidate | 1) || code.target != receive
                        || !inspect(r, candidate))
                    continue;
                if (match != 0)
                    return false;
                match = candidate;
                timer = vmTimer;
                messages = messageCount;
                special = specialHandler;
            }
            entry = match;
            vmTimer = timer;
            messageCount = messages;
            specialHandler = special;
            if (match != 0)
                return true;
            // A compiler may arrange the loop with a different backedge form.
            // Candidate collection is an accelerator, not a firmware format.
        }
        for (int bank = 0; bank < 2; bank++) {
            int first = bank == 0 ? r.romStart : r.secondaryStart;
            int bytes = bank == 0 ? r.romBytes : r.secondaryBytes;
            if (bytes == 0)
                continue;
            int found = FirmwareCode.findCallers(
                    r, r.api[FirmwareApi.FW_OS_MSG_RECEIVE], first, bytes, callers);
            ++r.scanPasses;
            r.scanned += bytes;
            if (found < 0)
                return false;
            for (int i = 0; i < found; i++) {
                int candidate = callers[i];
                if ((candidate & 1) == 0 || !inspect(r, candidate & ~1))
                    continue;
                if (match != 0)
                    return false;
                match = candidate & ~1;
                timer = vmTimer;
                messages = messageCount;
                special = specialHandler;
            }
        }
        entry = match;
        vmTimer = timer;
        messageCount = messages;
        specialHandler = special;
        return match != 0;
    }

    private boolean enqueue(int pointer) {
        int offset = (pointer & ~1) - base;
        if ((pointer & 1) == 0 || offset < 0 || offset >= BYTES || (offset & 1) != 0)
            return false;
        int node = offset / 2;
        if (state[node] == -1)
            return false; // An edge into a BL's second half is not an instruction.
        if (state[node] == 0) {
            if (work == pending.length)
                return false;
            state[node] = 1;
            pending[work++] = node;
        }
        return true;
    }

    private boolean graph(FirmwareResolver r, int address) {
        base = address;
        work = count = 0;
        for (int i = 0; i < NODES; i++) {
            state[i] = 0;
            callAt[i] = -1;
            next[i] = taken[i] = -1;
        }
        if (!enqueue(base | 1))
            return false;
        while (work != 0) {
            int node = pending[--work], at = base + node * 2;
            if (!code.decode(r, at | 1) || code.kind == FirmwareCode.RETURN
                    || code.kind == FirmwareCode.INDIRECT
                    || (code.kind == FirmwareCode.CALL && code.target == 0))
                return false;
            state[node] = 2;
            kind[node] = code.kind;
            targets[node] = code.target;
            condition[node] = code.condition;
            if (code.size == 4) {
                if (node + 1 >= NODES || state[node + 1] != 0)
                    return false;
                state[node + 1] = -1;
            }
            if (code.kind == FirmwareCode.BRANCH) {
                if (!enqueue(code.target))
                    return false;
                taken[node] = ((code.target & ~1) - base) / 2;
            }
            if (code.kind != FirmwareCode.BRANCH || code.condition != FirmwareCode.ALWAYS) {
                if (!enqueue(code.fallthrough))
                    return false;
                next[node] = ((code.fallthrough & ~1) - base) / 2;
            }
        }
        // Stable instruction order makes call roles independent of graph walk order.
        for (int node = 0; node < NODES; node++) {
            if (state[node] != 2 || kind[node] != FirmwareCode.CALL)
                continue;
            if (count == calls.length)
                return false;
            calls[count] = node;
            callTargets[count] = targets[node];
            callAt[node] = count++;
        }
        return count > 0 && calls[0] == 0;
    }

    /** All next calls reachable without crossing another call, as a role bitset. */
    private int nextCalls(int start) {
        if (start < 0)
            return 0;
        if (++serial == 0) {
            for (int i = 0; i < NODES; i++)
                visited[i] = 0;
            serial = 1;
        }
        work = 0;
        pending[work++] = start;
        visited[start] = serial;
        int result = 0;
        while (work != 0) {
            int node = pending[--work];
            if (callAt[node] >= 0) {
                result |= 1 << callAt[node];
                continue;
            }
            int a = next[node], b = taken[node];
            if (a >= 0 && visited[a] != serial) {
                visited[a] = serial;
                pending[work++] = a;
            }
            if (b >= 0 && visited[b] != serial) {
                visited[b] = serial;
                pending[work++] = b;
            }
        }
        return result;
    }

    private boolean edge(int call, int expected) {
        return nextCalls(next[calls[call]]) == expected;
    }

    /** Prove the branch tests this call's result against zero without clobbering it. */
    private boolean zeroDecision(FirmwareResolver r, int call, int zero, int nonzero) {
        int aliases = 1, node = next[calls[call]];
        boolean compared = false;
        for (int budget = 0; budget < 24 && node >= 0; budget++) {
            if (!code.decode(r, (base + node * 2) | 1))
                return false;
            if (code.kind == FirmwareCode.BRANCH) {
                if (!compared || (code.condition != 0 && code.condition != 1))
                    return false;
                int yes = nextCalls(taken[node]), no = nextCalls(next[node]);
                return code.condition == 0 ? yes == zero && no == nonzero
                                           : no == zero && yes == nonzero;
            }
            if (code.kind == FirmwareCode.CALL)
                return false;
            if (code.setsFlags)
                compared = code.kind == FirmwareCode.CMP && code.rm < 0 && code.rn >= 0
                        && (aliases & (1 << code.rn)) != 0 && code.immediate == 0;
            boolean copy = code.kind == FirmwareCode.MOVE && code.rm >= 0
                    && (aliases & (1 << code.rm)) != 0;
            aliases &= ~code.writes;
            if (copy && code.rd >= 0)
                aliases |= 1 << code.rd;
            node = next[node];
        }
        return false;
    }

    /** Symbolically check message-192 against the profile's timer envelope. */
    private boolean timerRange(FirmwareResolver r, int internal, int phonet) {
        for (int i = 0; i < 16; i++) {
            expression[i] = 0;
            constant[i] = 0;
        }
        expression[0] = 2; // 1 = constant; 2 = received message plus constant.
        int node = next[calls[0]];
        for (int budget = 0; budget < 32 && node >= 0; budget++) {
            if (!code.decode(r, (base + node * 2) | 1) || code.kind == FirmwareCode.CALL)
                return false;
            if (code.kind == FirmwareCode.CMP && code.rn >= 0 && code.rm >= 0
                    && expression[code.rn] == 2 && constant[code.rn] == -192
                    && expression[code.rm] == 1
                    && constant[code.rm] == r.profile.timerMessageLast - 192) {
                int branch = next[node];
                return branch >= 0 && kind[branch] == FirmwareCode.BRANCH && condition[branch] == 8
                        && nextCalls(taken[branch]) == ((1 << phonet) | (1 << internal));
            }
            int type = 0, number = 0;
            if (code.kind == FirmwareCode.CONSTANT) {
                type = 1;
                number = code.value;
            } else if (code.kind == FirmwareCode.MOVE && code.rm >= 0) {
                type = expression[code.rm];
                number = constant[code.rm];
            } else if ((code.kind == FirmwareCode.ADD || code.kind == FirmwareCode.SUB)
                    && code.rn >= 0 && expression[code.rn] != 0
                    && (code.rm < 0 || expression[code.rm] == 1)) {
                type = expression[code.rn];
                int amount = code.rm < 0 ? code.immediate : constant[code.rm];
                number = constant[code.rn] + (code.kind == FirmwareCode.SUB ? -amount : amount);
            }
            for (int register = 0; register < 16; register ++)
                if ((code.writes & (1 << register)) != 0)
                    expression[register] = 0;
            if (code.rd >= 0 && (code.writes & (1 << code.rd)) != 0) {
                expression[code.rd] = type;
                constant[code.rd] = number;
            }
            // The first zero-message exit bypasses the timer envelope. Follow
            // only the nonzero path; no arbitrary branch traversal is inferred.
            if (code.kind == FirmwareCode.BRANCH) {
                if (code.condition != 0 || nextCalls(taken[node]) != (1 << internal))
                    return false;
            }
            node = next[node];
        }
        return false;
    }

    /** A timer-ID equality guard must route to the expected next calls. */
    private boolean constantGuard(
            FirmwareResolver r, int first, int last, int constant, int equal, int different) {
        int matches = 0;
        for (int node = calls[first] + 2; node < calls[last]; node++) {
            if (state[node] != 2 || !code.decode(r, (base + node * 2) | 1)
                    || code.kind != FirmwareCode.CMP || code.rm >= 0 || code.immediate != constant)
                continue;
            int branch = next[node];
            if (branch < 0 || kind[branch] != FirmwareCode.BRANCH)
                continue;
            int yes = nextCalls(taken[branch]), no = nextCalls(next[branch]);
            if ((condition[branch] == 0 && yes == equal && no == different)
                    || (condition[branch] == 1 && no == equal && yes == different))
                matches++;
        }
        return matches == 1;
    }

    boolean inspect(FirmwareResolver r, int address) {
        if (!graph(r, address))
            return false;
        boolean special = r.profile.specialTimer >= 0;
        if (count != (special ? 10 : 9))
            return false;
        int timeout = 2, phonet = special ? 4 : 3, internal = phonet + 1;
        int messages = internal + 1, idle = internal + 2, drain = internal + 3, scan = internal + 4;
        if (callTargets[0] != FirmwareCode.normalize(r, r.api[FirmwareApi.FW_OS_MSG_RECEIVE])
                || callTargets[timeout]
                        != FirmwareCode.normalize(r, r.api[FirmwareApi.FW_CM_TIMER_TIMEOUT])
                || callTargets[phonet]
                        != FirmwareCode.normalize(
                                r, r.api[FirmwareApi.FW_CM_COMMGR_PROCESSPHONETMESSAGE])
                || callTargets[internal]
                        != FirmwareCode.normalize(
                                r, r.api[FirmwareApi.FW_CM_COMMGR_PROCESSINTERNALQUEUE])
                || callTargets[drain] != callTargets[internal]
                || callTargets[scan]
                        != FirmwareCode.normalize(
                                r, r.api[FirmwareApi.FW_CM_COMMGR_SCANISISUBSCRIPTIONS]))
            return false;
        int internalBit = 1 << internal, scanBit = 1 << scan;
        if (!edge(timeout, internalBit) || !edge(phonet, internalBit)
                || !edge(internal, 1 << messages) || !edge(idle, 1 << drain) || !edge(scan, 1)
                || (special && !edge(3, internalBit))
                || !zeroDecision(r, messages, 1 << idle, scanBit)
                || !zeroDecision(r, drain, scanBit, 1 << messages)
                || !zeroDecision(r, 1, 1 << timeout, special ? internalBit | (1 << 3) : internalBit)
                || !zeroDecision(r, 0, internalBit, (1 << 1) | (1 << phonet) | internalBit)
                || !timerRange(r, internal, phonet)
                || (r.profile.ignoredTimer >= 0
                        && !constantGuard(r, 0, 1, r.profile.ignoredTimer, internalBit, 1 << 1))
                || (special
                        && !constantGuard(r, 1, 3, r.profile.specialTimer, 1 << 3, internalBit)))
            return false;
        if (!r.patternAt(ResolverPatterns.VM_TIMER, callTargets[1] & ~1)
                || !r.patternAt(ResolverPatterns.MSG_COUNT, callTargets[messages] & ~1)
                || (special && !r.patternAt(ResolverPatterns.SPECIAL_TIMER, callTargets[3] & ~1)))
            return false;
        vmTimer = callTargets[1];
        messageCount = callTargets[messages];
        specialHandler = special ? callTargets[3] : 0;
        return true;
    }
}
