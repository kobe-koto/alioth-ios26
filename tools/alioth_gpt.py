#!/usr/bin/env python3
"""Capture or compare the six Alioth UFS GPTs without writing to the phone."""

import argparse
import difflib
import hashlib
import struct
import subprocess
import sys
import zlib
from pathlib import Path


DISKS = ('sda', 'sdb', 'sdc', 'sdd', 'sde', 'sdf')
BLOCK_SIZE = 4096
HEADER = struct.Struct('<8sIIIIQQQQ16sQIII')


def read_header(raw, current, other):
    signature, revision, size, crc, reserved, here, alternate, first, last, guid, start, count, width, entries_crc = HEADER.unpack_from(raw)
    if signature != b'EFI PART' or revision != 0x10000 or not HEADER.size <= size <= BLOCK_SIZE or reserved:
        raise ValueError('invalid GPT header')
    if zlib.crc32(raw[:16] + bytes(4) + raw[20:size]) != crc:
        raise ValueError('bad GPT header CRC')
    if (here, alternate) != (current, other):
        raise ValueError('incorrect GPT header locations')
    end = max(current, other)
    if (first, last) != (6, end - 5) or first > last or width != 128 or not count:
        raise ValueError('unexpected Alioth GPT geometry')
    blocks = (count * width + BLOCK_SIZE - 1) // BLOCK_SIZE
    lower, upper = (2, first) if current == 1 else (last + 1, end)
    if not lower <= start < start + blocks <= upper:
        raise ValueError('GPT array outside the reserved metadata area')
    return start, blocks, (first, last, guid, count, width, entries_crc)


def fingerprint(disk, sectors, read):
    end = sectors - 1
    primary, backup = read(1, 1), read(end, 1)
    front, front_blocks, metadata = read_header(primary, 1, end)
    back, back_blocks, mirror = read_header(backup, end, 1)
    if metadata != mirror:
        raise ValueError('GPT headers disagree')
    first, last, _, count, width, crc = metadata
    entries = read(front, front_blocks)[:count * width]
    copy = read(back, back_blocks)[:count * width]
    if entries != copy or zlib.crc32(entries) != crc:
        raise ValueError('GPT arrays disagree or CRC is invalid')
    ranges = sorted(struct.unpack_from('<QQ', entries, offset + 32)
                    for offset in range(0, len(entries), width)
                    if entries[offset:offset + 16] != bytes(16))
    minimum = first
    for start, stop in ranges:
        if not minimum <= start <= stop <= last:
            raise ValueError('overlapping or out-of-range GPT entry')
        minimum = stop + 1
    digest = hashlib.sha256(primary + entries + copy + backup).hexdigest()
    return f'{disk} blocks={sectors} arrays={front},{back} used={len(ranges)}/{count} sha256={digest}'


def capture(serial):
    def adb(*args):
        return subprocess.check_output(['adb', '-s', serial, *args], timeout=15)

    def text(command):
        return adb('shell', command).decode('ascii').strip()

    if text('getprop ro.product.device') != 'alioth' or text("su -c 'id -u'") != '0':
        raise ValueError('expected an authorized, rooted alioth')
    slot = text('getprop ro.boot.slot_suffix')
    if slot not in ('_a', '_b') or sorted(text('ls -d /sys/block/sd?').split()) != [f'/sys/block/{disk}' for disk in DISKS]:
        raise ValueError('unexpected boot slot or UFS disk set')
    lines = [f'alioth-gpt-v1 slot={slot} block_size={BLOCK_SIZE}']
    for disk in DISKS:
        base = f'/sys/block/{disk}'
        logical, units = map(int, text(f'cat {base}/queue/logical_block_size {base}/size').split())
        sectors, remainder = divmod(units * 512, BLOCK_SIZE)
        if logical != BLOCK_SIZE or remainder or sectors < 12:
            raise ValueError(f'{disk}: unexpected sector size or capacity')

        def read(start, count):
            command = f'dd if=/dev/block/{disk} bs={BLOCK_SIZE} skip={start} count={count} 2>/dev/null'
            data = adb('exec-out', f"su -c '{command}'")
            if len(data) != count * BLOCK_SIZE:
                raise ValueError(f'invalid read length at LBA {start}')
            return data

        try:
            lines.append(fingerprint(disk, sectors, read))
        except ValueError as error:
            raise ValueError(f'{disk}: {error}') from error
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--serial')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--save', type=Path, help='create a new baseline (never overwrite)')
    mode.add_argument('--check', type=Path, help='compare with a previous baseline')
    args = parser.parse_args()
    if args.save and args.save.exists():
        parser.error(f'already exists: {args.save}')
    expected = args.check.read_text(encoding='ascii') if args.check else None
    serial = args.serial or subprocess.check_output(['adb', 'get-serialno'], text=True, timeout=10).strip()
    actual = capture(serial)
    if args.save:
        with args.save.open('x', encoding='ascii') as output:
            output.write(actual)
    if expected is None:
        print(actual, end='')
    elif expected != actual:
        sys.stderr.writelines(difflib.unified_diff(expected.splitlines(True), actual.splitlines(True), str(args.check), 'live'))
        return 1
    else:
        print('Boot slot and all six primary/backup GPTs match.')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError, struct.error) as error:
        sys.exit(f'GPT capture failed: {error}')
