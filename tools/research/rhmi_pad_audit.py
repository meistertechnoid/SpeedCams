#!/usr/bin/env python3
"""Read-only comparison of ID6 HmiMain3D tag constants and RHMI UI descriptions."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import xml.etree.ElementTree as ET


def tag_values(data):
    """Resolve const char* values in the on-disk ARM ELF32 dynamic symbol table."""
    if data[:6] != b'\x7fELF\x01\x01' or struct.unpack_from('<H', data, 18)[0] != 40:
        raise ValueError('Expected an uncompressed little-endian ARM ELF32')
    start = struct.unpack_from('<I', data, 32)[0]
    size, count = struct.unpack_from('<HH', data, 46)
    if size != 40 or not count or start + count * size > len(data):
        raise ValueError('Missing or invalid section table')
    sections = [struct.unpack_from('<10I', data, start + i * size) for i in range(count)]
    result = {}
    for section in sections:
        if section[1] != 11 or section[9] != 16:  # SHT_DYNSYM
            continue
        strings = sections[section[6]]
        for off in range(section[4], section[4] + section[5], 16):
            name, addr, _, _, _, index = struct.unpack_from('<IIIBBH', data, off)
            pos = strings[4] + name
            if not data.startswith(b'_ZN22CHmiGenStringConstants', pos):
                continue
            symbol = data[pos:data.index(b'\0', pos)]
            if not symbol.endswith((b'TAG_PADVIEWE', b'TAG_MAINMENUENTRYBUTTONE',
                                    b'TAG_ENTRYBUTTONE', b'TAG_WIDGETE')):
                continue
            if not 0 < index < len(sections):
                continue
            src = sections[index]
            if not src[3] <= addr <= src[3] + src[5] - 4:
                continue
            ptr = struct.unpack_from('<I', data, src[4] + addr - src[3])[0]
            for dest in sections:
                if dest[1] == 1 and dest[3] <= ptr < dest[3] + dest[5]:  # PROGBITS
                    at = dest[4] + ptr - dest[3]
                    end = data.find(b'\0', at, min(at + 128, dest[4] + dest[5]))
                    if end > at:
                        result[symbol.split(b'TAG_')[-1][:-1].decode()] = data[at:end].decode('ascii')
                    break
    return result


def inspect_hmi(data):
    markers = ('CAbstractPadView::registerPadView', 'CRhmiPadService',
               'ST_Start_Main_Pads_CDr', 'CPadEntryPoint', 'CHmiCDrPadController',
               'CAbstractPadView::sendVisibilityNotificationEvent')
    return {'sha256': hashlib.sha256(data).hexdigest(), 'tags': tag_values(data),
            'markers': {s: s.encode() in data for s in markers}}


def inspect_xml(data):
    root = ET.fromstring(data)
    return [{'tag': node.tag.split('}')[-1], 'attributes': node.attrib}
            for node in root.iter() if node.tag.split('}')[-1] in
            ('pad', 'mainMenuEntryButton', 'entryButton', 'padMenuEntry')]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', type=Path, nargs='+', help='HmiMain3D ELF or .xml files')
    args = parser.parse_args()
    for path in args.paths:
        inspect = inspect_xml if path.suffix.lower() == '.xml' else inspect_hmi
        try:
            print(json.dumps({str(path): inspect(path.read_bytes())}, ensure_ascii=False))
        except (OSError, ValueError, IndexError, struct.error, ET.ParseError) as error:
            parser.error(f'{path}: {error}')
