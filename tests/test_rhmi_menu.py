#!/usr/bin/env python3
"""Check SpeedCam XML, RHMI handlers and text IDs agree (host-only, no QNX)."""
import importlib.util
import re
import sys
import tempfile
import zipfile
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
    def raw(array_name):
        m = re.search(r'%s\[\]\s*=\s*\{([^}]*)\}' % re.escape(array_name), src, re.S)
        if not m:
            raise AssertionError('menu.hpp: handler array %s missing' % array_name)
        return m.group(1)
    def ids(array_name, pattern):
        return [int(x) for x in re.findall(pattern, raw(array_name))]
    def nums(array_name):
        return [int(x) for x in re.findall(r'\d+', raw(array_name))]
    options = ids('outputs', r'optionControl<(\d+)>')
    output_actions = nums('outputActions')
    changes = ids('callbacks', r'change<(\d+)>')
    callback_actions = nums('callbackActions')
    pref_sets = [(int(a), int(b)) for a, b in re.findall(r'prefSet<(\d+),(\d+)>', raw('prefSets'))]
    filters = re.findall(r'filterToggle<(\d+)>', raw('prefSets'))
    pref_actions = nums('prefSetActions')
    display_sets = [(int(a), int(b)) for a, b in re.findall(r'displaySet<(\d+),(\d+)>', raw('displaySets'))]
    display_actions = nums('displaySetActions')
    assert options == list(range(1, 11)) + [17, 18, 19, 20], options
    assert output_actions == [801 + i for i in range(10)] + [840, 842, 843, 844], output_actions
    assert changes == [0, 4, 5], changes
    assert callback_actions == [300, 304, 305], callback_actions
    assert pref_sets == [(1, 0), (1, 1), (1, 2), (2, 0), (2, 1), (2, 2),
                         (6, 0), (6, 1), (6, 2), (6, 3)], pref_sets
    assert filters == [str(i) for i in range(13)], filters
    assert pref_actions == [1400, 1401, 1402, 1403, 1404, 1405,
                            1406, 1438, 1439, 1440, 1441, 1407,
                            1442, 1443, 1444, 1445, 1446, 1447, 1448,
                            1408, 1409, 1410, 1411], pref_actions
    assert display_sets == ([(11, v) for v in range(3)] +
                            [(12, v) for v in range(3)]), display_sets
    assert display_actions == list(range(1415, 1421)), display_actions
    assert 'testControl' not in src and 'soundTest' not in src and 'display::Request' not in src
    handlers = set(output_actions) | set(pref_actions) | set(display_actions) | set(callback_actions)
    if 'appStop' in src:
        assert 'addHandler(835,stop)' in src or 'addHandler(835, stop)' in src
        handlers.add(835)
    if 'appStart' in src:
        assert 'addHandler(836,start)' in src or 'addHandler(836, start)' in src
        handlers.add(836)
    if 'aboutNoop' in src:
        assert re.search(r'addHandler\(1450\s*,\s*\w+\)', src), 1450
        handlers.add(1450)
    if 'modePriorityToggle' in src:
        assert re.search(r'addHandler\(1412\s*,\s*\w+\)', src), 1412
        handlers.add(1412)
    for action, name in ((837, 'dbBuiltin'), (838, 'dbUpdate'), (839, 'dbDelete')):
        if name in src:
            assert re.search(r'addHandler\(%d\s*,\s*\w+\)' % action, src), action
            handlers.add(action)
    return handlers


def load_build_module():
    spec = importlib.util.spec_from_file_location('speedcam_build', ROOT / 'tools/build/build.py')
    build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build)
    return build


def check_localized_texts(build):
    base = {}
    for line in (ROOT / 'rhmiapp/menu030.txt').read_text('utf8').splitlines():
        if '=' in line:
            k, v = line.split('=', 1)
            if k.strip().isdigit():
                base[int(k)] = v
    for name in ('menu030_en.txt', 'menu030_de.txt'):
        path = ROOT / 'rhmiapp' / name
        assert path.exists(), '%s missing' % name
        text = path.read_text('utf8')
        if name.endswith('_en.txt') or name.endswith('_de.txt'):
            assert not re.search(r'[А-Яа-яЁё]', text), '%s contains Cyrillic text' % name
        values = {}
        for line in text.splitlines():
            if '=' in line:
                k, v = line.split('=', 1)
                if k.strip().isdigit():
                    values[int(k)] = v
        assert set(values) == set(base), '%s text IDs differ: %s' % (name, sorted(set(values) ^ set(base)))
        assert all(v.strip() for v in values.values()), '%s has empty text' % name
    with tempfile.TemporaryDirectory() as tmp:
        db = Path(tmp) / 'texts.zip'
        build.write_texts_db(db, True)
        with zipfile.ZipFile(db) as archive:
            assert set(archive.namelist()) == {'ru.txt', 'de.txt', 'en-UK.txt', 'en-US.txt'}
            ru = archive.read('ru.txt').decode('utf8')
            en = archive.read('en-UK.txt').decode('utf8')
            de = archive.read('de.txt').decode('utf8')
            assert '60=Ближайшие камеры' in ru
            assert '60=Nearest cameras' in en
            assert '60=Nächste Kameras' in de
            assert '1342=Остановить приложение' in ru
            assert '1342=Stop application' in en
            assert '1342=App stoppen' in de
            assert '1343=Запустить приложение' in ru
            assert '1343=Start application' in en
            assert '1343=App starten' in de
            assert '1344=Вернуть встроенную базу' in ru
            assert '1344=Use built-in database' in en
            assert '1344=Eingebaute Datenbank' in de
            assert '1345=Загрузить с USB' in ru
            assert '1345=Load from USB' in en
            assert '1345=Von USB laden' in de
            assert '1346=Удалить базу' in ru
            assert '1346=Delete database' in en
            assert '1346=Datenbank löschen' in de
            assert '1350=Дистанция   Вкл.' in ru
            assert '1350=Distance   On' in en
            assert '1350=Entfernung   Ein' in de
            assert '1351=Дистанция   Выкл.' in ru
            assert '1351=Distance   Off' in en
            assert '1351=Entfernung   Aus' in de
            for removed in (1130, 1161, 1170, 1320, 1330, 1340, 1341, 1352):
                assert ('%d=' % removed) not in ru
                assert ('%d=' % removed) not in en
                assert ('%d=' % removed) not in de
            assert '531=Стационарные' in ru
            assert '532=Средняя скорость' in ru
            assert '533=Пост ДПС' in ru and '536=Мобильные / треноги' in ru
            assert '531=Fixed cameras' in en
            assert '532=Average speed' in en
            assert '533=DPS post' in en and '536=Mobile / tripod' in en
            assert '531=Feste Kameras' in de
            assert '532=Durchschnitt' in de
            assert '533=Polizeiposten' in de and '536=Mobil / Stativ' in de
            assert '530=' not in ru and '530=' not in en and '530=' not in de
            assert '1360=Прокрутка типа 6WB   Выкл.' in ru
            assert '1361=Прокрутка типа 6WB   Вкл.' in ru
            assert '1360=6WB type scroll   Off' in en
            assert '1361=6WB type scroll   On' in en
            assert '1360=6WB-Typ-Scrollen   Aus' in de
            assert '1361=6WB-Typ-Scrollen   Ein' in de
            assert '1002=Режим 6WB   Приоритет' in ru
            assert '1002=6WB mode   Priority' in en
            assert '1369=Тип приборки   Авто' in ru
            assert '1372=Тип приборки   Выкл.' in ru
            assert '1373=Проекция HUD   Авто' in ru
            assert '1376=Проекция HUD   Выкл.' in ru
            assert '1369=Cluster   Auto' in en
            assert '1376=HUD projection   Off' in en
            assert '1369=Kombi   Auto' in de
            assert '1376=HUD-Projektion   Aus' in de


def allowed_images(build):
    assets = {int(p.stem) for p in build.icon_paths()}
    assert 55001 in assets, 'entry icon 55001.png missing'
    required = (set(range(55001, 55015)) | set(range(55020, 55025)) |
                set(range(55030, 55038)) | {55040, 55041, 55042, 55043})
    missing = required - assets
    assert not missing, 'required dynamic icons missing from assets/icons: %s' % sorted(missing)
    with tempfile.TemporaryDirectory() as tmp:
        db = Path(tmp) / 'images.zip'
        build.write_image_db(db)
        with zipfile.ZipFile(db) as archive:
            packed = {int(Path(n).stem) for n in archive.namelist() if n.endswith('.png')}
    assert packed == assets, 'image DB and assets/icons differ: %s' % sorted(packed ^ assets)
    missing_packed = required - packed
    assert not missing_packed, 'required dynamic icons missing from image DB: %s' % sorted(missing_packed)
    return assets


def check_xml(name, texts, handlers, require_handlers, images):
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
            image_id = int(m.get('imageId'))
            assert image_id in images, '%s: image model %d asks for missing image %d' % (name, mid, image_id)
        elif m.tag == 'raBoolModel':
            pass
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
            elif c.tag in ('radiobutton', 'checkbox'):
                a = actions.get(int(c.get('action', -1)))
                assert a is not None and a.tag == 'raAction', '%s: state %d %s %s action %s missing' % (
                    name, st_id, c.tag, c.get('id'), c.get('action'))
                assert m.tag == 'raBoolModel', '%s: %s %s model is not raBoolModel' % (name, c.tag, c.get('id'))
                tm = models.get(int(c.get('textModel', -1)))
                assert tm is not None and tm.tag == 'textIdModel', '%s: %s %s textModel %s missing' % (
                    name, c.tag, c.get('id'), c.get('textModel'))
            elif c.tag == 'label':
                assert m.tag in ('raDataModel', 'raListModel'), '%s: label %s model is not data' % (name, c.get('id'))
                if c.get('action') is not None:
                    assert int(c.get('action')) in actions, '%s: label %s action missing' % (name, c.get('id'))
            elif c.tag == 'image':
                assert m.tag == 'imageIdModel', '%s: state %d image %s model is not an image' % (name, st_id, c.get('id'))
                props = {int(p.get('id')): p.get('value') for p in c.findall('./properties/property')}
                assert props.get(9, '0').isdigit() and int(props.get(9, '0')) > 0, '%s: image %s width missing' % (name, c.get('id'))
                assert props.get(10, '0').isdigit() and int(props.get(10, '0')) > 0, '%s: image %s height missing' % (name, c.get('id'))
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
    build = load_build_module()
    check_localized_texts(build)
    images = allowed_images(build)
    check_xml('SpeedCam.xml', texts, handlers, False, images)
    ids, states, actions, models = check_xml('SpeedCam030.xml', texts, handlers, True, images)
    # Remaining toggle option models reference existing option texts.
    for i in (0, 4, 5):
        m = models.get(400 + i)
        assert m is not None, 'missing option model 400+%d' % i
        base = 500 + 10 * i
        tid = int(m.get('textId'))
        assert tid in texts and base <= tid < base + 3, 'option model %d textId %d' % (400 + i, tid)
    # Sound page shows settings, volume radio options and the saved-choice summary.
    sound_models = {int(c.get('id')): int(c.get('model')) for c in states[15].find('components')}
    assert sound_models.get(605) == 405, sound_models
    assert 607 not in sound_models and 735 not in models and 834 not in actions, sound_models
    assert sound_models.get(906) == 206 and sound_models.get(915) == 222, sound_models
    assert sound_models.get(2008) == 3108 and sound_models.get(2011) == 3111, sound_models
    assert models[222].tag == 'raDataModel', models[222].tag
    menu_src = (ROOT / 'rhmiapp/menu.hpp').read_text('utf8')
    assert 'soundStatusText' in menu_src and 'soundSummary' in menu_src and 'line(222,sound)' in menu_src
    assert 'unsigned page=(tick/20)%6' in menu_src and '"%u/6  %s"' in menu_src
    assert 'cwbFieldGlyph' in menu_src and '6WB поля' in menu_src
    assert 'if(I==0) line(204' in menu_src and 'names[][4]' not in menu_src
    assert 'startWarning' in (ROOT / 'daemon/main.cpp').read_text('utf8')
    # Test pages, test controls and the manual sound test are not part of the app.
    assert 51 not in states and 52 not in states
    removed_actions = set(range(817, 831)) | {832, 833, 834, 841} | set(range(1421, 1438))
    assert not (removed_actions & set(actions)), sorted(removed_actions & set(actions))
    removed_models = (set(range(713, 717)) | set(range(717, 731)) |
                      {732, 733, 734, 735, 742} | set(range(3081, 3098)) |
                      set(range(3121, 3138)))
    assert not (removed_models & set(models)), sorted(removed_models & set(models))
    assert 731 in models and int(models[731].get('textId')) == 1310
    # Diagnostics page has stop/start application actions.
    diag_buttons = {int(c.get('action')): int(c.get('model')) for c in states[17].find('components')
                    if c.tag == 'button'}
    assert diag_buttons.get(835) == 736 and diag_buttons.get(836) == 737, diag_buttons
    assert models[736].tag == 'textIdModel' and int(models[736].get('textId')) == 1342
    assert models[737].tag == 'textIdModel' and int(models[737].get('textId')) == 1343
    assert 'appStop' in menu_src and 'appStart' in menu_src
    # Camera database page: add/update/delete actions, help texts and status.
    db_buttons = {int(c.get('action')): int(c.get('model')) for c in states[16].find('components')
                  if c.tag == 'button'}
    assert db_buttons.get(837) == 738 and db_buttons.get(838) == 739 and db_buttons.get(839) == 740, db_buttons
    for mid, tid in ((738, 1344), (739, 1345), (740, 1346)):
        assert models[mid].tag == 'textIdModel' and int(models[mid].get('textId')) == tid
    db_labels = {int(c.get('id')): int(c.get('model')) for c in states[16].find('components')
                 if c.tag == 'label'}
    assert db_labels.get(916) == 223 and db_labels.get(917) == 224
    assert db_labels.get(918) == 225 and db_labels.get(919) == 226, db_labels
    for mid in range(223, 227):
        assert mid in models and models[mid].tag == 'raDataModel', 'missing DB data model %d' % mid
    assert 'dbBuiltin' in menu_src and 'dbUpdate' in menu_src and 'dbDelete' in menu_src
    assert 'dbStatusText' in menu_src and 'db_command.hpp' in menu_src
    # Clear database update UI: active source, USB file, stages, confirmation and newer-by-date rule.
    for text in ('dbBusy', 'dbConfirmDelete', 'dbProgressText', 'dbFormatSize', 'dbDateOrUnknown',
                 'dbUsbFound', 'dbUsbSize', 'DB_STAGE_COPY', 'DB_STAGE_VALIDATE',
                 'USB: cameras.txt не найден', 'Копирование файла: %u %%',
                 'Нажмите «Удалить базу» ещё раз для подтверждения',
                 'Выбирается более свежая база по дате', 'Готово: активна база %u камер · %s',
                 'При ошибке старая база сохраняется'):
        assert text in menu_src, 'menu.hpp missing database UI text/field: ' + text
    assert 'DB_ACTION_BUILTIN' in menu_src and 'DB_ACTION_UPDATE' in menu_src
    assert 'line(223,dbStatus)' in menu_src and 'line(224,usb)' in menu_src
    # 6WB adaptive layout settings: mode + separate type/distance toggles.
    sixwb_buttons = {int(c.get('action')): int(c.get('model')) for c in states[14].find('components')
                     if c.tag == 'button'}
    assert sixwb_buttons.get(840) == 741, sixwb_buttons
    assert sixwb_buttons.get(842) == 743, sixwb_buttons
    assert sixwb_buttons.get(843) == 744, sixwb_buttons
    assert sixwb_buttons.get(844) == 745, sixwb_buttons
    mode_check = states[14].find("components/checkbox[@id='2012']")
    assert mode_check is not None and mode_check.get('action') == '1412', mode_check
    assert mode_check.get('model') == '3112' and mode_check.get('textModel') == '3072', mode_check
    assert models[3072].tag == 'textIdModel' and int(models[3072].get('textId')) == 1002
    assert 3073 not in models and 3074 not in models and 3113 not in models and 3114 not in models
    assert states[14].find("components/radiobutton[@id='2012']") is None
    assert models[741].tag == 'textIdModel' and int(models[741].get('textId')) == 1350
    assert models[743].tag == 'textIdModel' and int(models[743].get('textId')) == 1360
    assert models[744].tag == 'textIdModel' and int(models[744].get('textId')) == 1369
    assert models[745].tag == 'textIdModel' and int(models[745].get('textId')) == 1376
    assert models[228].tag == 'raDataModel'
    assert 742 not in models and 841 not in actions
    state14 = states[14]
    assert state14.find("components/button[@id='615']").get('action') == '843'
    assert state14.find("components/button[@id='616']").get('action') == '844'
    assert state14.find("components/label[@id='617']").get('model') == '228'
    assert 'optionControl' in menu_src and 'displaySet' in menu_src
    assert 'DistanceOff' in menu_src and 'TypeScroll' in menu_src and 'cwbMode' in menu_src
    assert 'hud_status.hpp' in menu_src and 'syncDisplayRows' in menu_src and 'syncHudStatusLine' in menu_src
    assert 'setProperty(615,3' in menu_src and 'setProperty(616,3' in menu_src and 'setProperty(617,3' in menu_src
    # Filter rows follow the active database's FilterBit mask (and rebuild on update).
    row_match = re.search(r'static const unsigned rows\[13\]=\{([^}]*)\}', menu_src)
    assert row_match, 'syncFilterRows row table missing'
    row_ids = [int(x) for x in re.findall(r'\d+', row_match.group(1))]
    assert row_ids == [2006, 2038, 2039, 2040, 2041, 2007,
                       2042, 2043, 2044, 2045, 2046, 2047, 2048], row_ids
    assert 'syncFilterRows' in menu_src and 'dbTypeMask' in menu_src
    assert 'gpsModeText' in menu_src and 'navSourceText' in menu_src and 'navAccepted' in menu_src
    assert menu_src.count('syncFilterRows();') >= 2
    gps_src = (ROOT / 'rhmiapp/gps.hpp').read_text('utf8')
    assert 'dbTypeMask' in gps_src and '0x53430709' in gps_src
    assert '1369+output.v[display::ClusterType]' in menu_src
    assert '1373+output.v[display::ProjectionProfile]' in menu_src
    assert 'panel off ignored' in menu_src
    # Radio/checkbox settings: distance/threshold/volume/filter and display choices.
    radio_actions = {int(c.get('action')): int(c.get('model')) for st in states.values()
                     for c in st.find('components') if c.tag == 'radiobutton'}
    check_actions = {int(c.get('action')): int(c.get('model')) for st in states.values()
                     for c in st.find('components') if c.tag == 'checkbox'}
    new_check_actions = {1442: 3146, 1443: 3148, 1444: 3150, 1445: 3152,
                         1446: 3154, 1447: 3156, 1448: 3158}
    assert check_actions == {1406: 3106, 1412: 3112, 1438: 3138, 1439: 3139,
                             1440: 3140, 1441: 3141, 1407: 3107, **new_check_actions}, check_actions
    expected_radio_actions = ((set(range(1400, 1421)) - {1413, 1414}) |
                              set(range(1438, 1442))) - set(check_actions)
    assert set(radio_actions) == expected_radio_actions, sorted(radio_actions)
    expected_bool_models = ((set(range(3100, 3121)) - {3113, 3114}) |
                            set(range(3138, 3142)) |
                            set(new_check_actions.values())) - set(check_actions.values())
    assert set(radio_actions.values()) == expected_bool_models, sorted(radio_actions.values())
    radio_texts = {int(c.get('textModel')) for st in states.values()
                   for c in st.find('components') if c.tag in ('radiobutton', 'checkbox')}
    new_text_models = {3147, 3149, 3151, 3153, 3155, 3157, 3159}
    expected_radio_texts = (set(range(3060, 3081)) - {3073, 3074}) | set(range(3142, 3146)) | new_text_models
    assert radio_texts == expected_radio_texts, sorted(radio_texts)
    for mid in sorted(expected_radio_texts):
        assert models[mid].tag == 'textIdModel', 'missing radio text model %d' % mid
    for mid in list(range(3100, 3113)) + list(range(3115, 3121)):
        assert models[mid].tag == 'raBoolModel', 'missing bool model %d' % mid
    for mid in range(3138, 3142):
        assert models[mid].tag == 'raBoolModel', 'missing bool model %d' % mid
    for mid in sorted(new_check_actions.values()):
        assert models[mid].tag == 'raBoolModel', 'missing new bool model %d' % mid
    for mid, tid in zip(sorted(new_text_models), range(1362, 1369)):
        assert int(models[mid].get('textId')) == tid, (mid, tid)
    for mid in range(3121, 3138):
        assert mid not in models, 'removed test bool model %d' % mid
    for mid in range(3081, 3098):
        assert mid not in models, 'removed test text model %d' % mid
    # The filter has six checkboxes; all checked means all cameras.
    assert 'prefSet' in menu_src and 'filterToggle' in menu_src and 'updateModel(unsigned, bool)' in (
        ROOT / 'rhmiapp/SpeedCam.cpp').read_text('utf8')
    # Active settings/page text models remain; removed test and orphan models are gone.
    for mid in list(range(701, 711)) + [731] + list(range(736, 742)) + [743]:
        assert mid in models and models[mid].tag == 'textIdModel', 'missing settings model %d' % mid
    for mid in (6, 7, 8, 9, 215, 700, 711, 712):
        assert mid not in models, 'orphan model %d remains' % mid
    # The live menu pages must stay clean: no decorative status images over list rows.
    for sid in (12, 16):
        page_components = list(states[sid].find('components'))
        assert not [c for c in page_components if c.tag == 'image'], (
            'state %d must not draw status icons over the menu list' % sid)
        assert {int(c.get('id')) for c in page_components}.isdisjoint({952, 953})
    # Radar state: RHMI maps at most 60 components per hmiState. Keep the exact
    # budget: 6 labels, background, 50 markers, selection ring, caption plaque,
    # caption label.
    radar_components = states[11].find('components')
    assert len(list(radar_components)) == 60, len(list(radar_components))
    comp_models = {int(c.get('id')): int(c.get('model')) for c in radar_components}
    assert comp_models[1051] == 3051 and comp_models[1050] == 3050
    assert comp_models[1000] == 3000 and comp_models[1049] == 3049
    assert comp_models[951] == 3052 and comp_models[930] == 227
    # The caption label and plaque use the HMI 49 px line box, not 24 px.
    radar_by_id = {int(c.get('id')): c for c in radar_components}
    for cid in (951, 930):
        props = {int(p.get('id')): p.get('value') for p in radar_by_id[cid].findall('./properties/property')}
        assert props[9] == '190' and props[10] == '49', (cid, props)
    # Full-width settings: RHMI property 24=3 (HMISTATE_TABLETYPE) converts a state
    # to wideHmiState / LT_State_A4A_Wide. The root menu and all settings pages
    # use it; the custom radar view 11 keeps the normal template and its 638x452
    # background.
    def state_props(sid):
        return {int(p.get('id')): p.get('value') for p in states[sid].findall('./properties/property')}
    wide_states = {sid for sid in states if state_props(sid).get(24) == '3'}
    assert wide_states == {10, 12, 13, 14, 15, 16, 17, 18, 19, 50}, sorted(wide_states)
    assert 24 not in state_props(11), state_props(11)
    # About page: one static scrollable list of localized license/credit lines.
    about_components = list(states[18].find('components'))
    about_ids = [int(c.get('id')) for c in about_components]
    about_models = [int(c.get('model')) for c in about_components]
    about_actions = [int(c.get('action', -1)) for c in about_components]
    assert all(c.tag == 'button' for c in about_components)
    assert about_ids == [912, 913, 960, 961, 962, 963, 964, 965, 966, 967, 968], about_ids
    assert about_models == [212, 213, 229, 230, 231, 232, 233, 234, 235, 236, 237], about_models
    assert about_actions == [1450] * 11, about_actions
    for mid, tid in zip(about_models, range(1380, 1391)):
        assert models[mid].tag == 'textIdModel' and int(models[mid].get('textId')) == tid, (mid, tid)
    for lang, path in (('ru', 'menu030.txt'), ('en', 'menu030_en.txt'), ('de', 'menu030_de.txt')):
        about_text = (ROOT / 'rhmiapp' / path).read_text('utf8')
        for tid in range(1380, 1391):
            assert ('%d=' % tid) in about_text, (lang, tid)
        assert 'Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD' in about_text, lang
        assert 'wyzowl/sfx-kit (CC0 1.0)' in about_text, lang
        assert 'OpenSpeedcam / © OpenStreetMap contributors (ODbL 1.0)' in about_text, lang
        assert 'RadarBase' not in about_text and 'st1ng' not in about_text, lang
    assert 'aboutNoop' in menu_src and 'aboutShown' not in menu_src and 'aboutPage' not in menu_src
    assert not (ROOT / 'rhmiapp/about_text.hpp').exists()
    # Main menu order: nearest, motion, settings, database, diagnostics, about.
    menu_buttons = [(int(c.get('action')), int(c.get('model')))
                    for c in states[10].find('components') if c.tag == 'button']
    assert menu_buttons == [(20, 40), (21, 41), (28, 48),
                            (25, 45), (26, 46), (27, 47)], menu_buttons
    # Settings submenu order: warnings, cluster, overlay, sound.
    settings_buttons = [(int(c.get('action')), int(c.get('model')))
                        for c in states[19].find('components') if c.tag == 'button']
    assert settings_buttons == [(22, 42), (23, 43), (831, 731), (24, 44)], settings_buttons
    assert int(models[48].get('textId')) == 68 and texts[68] == 'Настройки'
    assert '68=Settings' in (ROOT / 'rhmiapp/menu030_en.txt').read_text('utf8')
    assert '68=Einstellungen' in (ROOT / 'rhmiapp/menu030_de.txt').read_text('utf8')
    # Warnings page: distance radios are sorted 300 / 500 (default) / 1000.
    warning_radios = [(int(c.get('action')), int(c.get('textModel')))
                      for c in states[13].find('components') if c.tag == 'radiobutton']
    assert warning_radios[:3] == [(1402, 3062), (1400, 3060), (1401, 3061)], warning_radios
    # Overlay page: Size and Opacity radios keep the default in the middle.
    overlay_radios = [(int(c.get('action')), int(c.get('textModel')))
                      for c in states[50].find('components') if c.tag == 'radiobutton']
    assert overlay_radios == [(1416, 3076), (1415, 3075), (1417, 3077),
                              (1419, 3079), (1418, 3078), (1420, 3080)], overlay_radios
    print('test_rhmi_menu: XML, handlers and texts agree (%d actions, %d models, %d states)' %
          (len(actions), len(models), len(states)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
