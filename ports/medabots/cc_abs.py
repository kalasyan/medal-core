"""Compiles one C file of Meda2ReCore to a wasm32 object, with every GBA data symbol at its fixed address.

The original build links those symbols with a linker script (defsyms.ld); wasm-ld has no such thing, so the external
globals named in the kit's arm_syms.tsv are replaced in LLVM IR by their address before optimising.

usage: cc_abs.py CLANG ARM_SYMS SRC OBJ [clang flags...]
"""
import re
import subprocess
import sys
from pathlib import Path


# Data the port keeps in its own memory (more Medals than the GBA's arrays hold); build.sh checks this list.
OWN = "gCurrentMedalSlot gMedalIconTiles gMedalMedaforceIds gMedalRecords gMedalSpriteGfx gMedals".split()


def load_symbols(path):
    data = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        name, addr, _type, is_data = line.split("\t")
        if is_data == "1":
            data[name] = int(addr, 16)
    # gPortRom_<name>: the game image's own table when the port defines <name> itself
    return data


EXTERN = re.compile(r'^@("?)([\w.$]+)\1 = external .*$', re.M)


def closing(text, at):
    """The index of the parenthesis that closes the one at `at`."""
    depth = 0
    for i in range(at, len(text)):
        depth += (text[i] in "([{") - (text[i] in ")]}")
        if depth == 0:
            return i
    raise ValueError("unbalanced")


def types(params):
    out, depth, start = [], 0, 0
    for i, c in enumerate(params + ","):
        depth += (c in "([{") - (c in ")]}")
        if c == "," and depth == 0:
            part = params[start:i].strip()
            start = i + 1
            if part:
                out.append(part.split()[0])
    return out


FUNC = re.compile(r"^(?:define|declare) .*?@([\w.$]+)\(", re.M)
CALL = re.compile(r"^(.*\bcall [^@%\n]*?)(@[\w.$]+|%[\w.$]+)\(", re.M)


def loose_calls(text):
    """The game calls functions through other types than their own: "()" ones, ints for bytes. ARM does not mind; wasm
    passes "..." arguments in memory and the linker replaces a call of the wrong type by a trap. Here "..." of an
    unprototyped call becomes its real arguments, a mistyped call goes through a pointer the optimiser cannot see
    through, and a function does not trust its caller to have narrowed the small arguments."""
    known, out, at = {}, [], 0
    for m in FUNC.finditer(text):
        known[m.group(1)] = [m.group(0).split("@")[0].split()[-1]] + types(text[m.end():closing(text, m.end() - 1)])
    hidden = set()
    for m in CALL.finditer(text):
        head, callee = m.group(1), m.group(2)
        if " asm " in head:
            continue
        end = closing(text, m.end() - 1)
        plain = head.replace(" (...) ", " ")
        name = callee[1:]
        if callee[0] == "@" and name in known and not name.startswith("llvm."):
            want = known[name]
            if "..." not in want and [plain.split()[-1]] + types(text[m.end():end]) != want:
                hidden.add(name)
                reg = f"%loose.{len(out)}"
                plain = f"  {reg} = load ptr, ptr @loose.{name}\n" + plain
                callee = reg
        if plain != head:
            out.append(text[at:m.start()] + plain + callee)
            at = m.end() - 1
    text = "".join(out) + text[at:]
    text = re.sub(r"^define .*$", lambda m: m.group(0)[:m.group(0).index("@")] +
                  re.sub(r" (zeroext|signext)\b", "", m.group(0)[m.group(0).index("@"):]), text, flags=re.M)
    return text + "".join(f"\n@loose.{n} = linkonce_odr hidden global ptr @{n}" for n in sorted(hidden)) + "\n"


def main():
    clang, syms, src, obj, *flags = sys.argv[1:]
    data = load_symbols(syms)
    ll = Path(obj).with_suffix(".ll")
    subprocess.run([clang, *flags, "-S", "-emit-llvm", "-Xclang", "-disable-llvm-passes", src, "-o", str(ll)], check=True)
    text = ll.read_text(encoding="utf-8")
    table = {}
    for m in EXTERN.finditer(text):
        name = m.group(2)
        key = name[9:] if name.startswith("gPortRom_") else name
        if key in data and name not in OWN:
            table[name] = data[key]
    text = EXTERN.sub(lambda m: "" if m.group(2) in table else m.group(0), text)
    text = re.sub(r"@([A-Za-z_][\w.$]*)",
                  lambda m: f"inttoptr (i32 {table[m.group(1)]} to ptr)" if m.group(1) in table else m.group(0), text)
    text = loose_calls(text)
    # The game's data points at static functions too: listed as used, they keep their body and their arguments.
    local = re.findall(r'^define internal [^@]*@([\w.$]+)\(', text, re.M)
    if local and "@llvm.compiler.used" not in text:
        refs = ", ".join(f"ptr @{n}" for n in local)
        text += f'\n@llvm.compiler.used = appending global [{len(local)} x ptr] [{refs}], section "llvm.metadata"\n'
    ll.write_text(text, encoding="utf-8")
    keep = [f for f in flags if f.startswith(("-O", "--target", "-g", "-f", "-m")) and f != "-femit-all-decls"]
    subprocess.run([clang, *keep, "-w", "-c", str(ll), "-o", obj], check=True)
    ll.unlink()


if __name__ == "__main__":
    main()
