"""Tiny x86 subset emulator used to smoke-test cc-generated exMZ images.

Only instructions emitted by cc are implemented; it is a test tool, not a VM.
Usage: python emu.py image.exe
Prints the value of eax when the program executes `int 0x20`.
"""

import struct
import sys

BASE = 0x400000
STACK = 0x401000
mem = bytearray(0x20000)
regs = dict(eax=0, ecx=0, edx=0, ebx=0, esp=STACK, ebp=0, esi=0, edi=0)
ZF = SF = OF = False
RN = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"]


def effective(modrm, eip, _):
    mod = modrm >> 6
    rm = modrm & 7
    if mod == 0 and rm == 5:
        return struct.unpack_from("<I", mem, eip - BASE)[0], eip + 4
    base = regs[RN[rm]]
    if mod == 1:
        disp = struct.unpack_from("<b", mem, eip - BASE)[0]
        eip += 1
    elif mod == 2:
        disp = struct.unpack_from("<i", mem, eip - BASE)[0]
        eip += 4
    else:
        disp = 0
    return (base + disp) & 0xFFFFFFFF, eip


def rd8(a):
    return mem[a - BASE]


def rd32(a):
    return struct.unpack_from("<I", mem, a - BASE)[0]


def wr8(a, v):
    mem[a - BASE] = v & 0xFF


def wr32(a, v):
    struct.pack_into("<I", mem, a - BASE, v & 0xFFFFFFFF)


def flags_sub(a, b):
    global ZF, SF, OF
    r = (a - b) & 0xFFFFFFFF
    ZF = r == 0
    SF = bool(r & 0x80000000)
    OF = bool(((a ^ b) & (a ^ r)) & 0x80000000)


def main():
    global ZF, SF, OF
    image = open(sys.argv[1], "rb").read()
    image_size = struct.unpack_from("<I", image, 12)[0]
    entry = struct.unpack_from("<I", image, 24)[0]
    mem[0:image_size] = image[64:64 + image_size]

    eip = BASE + entry
    steps = 0

    while steps < 2000000:
        steps += 1
        op = rd8(eip)
        eip += 1

        if op == 0xCD:
            vector = rd8(eip)
            eip += 1
            if vector == 0x20:
                return regs["eax"]
            if vector == 0x2F:
                number = regs["eax"]
                if number == 17:
                    regs["eax"] = 0x410000
                else:
                    regs["eax"] = 0
            continue

        if 0xB8 <= op <= 0xBF:
            name = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"][op - 0xB8]
            regs[name] = rd32(eip)
            eip += 4
        elif 0x50 <= op <= 0x57:
            name = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"][op - 0x50]
            regs["esp"] -= 4
            wr32(regs["esp"], regs[name])
        elif 0x58 <= op <= 0x5F:
            name = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"][op - 0x58]
            regs[name] = rd32(regs["esp"])
            regs["esp"] += 4
        elif op == 0x55:
            regs["esp"] -= 4
            wr32(regs["esp"], regs["ebp"])
        elif op == 0x5D:
            regs["ebp"] = rd32(regs["esp"])
            regs["esp"] += 4
        elif op == 0x81:
            modrm = rd8(eip)
            eip += 1
            imm = rd32(eip)
            eip += 4
            if modrm == 0xEC:
                regs["esp"] = (regs["esp"] - imm) & 0xFFFFFFFF
            else:
                group = (modrm >> 3) & 7
                name = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"][modrm & 7]
                if group == 0:
                    regs[name] = (regs[name] + imm) & 0xFFFFFFFF
                elif group == 1:
                    regs[name] |= imm
                elif group == 4:
                    regs[name] &= imm
                elif group == 5:
                    regs[name] = (regs[name] - imm) & 0xFFFFFFFF
                elif group == 7:
                    flags_sub(regs[name], imm)
                else:
                    raise Exception("81 group %d" % group)
        elif op == 0x69 and rd8(eip) == 0xC0:
            eip += 1
            regs["eax"] = (regs["eax"] * rd32(eip)) & 0xFFFFFFFF
            eip += 4
        elif op == 0x68:
            regs["esp"] -= 4
            wr32(regs["esp"], rd32(eip))
            eip += 4
        elif op == 0x90:
            pass
        elif op == 0xCC:
            return regs["eax"]
        elif op == 0x83 and rd8(eip) == 0xC4:
            eip += 1
            regs["esp"] += rd8(eip)
            eip += 1
        elif op == 0x89:
            modrm = rd8(eip)
            eip += 1
            if modrm == 0xE5:
                regs["ebp"] = regs["esp"]
            elif modrm == 0xEC:
                regs["esp"] = regs["ebp"]
            elif modrm >> 6 == 3:
                dst = modrm & 7
                src = (modrm >> 3) & 7
                regs[RN[dst]] = regs[RN[src]]
            else:
                src = (modrm >> 3) & 7
                addr = effective(modrm, eip, globals())
                eip = addr[1]
                wr32(addr[0], regs[RN[src]])
        elif op == 0x8B:
            modrm = rd8(eip)
            eip += 1
            if modrm >> 6 == 3:
                dst = (modrm >> 3) & 7
                src = modrm & 7
                regs[RN[dst]] = regs[RN[src]]
            else:
                dst = (modrm >> 3) & 7
                addr = effective(modrm, eip, globals())
                eip = addr[1]
                regs[RN[dst]] = rd32(addr[0])
        elif op == 0x8D and rd8(eip) == 0x85:
            eip += 1
            regs["eax"] = regs["ebp"] + struct.unpack_from("<i", mem, eip - BASE)[0]
            eip += 4
        elif op == 0x05:
            regs["eax"] = (regs["eax"] + rd32(eip)) & 0xFFFFFFFF
            eip += 4
        elif op == 0x01 and rd8(eip) == 0xC8:
            eip += 1
            regs["eax"] = (regs["eax"] + regs["ecx"]) & 0xFFFFFFFF
        elif op == 0x29 and rd8(eip) == 0xC1:
            eip += 1
            regs["ecx"] = (regs["ecx"] - regs["eax"]) & 0xFFFFFFFF
        elif op == 0x39 and rd8(eip) == 0xC1:
            eip += 1
            flags_sub(regs["ecx"], regs["eax"])
        elif op == 0x85 and rd8(eip) == 0xC0:
            eip += 1
            ZF = regs["eax"] == 0
            SF = bool(regs["eax"] & 0x80000000)
        elif op == 0x91:
            regs["eax"], regs["ecx"] = regs["ecx"], regs["eax"]
        elif op == 0x99:
            regs["edx"] = 0xFFFFFFFF if regs["eax"] & 0x80000000 else 0
        elif op == 0xF7 and rd8(eip) == 0xF9:
            eip += 1
            div = regs["ecx"]
            num = regs["edx"] << 32 | regs["eax"]
            if num & (1 << 63):
                num -= 1 << 64
            q = int(num / div)
            regs["eax"], regs["edx"] = q & 0xFFFFFFFF, (num - q * div) & 0xFFFFFFFF
        elif op == 0xF7 and rd8(eip) == 0xD8:
            eip += 1
            regs["eax"] = (-regs["eax"]) & 0xFFFFFFFF
        elif op == 0xC3:
            eip = rd32(regs["esp"])
            regs["esp"] += 4
        elif op == 0xE8:
            rel = struct.unpack_from("<i", mem, eip - BASE)[0]
            eip += 4
            regs["esp"] -= 4
            wr32(regs["esp"], eip)
            eip += rel
        elif op == 0xE9:
            rel = struct.unpack_from("<i", mem, eip - BASE)[0]
            eip += 4 + rel
        elif op == 0x0F:
            op2 = rd8(eip)
            eip += 1
            if op2 == 0x84:
                rel = struct.unpack_from("<i", mem, eip - BASE)[0]
                eip += 4
                if ZF:
                    eip += rel
            elif op2 == 0x85:
                rel = struct.unpack_from("<i", mem, eip - BASE)[0]
                eip += 4
                if not ZF:
                    eip += rel
            elif op2 == 0xAF and rd8(eip) == 0xC1:
                eip += 1
                regs["eax"] = (regs["eax"] * regs["ecx"]) & 0xFFFFFFFF
            elif op2 == 0xB6:
                modrm = rd8(eip)
                eip += 1
                if modrm == 0xC0:
                    regs["eax"] &= 0xFF
                elif modrm == 0x00:
                    regs["eax"] = rd8(regs["eax"])
                elif modrm == 0x85:
                    disp = struct.unpack_from("<i", mem, eip - BASE)[0]
                    eip += 4
                    regs["eax"] = rd8(regs["ebp"] + disp)
                else:
                    raise Exception("0FB6 modrm %02X" % modrm)
            elif 0x90 <= op2 <= 0x9F:
                modrm = rd8(eip)
                eip += 1
                if modrm != 0xC0:
                    raise Exception("setcc modrm")
                cond = {0x94: ZF, 0x95: not ZF, 0x9C: SF != OF,
                        0x9D: SF == OF, 0x9E: ZF or SF != OF,
                        0x9F: not ZF and SF == OF}[op2]
                regs["eax"] = (regs["eax"] & ~0xFF) | (1 if cond else 0)
            else:
                raise Exception("0F %02X" % op2)
        elif op == 0x88 and rd8(eip) == 0x08:
            eip += 1
            wr8(regs["eax"], regs["ecx"] & 0xFF)
        else:
            raise Exception("opcode %02X at %X" % (op, eip - 1))

    raise Exception("step limit")


if __name__ == "__main__":
    sys.exit(main())
