#!/usr/bin/env python3
"""Compare ARM H.264 decoders in an isolated Preview bottle. No game files."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

project = Path(__file__).resolve().parents[1]
app = Path(sys.argv[1] if len(sys.argv) > 1 else "/Applications/CrossOver Preview-HSR.app").resolve(strict=True)
runtime = app / "Contents/SharedSupport/CrossOver"
plugin = runtime / "lib/hsr/media/libgstlibav.dylib"
transform = runtime / "lib/hsr/tests/HSRVideo.exe"

def windows(p):
    return "Z:" + str(p).replace("/", "\\")

def run(*cmd, env=None, cwd=None, timeout=180):
    return subprocess.run(list(map(str,cmd)),env=env,cwd=cwd,timeout=timeout,check=True)

def main(base):
    home = base/"Home"
    bottles = home/"Library/Application Support/CrossOver/Bottles"
    bottles.mkdir(parents=True)
    name = "Media-ARM64-QA"
    env = {k:v for k,v in os.environ.items() if not k.startswith(("WINE","CX_","GST_","HSR_"))}
    env.update(HOME=str(home), CX_BOTTLE_PATH=str(bottles), CX_BOTTLE=name, WINEDEBUG="-all")
    reader = base/"reader.exe"
    video = base/"silent.mp4"
    annex = base/"test.h264"
    run("x86_64-w64-mingw32-g++", "-std=c++17","-Wall","-Wextra","-Werror","-O2","-static",
        "-municode","-s","-Wl,--no-insert-timestamp",project/"src/media/tests/reader.cpp",
        "-o",reader,"-lmfplat","-lmfreadwrite","-lmfuuid","-lole32","-luuid")
    run("ffmpeg","-nostdin","-v","error","-f","lavfi","-i","testsrc2=size=2560x1440:rate=30",
        "-an","-c:v","libx264","-pix_fmt","yuv420p","-profile:v","high","-level:v","5.0",
        "-preset","veryfast","-crf","20","-g","60","-bf","0","-threads","6","-x264-params",
        "aud=1:repeat-headers=1","-frames:v","945","-movflags","+faststart",video)
    run("ffmpeg","-nostdin","-v","error","-i",video,"-map","0:v","-c:v","copy","-bsf:v",
        "h264_mp4toannexb","-f","h264",annex)
    run(runtime/"bin/cxbottle","--bottle",name,"--create","--template","win10_64","--winearch","arm64",
        "--param","EnvironmentVariables:CX_X86_EMULATOR=crossarch",
        "--param","EnvironmentVariables:CX_GRAPHICS_BACKEND=d3dmetal",env=env,cwd=base)
    sysdll=bottles/name/"drive_c/windows/system32/winegstreamer.dll"
    if sysdll.read_bytes() != (runtime/"lib/wine/aarch64-windows/winegstreamer.dll").read_bytes():
        raise RuntimeError("Unexpected Wine architecture")
    env.update(GST_DEBUG="1,GST_ELEMENT_FACTORY:4",GST_DEBUG_NO_COLOR="1",WINEMSYNC="0")
    registry=base/"hsr.bin"
    def measure(patched,exe,stream,fmt):
        mode="patched" if patched else "stock"
        runenv=dict(env,GST_REGISTRY_1_0=str(registry if patched else base/"stock.bin"))
        if patched:
            runenv.update(GST_PLUGIN_PATH_1_0=str(plugin.parent),GST_PLUGIN_FEATURE_RANK="avdec_h264:MAX",
                          GST_PLUGIN_SYSTEM_PATH_1_0=str(runtime/"lib/aarch64/gstreamer-1.0"))
        cmd=[runtime/"bin/wine","--bottle",name,"--no-gui","--",exe,windows(stream),"2560","1440","945",fmt]
        result=subprocess.run(cmd,cwd=base,env=runenv,timeout=120,stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT,text=True,errors="replace")
        log=result.stdout
        decoder="avdec_h264" if patched else "vtdec_hw"
        print(mode,exe.name,fmt,decoder,"return",result.returncode,flush=True)
        print("\n".join(line for line in log.splitlines() if line.startswith(("MFT inputs","video=","first_frame"))),flush=True)
        if f'creating element "{decoder}"' not in log or (patched and 'creating element "vtdec' in log):
            raise RuntimeError("Unexpected decoder: "+log[-700:])
        if not patched:
            # A repeated frame in the baseline is recorded, never assumed.
            if result.returncode not in (0,10) or "inputs=945 outputs=945" not in log:
                raise RuntimeError("Invalid baseline: "+log[-700:])
            return
        if exe==transform:
            passed=any(f"inputs=945 outputs=945 changes=944 first={n} " in log for n in (1,2))
        else:
            passed="frames=945 changes=944 eos=1" in log
        if result.returncode or not passed:
            raise RuntimeError(log[-700:])
    try:
        measure(False,transform,annex,"YUY2")
        measure(True,transform,annex,"YUY2")
        if not registry.is_file(): raise RuntimeError("Missing private registry")
        measure(True,reader,video,"NV12")
        measure(True,reader,video,"YUY2")
        measure(True,transform,annex,"YUY2")
        measure(False,transform,annex,"YUY2")
    finally:
        run(runtime/"bin/wineserver-arm64","-w",cwd=base,timeout=45,
            env=dict(env,WINEPREFIX=str(bottles/name)))

if __name__=="__main__":
    run("/usr/bin/codesign","--verify","--deep","--strict",app)
    run("/usr/bin/codesign","--verify","--strict",plugin)
    with tempfile.TemporaryDirectory(prefix="hsr-media-") as tmp:
        main(Path(tmp).resolve())
    print("PASS")
