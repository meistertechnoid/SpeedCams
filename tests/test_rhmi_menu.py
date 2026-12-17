#!/usr/bin/env python3
"""Check SpeedCam XML, RHMI handlers and text IDs agree (host-only, no QNX)."""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load_menu_texts():
    texts = {}
    for line in (ROOT / 'rhmiapp/menu030.txt').read_text('utf8').splitlines():
        if '=' not in line:
            continue
        k, v = line.split('=', 1)
        if k.strip().isdigit():
            texts[int(k)] = v
    # build.py always adds these labels to every language file.
    texts.setdefault(1, 'SpeedCam')
    texts.setdefault(100000, 'SpeedCam')
    for i in range(60):
        texts.setdefault(100 + i, 'SpeedCam %d' % i)
    return texts


def handlers_from_source():
    src = (ROOT / 'rhmiapp/menu.hpp').read_text('utf8')
    def ids(array_name, pattern):
        m = re.search(r'%s\[\]\s*=\s*\{([^}]*)\}' % re.escape(array_name), src, re.S)
        if not m:
            raise AssertionError('menu.hpp: handler array %s missing' % array_name)
        return [int(x) for x in re.findall(pattern, m.group(1))]
    controls = ids('outputs', r'control<(\d+)>')
    changes = ids('callbacks', r'change<(\d+)>')
    assert controls == list(range(len(controls))), controls
    assert changes == list(range(len(changes))), changes
    assert len(controls) == 31, len(controls)
    assert len(changes) == 7, len(changes)
    return set(800 + i for i in controls) | set(300 + i for i in changes)


def check_xml(name, texts, handlers, require_handlers):
    path = ROOT / 'rhmiapp' / name
    app = ET.parse(path).getroot().find('pluginApp')
    assert app is not None, name
    ids = {}
    def note(kind, el):
        i = int(el.get('id'))
        assert i not in ids, '%s: duplicate id %d (%s and %s)' % (name, i, ids.get(i), kind)
        ids[i] = kind
        return i
    actions = {}
    for el in app.find('actions'):
        if el.tag in ('raAction', 'hmiAction'):
            actions[note(el.tag, el)] = el
    models = {}
    for el in app.find('models'):
        models[note(el.tag, el)] = el
    states = {}
    for st in app.find('hmiStates'):
        states[note('hmiState', st)] = st
        for c in st.find('components'):
            note('%s in state %s' % (c.tag, st.get('id')), c)
    note('entryButton', app.find('entryButton'))
    if app.find('events') is not None:
        for el in app.find('events'):
            note(el.tag, el)
    for aid, a in actions.items():
        if a.tag == 'hmiAction':
            assert int(a.get('target')) in states, '%s: hmiAction %d target %s missing' % (name, aid, a.get('target'))
        elif require_handlers:
            assert aid in handlers, '%s: raAction %d has no menu.hpp handler' % (name, aid)
    text_models = []
    for mid, m in models.items():
        if m.tag == 'textIdModel':
            tid = int(m.get('textId'))
            assert tid in texts, '%s: textIdModel %d asks for missing textId %d' % (name, mid, tid)
            text_models.append(mid)
        elif m.tag in ('raDataModel', 'raListModel'):
            assert m.get('modelType') == 'Richtext', '%s: model %d modelType %s' % (name, mid, m.get('modelType'))
        elif m.tag == 'imageIdModel':
            assert m.get('imageId') == '55001', '%s: image model %d imageId %s' % (name, mid, m.get('imageId'))
        else:
            raise AssertionError('%s: unexpected model %s' % (name, m.tag))
    for st_id, st in states.items():
        for c in st.find('components'):
            m = models.get(int(c.get('model', -1)))
            assert m is not None, '%s: state %d component %s model %s missing' % (name, st_id, c.get('id'), c.get('model'))
            if c.tag == 'button':
                a = actions.get(int(c.get('action', -1)))
                assert a is not None, '%s: state %d button %s action %s missing' % (name, st_id, c.get('id'), c.get('action'))
                assert m.tag == 'textIdModel', '%s: button %s model is not textIdModel' % (name, c.get('id'))
            elif c.tag == 'label':
                assert m.tag in ('raDataModel', 'raListModel'), '%s: label %s model is not data' % (name, c.get('id'))
                if c.get('action') is not None:
                    assert int(c.get('action')) in actions, '%s: label %s action missing' % (name, c.get('id'))
            else:
                raise AssertionError('%s: unknown component %s' % (name, c.tag))
    # Reachability from the entry button.
    entry = app.find('entryButton')
    reach, todo = set(), []
    ea = actions.get(int(entry.get('action')))
    assert ea is not None and ea.tag == 'hmiAction'
    todo.append(int(ea.get('target')))
    while todo:
        sid = todo.pop()
        if sid in reach:
            continue
        reach.add(sid)
        for c in states[sid].find('components'):
            if c.get('action') is None:
                continue
            a = actions[int(c.get('action'))]
            if a.tag == 'hmiAction':
                todo.append(int(a.get('target')))
    assert reach == set(states), '%s: unreachable states %s' % (name, sorted(set(states) - reach))
    if require_handlers:
        xml_ra = set(aid for aid, a in actions.items() if a.tag == 'raAction')
        assert xml_ra == handlers, '%s: XML actions %s != menu.hpp handlers %s' % (name, sorted(xml_ra), sorted(handlers))
    return ids, states, actions, models


def main():
    texts = load_menu_texts()
    handlers = handlers_from_source()
    check_xml('SpeedCam.xml', texts, handlers, False)
    ids, states, actions, models = check_xml('SpeedCam030.xml', texts, handlers, True)
    # Static option models 400..406 must reference existing option texts.
    for i in range(7):
        m = models.get(400 + i)
        assert m is not None, 'missing option model 400+%d' % i
        base = 500 + 10 * i
        tid = int(m.get('textId'))
        assert tid in texts and base <= tid < base + 3, 'option model %d textId %d' % (400 + i, tid)
    # All test/parameter text models 700..733 exist.
    for mid in range(700, 734):
        assert mid in models and models[mid].tag == 'textIdModel', 'missing test model %d' % mid
    print('test_rhmi_menu: XML, handlers and texts agree (%d actions, %d models, %d states)' %
          (len(actions), len(models), len(states)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
