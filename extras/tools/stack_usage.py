#!/usr/bin/env python3
"""Compute the worst case stack usage of a call chain on the ESP8266.

The xtensa compiler reports the frame size of every function in a .su file
(-fstack-usage). The call graph is recovered from the object files: xtensa
emits "callx0 a0" for every call and stores the target in a literal pool
entry, so the callee is named by the R_XTENSA_ASM_EXPAND relocation that
belongs to the l32r instruction which loads it.

Usage: stack_usage.py <build-dir> <root function> [<root function> ...]
"""
import os
import re
import subprocess
import sys

NM = os.path.expanduser(
    "~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-nm")
OBJDUMP = os.path.expanduser(
    "~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-objdump")


def parse_su(build_dir):
    """function name -> frame size in bytes

    The .su files use the source level name ("homekit_server_process"),
    while objdump uses the mangled name. The mapping between the two is
    established later by match_frames().
    """
    frames = {}
    for root, _dirs, files in os.walk(build_dir):
        for f in files:
            if not f.endswith(".su"):
                continue
            path = os.path.join(root, f)
            with open(path) as fh:
                for line in fh:
                    parts = line.rstrip("\n").split("\t")
                    if len(parts) < 2:
                        continue
                    loc = parts[0]
                    # C:   "path/file.c:454:5:crypto_ed25519_verify"
                    # C++: "path/file.cpp:3130:6:void foo(int)"
                    # The path may contain colons, so split from the right.
                    fields = loc.rsplit(":", 3)
                    if len(fields) < 4:
                        continue
                    sig = fields[3]
                    # the function name is the identifier right before the
                    # parameter list, or the whole field for C
                    m = re.match(r"[^()]*?([A-Za-z_][A-Za-z0-9_]*)\s*\(",
                                 sig)
                    if m:
                        name = m.group(1)
                    elif re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", sig):
                        name = sig
                    else:
                        continue
                    try:
                        size = int(parts[1])
                    except ValueError:
                        continue
                    # a function can appear in several objects, keep the max
                    frames[name] = max(frames.get(name, 0), size)
    return frames


def demangle(name):
    """C++ mangled name -> source level name (best effort, no c++filt)."""
    if not name.startswith("_Z"):
        return name
    rest = name[2:]
    i = 0
    # nested name: N <cv> <len> <name> ... E
    if i < len(rest) and rest[i] == "N":
        i += 1
        # cv qualifiers and ref qualifiers
        while i < len(rest) and rest[i] in "KVrRO":
            i += 1
        parts = []
        while i < len(rest) and rest[i].isdigit():
            # the length is terminated by a non digit
            j = i
            while j < len(rest) and rest[j].isdigit():
                j += 1
            n = int(rest[i:j])
            i = j
            parts.append(rest[i:i + n])
            i += n
            if i < len(rest) and rest[i] == "I":
                # template argument list: skip it
                depth = 0
                while i < len(rest):
                    if rest[i] == "I":
                        depth += 1
                    elif rest[i] == "E":
                        depth -= 1
                        if depth == 0:
                            i += 1
                            break
                    i += 1
        if parts:
            return parts[-1]
    # unscoped name: _Z <len> <name> ...
    if i < len(rest) and rest[i].isdigit():
        j = i
        while j < len(rest) and rest[j].isdigit():
            j += 1
        n = int(rest[i:j])
        return rest[j:j + n]
    return name


def objdump_lines(obj):
    return subprocess.run([OBJDUMP, "-dr", obj], capture_output=True,
                          text=True).stdout.splitlines()


# "10b: R_XTENSA_ASM_EXPAND  .text.ge_p3_to_cached+0x14"  (same object)
# "83:  R_XTENSA_ASM_EXPAND  ge_frombytes_negate_vartime"   (other object)
RELOC = re.compile(
    r"^\s*([0-9a-fA-F]+):\s+R_XTENSA_ASM_EXPAND\s+"
    r"(?:\.text\.)?(\S+?)(?:\+0x[0-9a-fA-F]+)?\s*$")
# "<ge_double_scalarmult_vartime>:" starts a function
FUNC = re.compile(r"^[0-9a-fA-F]+ <([^>]+)>:")
# "10b:  l32r a0, 4 <...>" loads a literal into a0
L32R = re.compile(r"^\s*([0-9a-fA-F]+):\s+[0-9a-f]+\s+l32r\s+a(\d+),")
# "10e:  callx0 a0"
CALLX = re.compile(r"^\s*([0-9a-fA-F]+):\s+[0-9a-f]+\s+callx0\s+a(\d+)")


def parse_calls(obj):
    """object file -> {caller: set(callees)}"""
    lines = objdump_lines(obj)
    calls = {}
    current = None
    # address -> callee name, from the R_XTENSA_ASM_EXPAND relocations
    literal_target = {}
    pending = []

    for line in lines:
        m = FUNC.match(line)
        if m:
            current = m.group(1)
            calls.setdefault(current, set())
            continue

        m = RELOC.match(line)
        if m:
            literal_target[m.group(1)] = m.group(2)
            continue

        m = L32R.match(line)
        if m:
            # the literal is loaded into a register; remember the address
            pending.append((m.group(2), m.group(1)))
            continue

        m = CALLX.match(line)
        if m:
            reg = m.group(2)
            # the l32r that loaded the target is the closest one above
            target = None
            for r, addr in reversed(pending):
                if r == reg:
                    target = literal_target.get(addr)
                    break
            if target and current:
                calls[current].add(target)
            pending = []
            continue

        if re.match(r"^\s*[0-9a-fA-F]+:\s+[0-9a-f]+\s+\S", line):
            pending = []

    return calls


def collect_calls(build_dir):
    graph = {}
    for root, _dirs, files in os.walk(build_dir):
        for f in files:
            if f.endswith(".o"):
                obj = os.path.join(root, f)
                for caller, callees in parse_calls(obj).items():
                    graph.setdefault(caller, set()).update(callees)
    return graph


def peak(root, frames, graph, memo=None):
    if memo is None:
        memo = {}
    if root in memo:
        return memo[root]
    memo[root] = (0, [])
    own = frames.get(root, 0)
    best = 0
    best_path = []
    for callee in sorted(graph.get(root, ())):
        if callee == root:
            continue
        sub, path = peak(callee, frames, graph, memo)
        if sub > best:
            best = sub
            best_path = path
    memo[root] = (own + best, [root] + best_path)
    return memo[root]


def main():
    build_dir = sys.argv[1]
    roots = sys.argv[2:]
    frames = parse_su(build_dir)
    graph = collect_calls(build_dir)
    # the call graph uses mangled names, the frame sizes use source names
    for n in list(graph):
        d = demangle(n)
        if d != n and d in frames:
            frames[n] = frames[d]
        elif n in frames:
            frames[n] = frames[n]
    for root in roots:
        total, path = peak(root, frames, graph)
        print("%s: %d bytes" % (root, total))
        print("  " + " -> ".join("%s(%d)" % (demangle(p), frames.get(p, 0))
                                for p in path))
        print()

if __name__ == "__main__":
    main()
