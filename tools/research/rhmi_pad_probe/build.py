"""Build the emulator-only SpeedCam test bundle into a new directory."""
import argparse
from pathlib import Path
import shutil
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent
RHMI = HERE.parents[2] / "rhmiapp"


def build(out):
    out.mkdir(parents=True, exist_ok=False)
    subprocess.run([
        "qcc", "-Vgcc_ntoarmv7le_gpp", "-O2", "-Wall", "-D_QNX_SOURCE",
        "-march=armv7-a", "-mfpu=vfpv3", "-mfloat-abi=softfp", "-fPIC",
        "-shared", "-Wl,-soname,libSpeedCam.so", "-o", str(out / "libSpeedCam.so"),
        str(HERE / "counter.cpp"), str(RHMI / "lib/libAppFramework.A.so"),
        str(RHMI / "lib/libCoreFramework.A.so"), "-Wl,--allow-shlib-undefined", "-lang-c++"
    ], check=True)
    shutil.copyfile(HERE / "SpeedCam.xml", out / "SpeedCam.xml")
    shutil.copyfile(HERE / "SpeedCam.manifest", out / "SpeedCam.manifest")
    with ZipFile(
        out / "SpeedCam_ALL_Images.zip", "w", ZIP_DEFLATED
    ) as images:
        images.writestr("55001.png", (RHMI.parent / "assets/icons/55001.png").read_bytes())
    with ZipFile(out / "SpeedCam_ALL_Texts.zip", "w", ZIP_DEFLATED) as texts:
        for lang in ("ru", "de", "en-UK", "en-US"):
            labels = f"100000={lang}\n1=SpeedCam\n"
            labels += "".join(f"{100+i}=SpeedCam {i}\n" for i in range(60))
            texts.writestr(lang + ".txt", labels)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_parent", type=Path)
    build(parser.parse_args().output_parent / "SpeedCam")
