"""Build the standalone SpeedCam resource in memory from read-only template bytes."""


# Three-byte varint placeholder replaced by the plugin before loading.
FOCUS_SLOT = 0x1fffff


def tile_record(old, camera_demo=False):
    if len(old) != 1095:
        raise ValueError('Unexpected PBA length')
    if old[7:28] != b'LT_State_ID6L_CDr_Pad':
        raise RuntimeError('Unexpected ID6L template')

    def varint(n):
        if n < 128:
            return bytes([n])
        return bytes([128 | (n & 127)]) + varint(n >> 7)

    icon = b'Title_IconVisible\x12\x02\x08'
    data = old[3:332].replace(icon + b'\x01', icon + b'\x00')
    # A standalone, one-row ID6L label with a single Text binding.
    def field(tag, value):
        return bytes([tag]) + varint(len(value)) + value

    def name(value):
        return field(10, field(18, value))

    binding = field(18, name(b'Text') + field(18, field(18, b'Text')))
    def label(cid, size, baseline):
        direct = cid in (60510,60511)
        columns = field(18,name(b'Text')+field(18,field(18,b'eParam_Text'))) if direct else binding
        settings = b''
        for key, value in [(b'FontSize',size), (b'BaseLineOffset',baseline),
                           (b'LineHeight',360 if direct else baseline+10), (b'MinLines',1), (b'MaxLines',1),
                           (b'TextAlignment',0)]:
            columns += field(18, name(key) + field(18, field(18, b'eParam_'+key if direct else key)))
            encoded = b'\xc8\x03\x04' if not value else field(42, b'\x08' + varint(value))
            settings += field(26, name(key) + field(18, encoded))
        widget=b'LT_Label_ID6L_Pad_1Text'
        if direct:
            widget=b'eWidgetType_Text'
            key=b'Color'
            columns += field(18,name(key)+field(18,field(18,b'eParam_Color')))
            settings += field(26,name(key)+field(26,name(b'COLOR_RED')+field(18,b'\x20\x03')))
        return field(50, name(widget) + b'\x10' + varint(cid)
                     + b'\x42\x02\x08\x00' + field(82, columns) + field(90,field(10,settings)))

    def accent(cid):
        return field(50, name(b'LT_Label_ID6L_Pad_1Row_MainText') + b'\x10' + varint(cid)
                     + b'\x42\x02\x08\x00' + field(82, binding) + b'Z\x02\x0a\x00')

    widgets = accent(60270)
    if camera_demo:
        widgets = (label(60270, 80, 131) + label(60506, 32, 40)
                   + label(60507, 46, 216) + label(60508, 34, 273) + accent(60509)
                   + label(60510,32,40) + label(60511,34,273))
    data += field(74, name(b'Table') + b'\x10\x01\x18\x00' + widgets) + old[764:]
    for j in range(6):
        token = b'\x10' + varint(60268 + j)
        if data.count(token) != 1:
            raise RuntimeError('Unexpected component in pad template')
        data = data.replace(token, b'\x10' + varint(60500 + j))
    # Route both title targets to the SpeedCam entry instead of ConnectedDrive.
    focus = b'\x18' + varint(7902)
    if data.count(focus) != 2:
        raise RuntimeError("Unexpected title focus bindings")
    # Re-encode each enclosing widget and row length as the focus ID grows.
    target = b'\x18' + varint(FOCUS_SLOT)
    for row_size, widget_size in ((293, 272), (109, 84)):
        row_tag = b'J' + varint(row_size)
        widget_tag = b'2' + varint(widget_size)
        start = data.index(row_tag)
        end = start + len(row_tag) + row_size
        row = data[start + len(row_tag):end]
        index = row.index(widget_tag)
        widget = row[index + len(widget_tag):]
        if len(widget) != widget_size or widget.count(focus) != 1:
            raise RuntimeError('Unexpected title widget')
        data = data[:start] + field(74, row[:index] + field(50, widget.replace(focus, target))) + data[end:]
    extra = b'\x0a' + varint(len(data)) + data
    return extra
