"""STANDALONE MAIN (18 Dec): Yaesu's STOCK MAIN V01-12 + our own patches only (no SQ9PD code):
  meter cave   FFFF1000  (tools/patch_main_meters.py, ours: ALC/COMP/SWR/PO -> status block 96-99), hook FFF96BB6 BSR.A
  cmd channel  FFFF1040  (cmd_sa.s), hook FFF953AA: stock 'BSR.W FFF95829 ; BRA.B FFF95405' -> 'BRA.A FFFF1040 ; NOP'
  group table  FFFF11E0, amchk FFFF1200, mailbox FFFF1300 (mailbox_sa.s, no SQ9PD BUTTON SETUP write), podet FFFF1500
Same addresses as the SQ9PD-based build, so the DISPLAY side is unchanged. Output: sa_main.bin (512 KB image)."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(HERE))
import importlib.util
_s = importlib.util.spec_from_file_location("pack_sa", os.path.join(os.path.dirname(HERE), "pack_sa.py")); P = importlib.util.module_from_spec(_s); _s.loader.exec_module(P)
P.check_stock()
img = P.main_image(P.rd(P.STOCK_M)); B = 0xFFF80000
rdhex = lambda n: bytes.fromhex(open(os.path.join(HERE, n)).read().strip())
def put(a, data, free=True):
    if free: assert all(b == 0xFF for b in img[a - B:a - B + len(data) + 16]), f"{a:#x} not free in stock MAIN"
    img[a - B:a - B + len(data)] = data
# 1. meter cave (bytes as tools/patch_main_meters.py, cave FFFF1000)
METER = 0xFFFF1000; HOOK_M = 0xFFF96BB6
cave = bytes.fromhex('6E56' '6EEF' '5D060F' 'FBEAA016' '4B6E' 'FBF240200100' '59F505' 'C3E5' '59F509' 'C7E501'
                     '59F506' 'C7E502' '59F508' 'C7E503' '6266' 'D7060F' 'EF61' '6FEF' '6F56' '02')
assert img[HOOK_M - B:HOOK_M - B + 6] == bytes.fromhex('b90962619109'), 'stock bytes at the meter hook differ'
put(METER, cave); img[HOOK_M - B:HOOK_M - B + 6] = bytes([0x05]) + (METER - HOOK_M).to_bytes(3, 'little') + bytes.fromhex('0303')
RTS_AT = METER + len(cave) - 1; assert RTS_AT == 0xFFFF1035 and img[RTS_AT - B] == 0x02
# 2. command channel
CMD, HOOK_C = 0xFFFF1040, 0xFFF953AA
assert img[HOOK_C - B:HOOK_C - B + 5] == bytes.fromhex('397f042e58'), 'stock bytes at the E0 hook differ'
put(CMD, rdhex('cmd_sa.hex')); img[HOOK_C - B:HOOK_C - B + 5] = bytes([0x04]) + (CMD - HOOK_C).to_bytes(3, 'little') + b'\x03'
# 3. group table, amchk, mailbox, podet (as fwbuild/main/patch_main_cmd.py)
put(0xFFFF11E0, bytes([0, 0, 1, 1, 4, 4, 5, 5, 3, 3, 5, 5, 2, 2, 2, 0]))
put(0xFFFF1200, rdhex('amchk.hex')); put(0xFFFF1300, rdhex('mailbox_sa.hex'))
import struct as _st                                     # mailbox indexes 51-56: the settings the soft keys show
put(0xFFFF1600, b"".join(_st.pack("<I", a) for a in (0x9BF8, 0x9BEC, 0x9BF2, 0x9BF1, 0x9BF0, 0x3F078)))
put(0xFFFF1700, rdhex('cfg_sa.hex'))                    # BUTTON SETUP storage (EEPROM 0x7F00) + mailbox index 57
# LANE-SWR begin: SWR SCAN state machine (swr_sa.s; entry table FFFF1900 tick / 1904 e0 / 1908 cmd), clear of cfg_sa's
# growth room (cfg ends FFFF1880) and far below the vector / option area at FFFFFF80+
SWR = 0xFFFF1900; assert 0xFFFF1700 + len(rdhex('cfg_sa.hex')) <= SWR and SWR + len(rdhex('swr_sa.hex')) < 0xFFFFFF00
put(SWR, rdhex('swr_sa.hex'))
assert 0xFFFF1200 + len(rdhex('amchk.hex')) <= 0xFFFF1300
# LANE-SWR end
# 19 Dec: the FIX scope window follows the dial (roll_sa.s, GNU rx-elf-as: asm_gnu.sh): the main loop's 'bsr.a FFFBBD58' -> roll
ROLL, HOOK_R = 0xFFFF2400, 0xFFF94BC3; roll = rdhex('roll_sa.hex')
AUTO, HOOK_L = 0xFFFF2600, 0xFFF9C6AB; auto = rdhex('auto_sa.hex')   # 19 Dec: AUTO LEVEL (auto_sa.s): entry +0 tick (from roll), +4 lvl
assert SWR + len(rdhex('swr_sa.hex')) <= ROLL and ROLL + len(roll) <= AUTO and AUTO + len(auto) < 0xFFFFFF00
assert img[HOOK_L - B:HOOK_L - B + 5] == bytes.fromhex('7100f06622'), 'stock bytes at the LEVEL address routine differ'
put(AUTO, auto); img[HOOK_L - B:HOOK_L - B + 5] = bytes([0x04]) + (AUTO + 4 - HOOK_L).to_bytes(3, 'little') + b'\x03'
assert img[HOOK_R - B:HOOK_R - B + 4] == bytes.fromhex('05957102'), 'stock bytes at the loop hook differ'
put(ROLL, roll); img[HOOK_R - B:HOOK_R - B + 4] = bytes([0x05]) + (ROLL - HOOK_R).to_bytes(3, 'little')
PODET, TAIL = 0xFFFF1500, 0xFFFF1300
pd = bytes.fromhex('FBF2F69A0000 58FF 610F 2012 FBF24B200100 58FF FBE204170000 C3EF'); pd += bytes([0x04]) + (TAIL - (PODET + len(pd))).to_bytes(3, 'little', signed=True)
put(PODET, pd)
img[RTS_AT - B:RTS_AT - B + 4] = bytes([0x04]) + (PODET - RTS_AT).to_bytes(3, 'little')   # meter cave end -> podet -> mailbox
assert CMD + len(rdhex('cmd_sa.hex')) <= 0xFFFF11E0 and 0xFFFF1300 + len(rdhex('mailbox_sa.hex')) <= PODET
out = os.path.join(os.path.dirname(HERE), "sa_main.bin"); open(out, "wb").write(img)
base = P.main_image(P.rd(P.STOCK_M)); d = [i for i in range(0x80000) if base[i] != img[i]]
print(f"stock MAIN + ours: {len(d)} bytes changed -> {out}")
