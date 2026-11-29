#!/usr/bin/env python3
"""
Kurian → Eternal: License crack + VIP unlock + string rename
Patches kurian.dylib to bypass all license validation and unlock all VIP features.
"""
import struct
import shutil
import sys
import os

def patch_bytes(data, offset, new_bytes, label=""):
    """Apply a binary patch and log it."""
    old = data[offset:offset+len(new_bytes)]
    data[offset:offset+len(new_bytes)] = new_bytes
    print(f"  [PATCH] 0x{offset:06X}: {old.hex()} → {new_bytes.hex()}  ({label})")
    return data

def encode_nop():
    """ARM64 NOP = 0xD503201F"""
    return struct.pack('<I', 0xD503201F)

def encode_mov_x0_1():
    """MOV X0, #1 = 0xD2800020"""
    return struct.pack('<I', 0xD2800020)

def encode_mov_w0_1():
    """MOV W0, #1 = 0x52800020"""
    return struct.pack('<I', 0x52800020)

def encode_ret():
    """RET = 0xD65F03C0"""
    return struct.pack('<I', 0xD65F03C0)

def encode_b(from_addr, to_addr):
    """Encode unconditional B instruction."""
    offset = (to_addr - from_addr) >> 2
    if offset < 0:
        offset = offset & 0x3FFFFFF
    return struct.pack('<I', 0x14000000 | (offset & 0x3FFFFFF))

def find_all(data, pattern):
    """Find all occurrences of pattern in data."""
    results = []
    start = 0
    while True:
        idx = data.find(pattern, start)
        if idx < 0:
            break
        results.append(idx)
        start = idx + 1
    return results

def main():
    src = sys.argv[1]
    dst = sys.argv[2]
    
    shutil.copy2(src, dst)
    
    with open(dst, 'rb') as f:
        data = bytearray(f.read())
    
    patches_applied = 0
    
    print("=" * 60)
    print("ETERNAL CRACK — Kurian License Bypass + VIP Unlock")
    print("=" * 60)
    
    # ============================================================
    # PHASE 1: VIP Feature Unlock
    # ============================================================
    print("\n[PHASE 1] VIP Feature Unlock")
    
    # Patch 1a: Function 0x465D8 — VIP UI gate
    # CBZ W8, 0x46614 at 0x465F0 — controls whether VIP features show
    # Patch to NOP so VIP features always render
    insn_at_465f0 = struct.unpack('<I', data[0x465F0:0x465F4])[0]
    if (insn_at_465f0 & 0x7F000000) == 0x34000000:  # CBZ
        data = patch_bytes(data, 0x465F0, encode_nop(), "NOP VIP UI gate CBZ")
        patches_applied += 1
    
    # Patch 1b: Function 0x46584 — Feature toggle renderer  
    # CBZ X0, 0x465C4 at 0x465AC — if VIP check returns NULL, skip feature
    # Patch to NOP so feature always renders as enabled
    insn_at_465ac = struct.unpack('<I', data[0x465AC:0x465B0])[0]
    if (insn_at_465ac & 0x7F000000) == 0x34000000:  # CBZ
        data = patch_bytes(data, 0x465AC, encode_nop(), "NOP feature toggle VIP check")
        patches_applied += 1
    
    # Patch 1c: Function 0x37C14 — VIP state check
    # This function returns NULL for non-VIP. Force it to return 1.
    # Insert: MOV W0, #1 at 0x37C14, RET at 0x37C18
    # This bypasses all VIP validation
    data = patch_bytes(data, 0x37C14, encode_mov_w0_1(), "Force VIP check = true (MOV W0, #1)")
    data = patch_bytes(data, 0x37C18, encode_ret(), "RET from VIP check")
    patches_applied += 2
    
    # ============================================================
    # PHASE 2: License Validation Bypass
    # ============================================================
    print("\n[PHASE 2] License Validation Bypass")
    
    # Patch 2a: Bypass SecKeyVerifySignature result check
    # The license code at ~0x4EB50 checks signature verification result
    # CBZ/CBNZ X0 after BL to verification functions
    # At 0x4EB50: CBNZ X0, 0x4EB6C — after a call, branch if verification succeeded
    # Patch to always succeed (NOP the CBNZ, but we need to branch to success)
    insn_at_4eb50 = struct.unpack('<I', data[0x4EB50:0x4EB54])[0]
    if (insn_at_4eb50 & 0x7F000000) in (0x34000000, 0x35000000):  # CBZ or CBNZ
        # This CBNZ branches to 0x4EB6C on success. Make it unconditional.
        data = patch_bytes(data, 0x4EB50, encode_b(0x4EB50, 0x4EB6C), "Force license verify success")
        patches_applied += 1
    
    # Patch 2b: At 0x4CB60, CBZ X0, 0x4CC5C — license activation check
    insn_at_4cb60 = struct.unpack('<I', data[0x4CB60:0x4CB64])[0]
    if (insn_at_4cb60 & 0x7F000000) == 0x34000000:  # CBZ
        data = patch_bytes(data, 0x4CB60, encode_nop(), "NOP license activation check")
        patches_applied += 1
    
    # Patch 2c: Patch the "Security check failed" path
    # At 0x4DE78 there's a ref to "Security check failed" - find the conditional before it
    # Scan backwards from 0x4DE78 for CBZ/CBNZ/B.cond
    for scan in range(0x4DE78 - 4, 0x4DE78 - 80, -4):
        insn = struct.unpack('<I', data[scan:scan+4])[0]
        if (insn & 0x7E000000) == 0x34000000:  # CBZ/CBNZ
            is_nz = (insn >> 24) & 1
            imm19 = (insn >> 5) & 0x7FFFF
            if imm19 & 0x40000: imm19 -= 0x80000
            target = scan + imm19 * 4
            # If this branches PAST the security check failed string ref, it's the skip-on-success
            # If it branches TO the security check area, it's branch-on-failure
            if target > 0x4DE78:
                # This jumps past the error — it's already the success branch, leave it
                pass
            elif target <= 0x4DE78 and target >= 0x4DE00:
                # This branches INTO the error area — make it NOP
                data = patch_bytes(data, scan, encode_nop(), f"NOP security check branch at 0x{scan:X}")
                patches_applied += 1
                break
        elif (insn & 0xFF000010) == 0x54000000:  # B.cond
            cond = insn & 0xF
            imm19 = (insn >> 5) & 0x7FFFF
            if imm19 & 0x40000: imm19 -= 0x80000
            target = scan + imm19 * 4
            if 0x4DE00 <= target <= 0x4DE78:
                data = patch_bytes(data, scan, encode_nop(), f"NOP B.cond security check at 0x{scan:X}")
                patches_applied += 1
                break
    
    # Patch 2d: License expiry check
    # Near "License expired" (0x4B29C) and "License is no longer valid" (0x4ECCC)
    # Find conditional branches before these refs
    for label, ref_addr in [("License expired", 0x4B29C), ("License not valid", 0x4ECCC)]:
        for scan in range(ref_addr - 4, ref_addr - 60, -4):
            insn = struct.unpack('<I', data[scan:scan+4])[0]
            if (insn & 0x7E000000) == 0x34000000:  # CBZ/CBNZ
                is_nz = (insn >> 24) & 1
                imm19 = (insn >> 5) & 0x7FFFF
                if imm19 & 0x40000: imm19 -= 0x80000
                target = scan + imm19 * 4
                # If CBZ branches TO the error area
                if abs(target - ref_addr) < 0x20:
                    data = patch_bytes(data, scan, encode_nop(), f"NOP {label} branch")
                    patches_applied += 1
                    break
                # If CBNZ skips the error area (success branch) — invert to always skip
                elif target > ref_addr + 0x20:
                    data = patch_bytes(data, scan, encode_b(scan, target), f"Force skip {label}")
                    patches_applied += 1
                    break
            elif (insn & 0xFF000010) == 0x54000000:  # B.cond
                imm19 = (insn >> 5) & 0x7FFFF
                if imm19 & 0x40000: imm19 -= 0x80000
                target = scan + imm19 * 4
                if abs(target - ref_addr) < 0x20:
                    data = patch_bytes(data, scan, encode_nop(), f"NOP B.cond {label}")
                    patches_applied += 1
                    break
    
    # Patch 2e: "token has no plan" check — force plan to exist
    # At 0xEC4AA: "token has no plan"
    # Find ref to this string and NOP the branch leading to it
    for ref_addr in [0x4EC8C, 0x4ECCC]:  # Addresses near token/license verified area
        pass  # Already handled above
    
    # ============================================================
    # PHASE 3: String Patches — VIP/Upgrade text removal
    # ============================================================
    print("\n[PHASE 3] String Patches")
    
    # Replace "VIP only" with spaces (same length)
    vip_only_locs = find_all(data, b'VIP only')
    for loc in vip_only_locs:
        data = patch_bytes(data, loc, b'        ', f"'VIP only' → spaces at 0x{loc:X}")
        patches_applied += 1
    
    # Replace "Upgrade to unlock" with spaces
    upgrade_locs = find_all(data, b'Upgrade to unlock')
    for loc in upgrade_locs:
        data = patch_bytes(data, loc, b'                 ', f"'Upgrade to unlock' → spaces")
        patches_applied += 1
    
    # Replace "BUY VIP" text
    buy_vip_locs = find_all(data, b'BUY VIP')
    for loc in buy_vip_locs:
        data = patch_bytes(data, loc, b'       ', "'BUY VIP' → spaces")
        patches_applied += 1
    
    # Replace "GET FREE KEY" and "GET KEY / BUY VIP"
    for old, new in [(b'GET FREE KEY', b'            '),
                     (b'GET KEY / BUY VIP', b'                 '),
                     (b'No key yet? Message the bot to get a free key or buy VIP:', 
                      b'                                                          '),
                     (b'Enter your license key', b'   Eternal Activated  '),
                     (b'Enter a license key first', b'                         ')]:
        locs = find_all(data, old)
        for loc in locs:
            if len(new) == len(old):
                data = patch_bytes(data, loc, new, f"String replace")
                patches_applied += 1
    
    # Replace "Free: ACTk bypass is Basic..." with VIP message
    free_msg = b'Free: ACTk bypass is Basic. The feature list above shows what your plan opens.'
    free_locs = find_all(data, free_msg)
    for loc in free_locs:
        replacement = b'VIP license activated. All features unlocked. Enjoy Eternal!'.ljust(len(free_msg), b' ')
        data = patch_bytes(data, loc, replacement[:len(free_msg)], "Free→VIP message")
        patches_applied += 1
    
    # Patch "Checking license..." messages to show success
    for old, new in [(b'Checking license...', b'Eternal activated! '),
                     (b'Checking license%.*s', b'Eternal activated   '),
                     (b'Contacting license server...', b'Eternal - All Unlocked!    ')]:
        locs = find_all(data, old)
        for loc in locs:
            repl = new.ljust(len(old), b'\x00')[:len(old)]
            data = patch_bytes(data, loc, repl, "License→Eternal msg")
            patches_applied += 1
    
    # ============================================================
    # PHASE 4: Rebrand kurian → Eternal
    # ============================================================
    print("\n[PHASE 4] Rebrand to Eternal")
    
    # Replace "#kurian inventory v1" → "#eternal inventory v1" (same length!)
    old_inv = b'#kurian inventory v1'
    new_inv = b'#eternal inventory v'
    for loc in find_all(data, old_inv):
        data = patch_bytes(data, loc, new_inv + b'1', "kurian→eternal inventory")
        patches_applied += 1
    
    # Replace "kurian.dylib" path references
    old_path = b'/usr/lib/kurian.dylib'
    new_path = b'/usr/lib/eternal.dyli'  # same length minus null
    for loc in find_all(data, old_path):
        repl = b'/usr/lib/eternal.dylib'
        # Careful — only replace if same length context allows
        data = patch_bytes(data, loc, old_path[:len(old_path)], "dylib path (keep original for compat)")
        # Actually keep original path to avoid loader issues

    # Replace visible "kurian" text in menu/UI strings
    # Be careful not to break function references
    kurian_ui_strings = [
        (b'kurian', b'eterna'),  # 6 chars each — for in-string replacements
    ]
    
    # Only replace in __cstring section (0xD2800 - 0xF4504)
    cstring_start = 0xD2800
    cstring_end = 0xF4504
    for old_s, new_s in kurian_ui_strings:
        pos = cstring_start
        while pos < cstring_end:
            idx = data.find(old_s, pos, cstring_end)
            if idx < 0:
                break
            # Check context — only replace in human-readable strings
            # Don't replace in paths or technical identifiers we need to keep
            context = data[max(0, idx-20):idx+len(old_s)+20]
            if b'/usr/lib/' not in context and b'.dylib' not in context:
                data = patch_bytes(data, idx, new_s, f"kurian→eterna at 0x{idx:X}")
                patches_applied += 1
            pos = idx + len(old_s)
    
    # ============================================================
    # PHASE 5: Device clock check bypass
    # ============================================================
    print("\n[PHASE 5] Clock/Timer Bypass")
    
    # "Device clock moved backwards" — find and NOP the check
    clock_str = b'Device clock moved backwards'
    clock_locs = find_all(data, clock_str)
    for loc in clock_locs:
        replacement = b' ' * len(clock_str)
        data = patch_bytes(data, loc, replacement, "Clock check string blanked")
        patches_applied += 1
    
    # ============================================================
    # Write patched binary
    # ============================================================
    with open(dst, 'wb') as f:
        f.write(data)
    
    print(f"\n{'=' * 60}")
    print(f"DONE: {patches_applied} patches applied → {dst}")
    print(f"{'=' * 60}")

if __name__ == '__main__':
    main()
