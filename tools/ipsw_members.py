#!/usr/bin/env python3
"""List or range-fetch members from an Apple IPSW ZIP64 archive."""

import argparse
import os
import re
import struct
import sys
import urllib.error
import urllib.request
import zlib


DEFAULT_URL = (
    "https://updates.cdn-apple.com/2026SummerFCS/"
    "c2f9fa07-0acc-4038-99f4-d7a4b1ac9c06/"
    "iPhone18,3_26.6.2_23G90_Restore.ipsw"
)
CHUNK_SIZE = 8 * 1024 * 1024


def request_range(url, start, end, retries=5):
    for attempt in range(retries):
        request = urllib.request.Request(url, headers={"Range": f"bytes={start}-{end}"})
        try:
            with urllib.request.urlopen(request, timeout=120) as response:
                content_range = response.headers.get("Content-Range", "")
                match = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", content_range)
                if response.status != 206 or not match:
                    raise RuntimeError("server did not honor the requested byte range")
                actual_start, actual_end, total = map(int, match.groups())
                if actual_start != start or actual_end != end:
                    raise RuntimeError(f"unexpected Content-Range: {content_range}")
                payload = response.read()
                if len(payload) != end - start + 1:
                    raise RuntimeError("short range response")
                return payload, total
        except (OSError, urllib.error.URLError, RuntimeError) as error:
            if attempt + 1 == retries:
                raise RuntimeError(f"range request failed: {error}") from error
    raise RuntimeError("range request failed")


def remote_size(url):
    request = urllib.request.Request(url, method="HEAD")
    with urllib.request.urlopen(request, timeout=30) as response:
        value = response.headers.get("Content-Length")
    if value is None or not value.isdigit():
        raise RuntimeError("server did not provide a valid Content-Length")
    return int(value)


def zip_directory(url):
    total_size = remote_size(url)
    tail, total = request_range(url, total_size - 65536, total_size - 1)
    if total != total_size:
        raise RuntimeError(f"unexpected IPSW size: {total}")

    record = tail.rfind(b"PK\x06\x06")
    if record < 0 or len(tail) - record < 56:
        raise RuntimeError("ZIP64 end-of-central-directory record not found")
    directory_size, directory_offset = struct.unpack_from("<QQ", tail, record + 40)
    if directory_offset + directory_size > total:
        raise RuntimeError("invalid ZIP central-directory bounds")

    directory, _ = request_range(url, directory_offset, directory_offset + directory_size - 1)
    entries = []
    offset = 0
    while offset + 46 <= len(directory):
        if directory[offset:offset + 4] != b"PK\x01\x02":
            break
        method = struct.unpack_from("<H", directory, offset + 10)[0]
        crc32 = struct.unpack_from("<I", directory, offset + 16)[0]
        compressed, uncompressed = struct.unpack_from("<II", directory, offset + 20)
        name_len, extra_len, comment_len = struct.unpack_from("<HHH", directory, offset + 28)
        local_offset = struct.unpack_from("<I", directory, offset + 42)[0]
        name_start = offset + 46
        extra_start = name_start + name_len
        entry_end = extra_start + extra_len + comment_len
        if entry_end > len(directory):
            raise RuntimeError("truncated ZIP central-directory entry")
        name = directory[name_start:extra_start].decode("utf-8", "replace")
        extra = directory[extra_start:extra_start + extra_len]

        needs_uncompressed = uncompressed == 0xFFFFFFFF
        needs_compressed = compressed == 0xFFFFFFFF
        needs_offset = local_offset == 0xFFFFFFFF
        if needs_uncompressed or needs_compressed or needs_offset:
            extra_offset = 0
            found_zip64 = False
            while extra_offset + 4 <= len(extra):
                field_id, field_len = struct.unpack_from("<HH", extra, extra_offset)
                value_start = extra_offset + 4
                value_end = value_start + field_len
                if value_end > len(extra):
                    raise RuntimeError(f"invalid ZIP extra field for {name}")
                if field_id == 1:
                    cursor = value_start
                    if needs_uncompressed:
                        uncompressed = struct.unpack_from("<Q", extra, cursor)[0]
                        cursor += 8
                    if needs_compressed:
                        compressed = struct.unpack_from("<Q", extra, cursor)[0]
                        cursor += 8
                    if needs_offset:
                        local_offset = struct.unpack_from("<Q", extra, cursor)[0]
                    found_zip64 = True
                    break
                extra_offset = value_end
            if not found_zip64:
                raise RuntimeError(f"ZIP64 size/offset missing for {name}")

        entries.append({
            "name": name,
            "method": method,
            "crc32": crc32,
            "compressed": compressed,
            "uncompressed": uncompressed,
            "offset": local_offset,
        })
        offset = entry_end

    if not entries:
        raise RuntimeError("empty or malformed ZIP central directory")
    return entries


def download_member(url, entry, output):
    if entry["method"] not in (0, 8):
        raise RuntimeError(f"unsupported ZIP compression method {entry['method']}")
    local, _ = request_range(url, entry["offset"], entry["offset"] + 29)
    if local[:4] != b"PK\x03\x04":
        raise RuntimeError("invalid local ZIP header")
    name_len, extra_len = struct.unpack_from("<HH", local, 26)
    data_start = entry["offset"] + 30 + name_len + extra_len
    compressed_size = entry["compressed"]
    expected_size = entry["uncompressed"]
    partial = output + ".part"

    os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    written = 0
    checksum = 0
    if entry["method"] == 0 and os.path.exists(partial):
        written = min(os.path.getsize(partial), compressed_size)
        if written != os.path.getsize(partial):
            written = 0
        if written:
            with open(partial, "rb") as stream:
                for block in iter(lambda: stream.read(CHUNK_SIZE), b""):
                    checksum = zlib.crc32(block, checksum)
    else:
        written = 0
        checksum = 0

    mode = "ab" if entry["method"] == 0 and written else "wb"
    with open(partial, mode) as destination:
        cursor = written if entry["method"] == 0 else 0
        inflater = zlib.decompressobj(-15) if entry["method"] == 8 else None
        while cursor < compressed_size:
            length = min(CHUNK_SIZE, compressed_size - cursor)
            block, _ = request_range(url, data_start + cursor, data_start + cursor + length - 1)
            cursor += length
            if inflater is not None:
                block = inflater.decompress(block)
            destination.write(block)
            written += len(block)
            checksum = zlib.crc32(block, checksum)
        if inflater is not None:
            final = inflater.flush()
            destination.write(final)
            written += len(final)
            checksum = zlib.crc32(final, checksum)

    if written != expected_size:
        raise RuntimeError(f"size mismatch: got {written}, expected {expected_size}")
    if checksum & 0xFFFFFFFF != entry["crc32"]:
        raise RuntimeError("ZIP CRC32 mismatch")
    os.replace(partial, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default=DEFAULT_URL)
    parser.add_argument("--list", metavar="FILTER", nargs="?", const="")
    parser.add_argument("--fetch", nargs=2, metavar=("MEMBER", "OUTPUT"))
    arguments = parser.parse_args()
    if (arguments.list is None) == (arguments.fetch is None):
        parser.error("choose exactly one of --list or --fetch")

    entries = zip_directory(arguments.url)
    if arguments.list is not None:
        needle = arguments.list.lower()
        for entry in entries:
            if needle in entry["name"].lower():
                print(f"{entry['uncompressed']:>12}  method={entry['method']}  {entry['name']}")
        return

    member, output = arguments.fetch
    matches = [entry for entry in entries if entry["name"] == member]
    if len(matches) != 1:
        raise RuntimeError(f"expected one member named {member!r}, found {len(matches)}")
    download_member(arguments.url, matches[0], output)
    print(f"fetched {member}: {matches[0]['uncompressed']} bytes, CRC32 verified")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, struct.error) as error:
        sys.exit(f"ipsw_members.py: {error}")
