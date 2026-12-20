"""PlatformIO post-build step: merge bootloader, partitions, boot_app0 and the
app into one factory image (flash at 0x0), e.g. for a first flash with
esptool or a web flasher: <build dir>/factory.bin
"""
import os
import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)


def merge(source, target, env):
    build = env.subst("$BUILD_DIR")
    out = os.path.join(build, "factory.bin")
    images = [(off, env.subst(img)) for off, img in env.get("FLASH_EXTRA_IMAGES", [])]
    images.append((env.subst("$ESP32_APP_OFFSET") or "0x10000", os.path.join(build, "firmware.bin")))
    mcu = env.BoardConfig().get("build.mcu", "esp32")
    # esptool ships as a standalone binary in the tool-esptool package.
    pkg = env.PioPlatform().get_package_dir("tool-esptool")
    exe = os.path.join(pkg, "esptool.exe" if os.name == "nt" else "esptool")
    args = [exe, "--chip", mcu, "merge-bin", "-o", out]
    for off, img in images:
        args += [off, img]
    print("merge:", " ".join(args))
    subprocess.run(args, check=True)


env.AddPostAction("$BUILD_DIR/firmware.bin", merge)  # noqa: F821
