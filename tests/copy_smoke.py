#!/usr/bin/env python3
"""Exercise the shipped installer using a disposable copy of the source."""
import ctypes
import hashlib
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile

project = Path(__file__).resolve().parents[1]
tool = project / "tools/hsr-preview-app-patch"
source = Path(sys.argv[1] if len(sys.argv)>1 else "/Applications/CrossOver Preview.app").resolve()
name = "CrossOver Preview-HSR.app"
relative = Path("Contents/SharedSupport/CrossOver")
def fingerprint(item):
    return item.stat().st_ino, hashlib.sha256(item.read_bytes()).hexdigest()
def snapshot(app):
    paths = [Path("Contents/Info.plist"),Path("Contents/MacOS/CrossOver Preview"),
             Path("Contents/_CodeSignature/CodeResources"),relative/"bin/wine",
             relative/"lib/dxmt/aarch64-windows/d3d11.dll",
             relative/"lib/wine/aarch64-unix/wine.app/Contents/MacOS/wine"]
    return {str(p):fingerprint(app/p) for p in paths}
def verify(app):
    subprocess.run(["/usr/bin/codesign","--verify","--strict","--deep",app],check=True)
def need(cond,reason):
    if not cond:
        raise RuntimeError(reason)
def main():
    need(source.is_dir() and tool.is_file(), "先构建补丁工具并指定官方原版路径")
    verify(source)
    original = snapshot(source)
    with tempfile.TemporaryDirectory(prefix="hsr-copy-tests-") as temp:
        tmp=Path(temp).resolve()
        src=tmp/"Official Preview.app"
        dest=tmp/name
        home=tmp/"Home"
        home.mkdir()
        env={**os.environ,"HOME":str(home)}
        msu = ["--msu",str(Path(sys.argv[2]).resolve())] if len(sys.argv)>2 else []
        need(ctypes.CDLL(None).clonefile(os.fsencode(source),os.fsencode(src),1)==0, "APFS 克隆失败")
        before=snapshot(src)
        def call(action,*extra,ok=True):
            result=subprocess.run([tool,action,"--app",src,*extra],cwd=tmp,env=env,
                                  capture_output=True,text=True,timeout=240)
            need((result.returncode==0)==ok, result.stdout+result.stderr)
            need(snapshot(src)==before, "原版发生变动")
            return result
        call("status")
        call("upgrade",*msu,ok=False)
        need(not dest.exists(),"检查状态不应产生副本")
        dest.symlink_to(src)
        call("install",*msu,ok=False)
        need(dest.is_symlink() and dest.samefile(src),"同名链接被替换")
        dest.unlink()
        dest.mkdir()
        proof=dest/"untouched"
        proof.write_text("unrelated")
        call("install",*msu,ok=False)
        call("upgrade",*msu,ok=False)
        need(proof.read_text()=="unrelated","覆盖了已有文件")
        proof.unlink()
        dest.rmdir()
        broken=tmp/"corrupt.msu"
        broken.write_bytes(b"invalid")
        call("install","--msu",broken,ok=False)
        need(not dest.exists() and not list(tmp.glob(".hsr-preview-*")),"失败后留下了半成品")
        for label,key in (("1.0.0","HSR_TEST_V100_APP"),("1.1.0","HSR_TEST_V110_APP"),("1.2.0","HSR_TEST_V120_APP"),("1.2.1","HSR_TEST_V121_APP")):
            old=os.environ.get(key)
            if not old:
                continue
            old=Path(old).resolve(strict=True)
            check_old=snapshot(old)
            need(ctypes.CDLL(None).clonefile(os.fsencode(old),os.fsencode(dest),1)==0, "克隆旧副本失败")
            old_inode=dest.stat().st_ino
            need(f"可更新副本 v{label} → " in call("status").stdout,f"未识别 {label}")
            call("install",*msu,ok=False)
            call("upgrade","--msu",broken,ok=False)
            data=home/"Library/Application Support/HSR-Preview-App-Patch"
            pending=data/"Sessions"/"fixture"
            pending.mkdir(parents=True)
            call("upgrade",*msu,ok=False)
            pending.rmdir()
            need(dest.stat().st_ino==old_inode,"升级前更改了原件")
            call("upgrade",*msu)
            copies=list((data/"Backups").glob(f"v{label}-*/CrossOver Preview-HSR.app"))
            need(len(copies)==1 and copies[0].stat().st_ino==old_inode,"未原位保留旧版应用")
            need(not list((data/"Backups").glob("*/.msu-*")),"升级遗留临时文件")
            need(snapshot(old)==check_old,"输入的旧副本发生变化")
            verify(copies[0])
            call("upgrade",*msu,ok=False)
            dest.rename(tmp/f"Upgrade result {label}.app")
            print(f"已验证 {label} 旧副本升级与保留。",flush=True)
        call("install",*msu)
        copy_files=snapshot(dest)
        verify(src)
        verify(dest)
        need(not src.samefile(dest),"未分离副本")
        plist=plistlib.loads((dest/"Contents/Info.plist").read_bytes())
        need(plist["CFBundleIdentifier"]=="io.aiwentongxue.HSRPreview","副本标识不匹配")
        need("CFBundleURLTypes" not in plist and "CFBundleDocumentTypes" not in plist,"副本仍注册默认打开方式")
        need(plist["SUEnableAutomaticChecks"] is False and plist["SUAutomaticallyUpdate"] is False,
             "副本自动更新配置异常")
        need(not (src/relative/"lib/hsr").exists(),"原版包含补丁文件")
        need(fingerprint(dest/relative/"lib/hsr/hsr-run")[1]==fingerprint(tool)[1],"副本组件不一致")
        call("install",*msu)
        call("status")
        need(snapshot(dest)==copy_files,"重复安装覆盖了现有副本")
        call("restore",ok=False)
        damaged=dest/relative/"lib/hsr/graphics/HSRDXMT.dll"
        damaged.write_bytes(b"damaged disposable test fixture")
        call("install",*msu,ok=False)
        call("upgrade",*msu,ok=False)
        need(damaged.read_bytes()==b"damaged disposable test fixture","覆盖了修改过的副本")
        need(not (home/"Library/Application Support/CrossOver/Bottles").exists(),"创建了容器")
    need(snapshot(source)==original,"源应用发生变动")
    verify(source)
    print("通过。原版保持不变，同名冲突与损坏文件均受到保护，独立副本可验证。")
if __name__=="__main__":
    main()
