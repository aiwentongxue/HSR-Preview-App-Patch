#!/usr/bin/env python3
"""Build clean local distribution artifacts from the already signed utility."""
import hashlib
import os
from pathlib import Path
import plistlib
import re
import time
import shutil
import subprocess
import tempfile
import zipfile

root = Path(__file__).resolve().parent.parent
out = root / "dist"
cache = Path(os.environ.get("HSR_APP_OUTPUT", Path.home() / "Library/Caches/HSR-Preview-App-Patch/Build"))
app = cache / "星穹铁道 Preview 补丁.app"
helper = Path("Contents/Helpers/hsr-preview-app-patch")
info = plistlib.loads((root / "src/app/Info.plist").read_bytes())
version = info["CFBundleShortVersionString"]
stem = f"HSR-Preview-App-Patch-v{version}"
content = ("LICENSE", "SOURCE_OFFER.md", "docs/VERIFICATION.md", "README.md", "THIRD_PARTY_NOTICES.md", "go.mod", "go.sum", "launch.pl", ".gitignore",
           "docs/使用说明.txt", "docs/构建与测试.md", "scripts/package.py", "tests/copy_smoke.py")
sources = ("*.go", "checksums/*.sha256", "licenses/*", "scripts/*.zsh", "scripts/*.swift",
           "src/media/*.py", "src/media/*.zsh", "src/media/*.sha256", "tests/media_smoke.py",
           "src/app/*.swift", "src/app/Info.plist", "src/*/build.zsh", "src/*/tests/*.cpp",
           "src/*/src/*.cpp", "src/*/src/*.h", "src/*/src/*.hpp", "src/*/src/*.inc",
           "src/*/src/*.m", "src/*/src/*.mm")
def run(*cmd):
    subprocess.run([str(x) for x in cmd], check=True)
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def verify(p):
    run("/usr/bin/codesign", "--verify", "--deep", "--strict", p)
    if plistlib.loads((p / "Contents/Info.plist").read_bytes()) != info:
        raise ValueError("Info.plist 与工具不匹配")
    if digest(p / helper) != digest(root / "tools" / helper.name):
        raise ValueError("请重新生成工具，内置程序与构建结果不同")
    for k in ("docs/使用说明.txt", "THIRD_PARTY_NOTICES.md"):
        if digest(p / "Contents/Resources" / Path(k).name) != digest(root / k):
            raise ValueError("说明已变化，请重建 App")
    if f"Patch {version} " not in subprocess.check_output([p / helper, "--help"]).decode():
        raise ValueError("版本不一致")
    for x in p.rglob("*"):
        if x.is_symlink() or (x.is_file() and x.suffix.lower() in {".dll", ".exe", ".msu", ".cat", ".png", ".mov", ".log"}):
            raise ValueError(f"意外的包内容 {x.name}")
        if x.is_file() and os.fsencode(str(Path.home()) + "/") in x.read_bytes():
            raise ValueError(f"工具内含本机路径 {x.name}")
def source(zip_path):
    paths = {root / name for name in content}
    for glob in sources:
        paths.update(p for p in root.glob(glob) if not p.name.startswith("."))
    if root / "src/d3dmetal/src/device.inc" not in paths:
        raise ValueError("缺少生成设备接口所需的 device.inc")
    # Include the exact, unmodified release tarballs alongside our build scripts.
    manifest = root / "src/media/sources.sha256"
    bundled = root / "src/media/upstream"
    codec_cache = Path(os.environ.get("HSR_MEDIA_CACHE", bundled if bundled.is_dir() else root/".build/media-sources"))
    upstream = {}
    for line in manifest.read_text().splitlines():
        sha, filename = line.split("  ")
        if not re.fullmatch(r"[a-z0-9-]+[.0-9]+[.]tar[.]xz", filename) or filename in upstream:
            raise ValueError(f"意外的媒体源码文件名 {filename}")
        src = codec_cache / filename
        if src.is_symlink() or not src.is_file() or digest(src) != sha:
            raise ValueError(f"缺少已校验的上游源码 {filename}")
        upstream[filename] = src
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for p in sorted(paths):
            if not p.is_file() or p.is_symlink() or p.resolve() != p or p.stat().st_size > 4_000_000:
                raise ValueError(f"无效的源文件 {p}")
            b = p.read_bytes()
            if b.startswith((b"MZ", b"\xcf\xfa\xed\xfe")) or os.fsencode(str(Path.home()) + "/") in b:
                raise ValueError(f"源文件中发现二进制或本机路径 {p.name}")
            member = zipfile.ZipInfo(f"{stem}/{p.relative_to(root)}", (2026, 12, 1, 0, 0, 0))
            member.create_system = 3
            member.external_attr = (0o100755 if p.suffix in (".zsh", ".py") else 0o100644) << 16
            z.writestr(member, b, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        for name, src in sorted(upstream.items()):
            item = zipfile.ZipInfo(f"{stem}/src/media/upstream/{name}", (2026, 12, 24, 0, 0, 0))
            item.create_system = 3
            item.external_attr = 0o100644 << 16
            z.writestr(item, src.read_bytes(), compress_type=zipfile.ZIP_STORED)
    with zipfile.ZipFile(zip_path) as z:
        if z.testzip() is not None or len(z.namelist()) != len(paths)+len(upstream):
            raise ValueError("源码包不完整")
    print(f"源码包已核验，共 {len(paths)} 个项目文件和 {len(upstream)} 个上游源码包")
def main():
    os.umask(0o022)
    if out.is_symlink():
        raise ValueError("dist 不能是符号链接")
    out.mkdir(exist_ok=True)
    verify(app)
    with tempfile.TemporaryDirectory(prefix="hsr-release-") as work:
        d = Path(work).resolve()
        image = d / (stem + ".dmg")
        code = d / (stem + "-source.zip")
        stage = d / "Files"
        stage.mkdir()
        source(code)
        run("/usr/bin/ditto", "--norsrc", "--noextattr", app, stage / app.name)
        shutil.copyfile(root / "docs/使用说明.txt", stage / "使用说明.txt")
        (stage / "Applications").symlink_to("/Applications")
        verify(stage / app.name)
        run("/usr/bin/hdiutil", "create", "-volname", "星穹铁道 Preview 补丁", "-fs", "HFS+",
            "-srcfolder", stage, "-format", "UDZO", image)
        run("/usr/bin/hdiutil", "verify", image)
        # Keep a mounted filesystem outside all recursive build cleanup paths.
        mount = Path(tempfile.mkdtemp(prefix="hsr-verify-")).resolve()
        dev = None
        try:
            result = subprocess.check_output(["/usr/bin/hdiutil", "attach", "-readonly",
                "-nobrowse", "-noautoopen", "-plist", "-mountpoint", str(mount), str(image)])
            devices = plistlib.loads(result)["system-entities"]
            if not any(x.get("mount-point") == str(mount) for x in devices):
                raise ValueError("挂载路径不符")
            dev = next(x["dev-entry"] for x in devices
                       if re.fullmatch(r"/dev/disk[0-9]+", x.get("dev-entry","")))
            verify(mount / app.name)
            if digest(mount / "使用说明.txt") != digest(root / "docs/使用说明.txt"):
                raise ValueError("磁盘映像说明文件校验失败")
            if os.readlink(mount / "Applications") != "/Applications":
                raise ValueError("应用程序目录链接异常")
        finally:
            if dev is not None:
                for i in range(6):
                    if not mount.is_mount():
                        break
                    if subprocess.run(["/usr/sbin/diskutil", "eject", dev], capture_output=True).returncode == 0:
                        break
                    time.sleep(0.4 * (i+1))
            if mount.is_mount():
                raise RuntimeError(f"映像仍在使用中，请从访达推出 {mount}")
            if mount.exists():
                mount.rmdir()
        sums = d / "SHA256SUMS"
        sums.write_text("".join(f"{digest(x)}  {x.name}\n" for x in (image, code)))
        for x in (image, code, sums):
            if (out / x.name).is_symlink():
                raise ValueError(f"目标不能是符号链接 {x.name}")
            with tempfile.NamedTemporaryFile(dir=out, prefix=".hsr-", delete=False) as tmp:
                tmp.write(x.read_bytes())
            os.chmod(tmp.name, 0o644)
            os.replace(tmp.name, out / x.name)
        subprocess.run(["/usr/bin/shasum", "-a", "256", "-c", "SHA256SUMS"], cwd=out, check=True)
        print(out)
if __name__ == "__main__":
    main()
