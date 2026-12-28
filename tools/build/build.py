"""Build the SpeedCam bundle."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RHMI = ROOT / "rhmiapp"
DEFAULT_LAYOUT = RHMI / "SpeedCam.pba"


def build_id_files(root=None):
    """Explicit, sorted plugin/daemon sources and runtime resources (no .git/build, no timestamps)."""
    root = Path(root) if root is not None else ROOT
    files = []
    for sub, suffixes in (
        ("rhmiapp", (".cpp", ".hpp", ".txt", ".xml", ".manifest")),
        ("daemon", (".cpp", ".hpp", ".h", ".inc")),
        ("assets/icons", (".png",)),
        ("assets/radarbase", (".txt", ".json", ".md")),
        ("assets/sounds", (".wav",)),
    ):
        base = root / sub
        if not base.exists():
            continue
        for p in base.rglob("*"):
            if not p.is_file():
                continue
            rel = p.relative_to(root)
            if "build" in rel.parts or ".git" in rel.parts:
                continue
            if suffixes and p.suffix.lower() not in suffixes:
                continue
            files.append((rel.as_posix(), p))
    files.sort(key=lambda item: item[0])
    return files


def content_hash(root=None, files=None):
    """Deterministic SHA-256 over sorted relative paths and file contents."""
    h = hashlib.sha256()
    entries = files if files is not None else build_id_files(root)
    for rel, path in entries:
        data = Path(path).read_bytes()
        h.update(rel.encode("utf-8"))
        h.update(b"\0")
        h.update(str(len(data)).encode("ascii"))
        h.update(b"\0")
        h.update(data)
        h.update(b"\0")
    return h.hexdigest()


def build_id(root=None):
    return content_hash(root)


def icon_paths():
    return sorted(p for p in (RHMI.parent / "assets/icons").glob("*.png") if p.stem.isdigit())


def write_image_db(path, icon_paths_override=None):
    icons = icon_paths_override if icon_paths_override is not None else icon_paths()
    with ZipFile(path, "w", ZIP_DEFLATED) as images:
        for icon in icons:
            images.writestr(icon.name, icon.read_bytes())


def menu_text_file(lang):
    if lang == "ru":
        return RHMI / "menu030.txt"
    if lang == "de":
        return RHMI / "menu030_de.txt"
    return RHMI / "menu030_en.txt"


def write_texts_db(path, camera_demo):
    with ZipFile(path, "w", ZIP_DEFLATED) as texts:
        for lang in ("ru", "de", "en-UK", "en-US"):
            labels = f"100000={lang}\n1=SpeedCam\n"
            labels += "".join(f"{100+i}=SpeedCam {i}\n" for i in range(60))
            if camera_demo:
                labels += menu_text_file(lang).read_text('utf8').strip() + '\n'
            texts.writestr(lang + ".txt", labels)


RUNTIME_FILES = (
    "libSpeedCam.so",
    "nbt-speedcamsd",
    "SpeedCam.xml",
    "SpeedCam.manifest",
    "SpeedCam.pba",
    "SpeedCam_ALL_Images.zip",
    "SpeedCam_ALL_Texts.zip",
    "cameras.txt",
    "bell.wav",
)


def write_bundle_info(out, bid, version="0.7.15"):
    """Write BUILD.txt and SHA256SUMS for the single self-contained production folder."""
    out = Path(out)
    lines = []
    for name in RUNTIME_FILES:
        path = out / name
        if path.is_file():
            lines.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {name}")
    (out / "SHA256SUMS").write_text("\n".join(lines) + "\n", encoding="utf8")
    text = (
        f"SpeedCam {version} — единая производственная сборка\n"
        f"Build ID: {bid}\n"
        "Содержимое: плагин, демон, база камер, звук и ресурсы.\n"
        "Для установки на NBT копируйте файлы из этой папки целиком; "
        "libSpeedCam.so и nbt-speedcamsd необходимо обновлять вместе.\n"
        "Файлы: " + ", ".join(RUNTIME_FILES) + "\n"
    )
    (out / "BUILD.txt").write_text(text, encoding="utf8")


def build(out, *, emulator_title=False, camera_demo=False, render_test=False, layout=None, trace=False, mismatch=False, recovery=False, gps=None, build_id_value=None, runtime_bundle=False):
    bid = build_id_value or build_id()
    build_flag = f'-DSC_BUILD_ID="{bid}"'
    flags = ['-DSPEEDCAM_RECOVERY_TEST'] if recovery else []
    flags.append(build_flag)
    if emulator_title:
        import hashlib
        expected = ('dcbbd5110ed1bd62c3ba9c1ad71d4b8881c0fed8116640b49860720639743fcf' if camera_demo
                    else '6fc71fdce7721c7db0fea4670a931752d81772d3adc19b894db017c2685092b4')
        if not layout or hashlib.sha256(layout.read_bytes()).hexdigest() != expected:
            raise ValueError('Missing or incompatible SpeedCam.pba')
        if mismatch and not trace:
            raise ValueError('Mismatch simulation requires the test harness')
        if trace:
            flags.append('-DSPEEDCAM_ABI_TRACE')
        if mismatch:
            flags.append('-DSPEEDCAM_TEST_NO_REGISTRY')
    elif render_test or camera_demo or mismatch or trace:
        raise ValueError('Test mode requires an IDEmu profile')
    out.mkdir(parents=True, exist_ok=True)
    if gps:
        flags.append('-DSC_LIVE')
        if gps=='route': flags.append('-DSC_USB_TEST')
        subprocess.run('qcc -Vgcc_ntoarmv7le_gpp -O2 -Wall -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp -Idaemon/vendor -Idaemon daemon/main.cpp daemon/sound_test.cpp daemon/vendor/cluster/hud_terminal.cpp daemon/vendor/car/gps.cpp daemon/vendor/car/geoid.cpp daemon/cameras/camera_database.cpp daemon/cameras/camera_tracker.cpp daemon/vendor/most/client.cpp daemon/vendor/dsi_client.cpp -lm'.split() +
                       (['-DSC_ROUTE_TEST'] if gps=='route' else []) +
                       [build_flag, '-o',str(out.resolve()/'nbt-speedcamsd')],cwd=RHMI.parent,check=True)
    subprocess.run([
        "qcc", *flags, *(["-DSPEEDCAM_IDEMU_TITLE"] if emulator_title else []),
        *(["-DSPEEDCAM_RENDER_TEST"] if render_test else []),
        *(["-DSPEEDCAM_CAMERA_DEMO"] if camera_demo else []), "-Vgcc_ntoarmv7le_gpp", "-O2", "-Wall", "-D_QNX_SOURCE",
        "-march=armv7-a", "-mfpu=vfpv3", "-mfloat-abi=softfp", "-fPIC",
        "-shared", "-Wl,-soname,libSpeedCam.so", "-o", str(out / "libSpeedCam.so"),
        str(RHMI / "SpeedCam.cpp"), str(RHMI / "lib/libAppFramework.A.so"),
        str(RHMI / "lib/libCoreFramework.A.so"), "-Wl,--allow-shlib-undefined", "-lang-c++"
    ], check=True)
    if render_test:
        subprocess.run([
            "qcc", *flags, "-Vgcc_ntoarmv7le_gpp", "-O2", "-Wall", "-D_QNX_SOURCE",
            "-DSPEEDCAM_RENDER_TEST", "-DSPEEDCAM_CAMERA_DEMO",
            "-march=armv7-a", "-mfpu=vfpv3", "-mfloat-abi=softfp", "-fPIC",
            "-shared", "-Wl,-soname,SpeedCamTile.so", "-o", str(out / "SpeedCamTile.so"),
            str(HERE.parent / "emulator/render_module.cpp"), "-lang-c++"
        ], check=True)
    shutil.copyfile(RHMI / "SpeedCam.xml", out / "SpeedCam.xml")
    if camera_demo:
        shutil.copyfile(RHMI / "SpeedCam030.xml", out / "SpeedCam.xml")
    if emulator_title:
        import xml.etree.ElementTree as ET
        tree = ET.parse(out / "SpeedCam.xml")
        plugin = tree.find('pluginApp')
        plugin.set('insertStateID', '1')
        plugin.set('insertAfterFocusID', '7599')
        plugin.attrib.pop('entryButtonFocusID', None)
        tree.write(out / "SpeedCam.xml", encoding='utf-8')
        shutil.copyfile(layout, out / 'SpeedCam.pba')
    shutil.copyfile(RHMI / "SpeedCam.manifest", out / "SpeedCam.manifest")
    write_image_db(out / "SpeedCam_ALL_Images.zip")
    write_texts_db(out / "SpeedCam_ALL_Texts.zip", camera_demo)
    if runtime_bundle:
        shutil.copyfile(ROOT / "assets/database/cameras.txt", out / "cameras.txt")
        shutil.copyfile(ROOT / "assets/sounds/bell.wav", out / "bell.wav")
        write_bundle_info(out, bid)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_parent", type=Path, nargs="?", default=RHMI.parent / "build")
    parser.add_argument('--auto-layout', type=Path, help='Build a separate QNX runtime-selecting camera bundle from SpeedCam.pba')
    parser.add_argument('--layout', type=Path, default=DEFAULT_LAYOUT, help='Standalone SpeedCam.pba for the production tile')
    parser.add_argument('--dev', action='store_true', help='Build only the simple counter test plugin without UI, daemon or native tile')
    args = parser.parse_args()
    if args.auto_layout:
        dest = args.output_parent / 'SpeedCam-auto' / 'SpeedCam'
        if dest.exists():
            parser.error('Choose a fresh output directory for the auto bundle')
        build(dest, emulator_title=True, camera_demo=True, layout=args.auto_layout)
    elif args.dev:
        build(args.output_parent / "SpeedCam")
    else:
        # Single production bundle: SC_LIVE camera UI + daemon, patched menu entry,
        # standalone SpeedCam.pba, database, sound, BUILD.txt and SHA256SUMS.
        build(args.output_parent / "SpeedCam", emulator_title=True, camera_demo=True,
              layout=args.layout, gps='most', runtime_bundle=True)
