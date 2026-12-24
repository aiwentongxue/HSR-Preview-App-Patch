"""Generate SDK headers and limit gst-libav 1.28.4 to the H.264 video decoder."""
from pathlib import Path
import re
import subprocess
import sys

core = Path("gstreamer-1.28.4/gst")
base = Path("gst-plugins-base-1.28.4/gst-libs/gst")
av = Path("gst-libav-1.28.4/ext/libav")
out = Path("include/gst")
out.mkdir(exist_ok=True, parents=True)
for src, dst in [(core/"gstversion.h.in",out/"gstversion.h"),
                 (base/"pbutils/gstpluginsbaseversion.h.in",out/"pbutils/gstpluginsbaseversion.h")]:
    dst.parent.mkdir(exist_ok=True)
    contents = src.read_text()
    for name, value in zip(("MAJOR","MINOR","MICRO","NANO"), ("1","28","4","0")):
        contents = re.sub("@(?:GST|PACKAGE)_VERSION_"+name+"@", value, contents)
    dst.write_text(contents)
config = (core/"gstconfig.h.in").read_text()
config = re.sub(r"^@GST_DISABLE_\w+_DEFINE@$", "", config, flags=re.M)
(out/"gstconfig.h").write_text(re.sub(r"@GST_DISABLE_\w+_DEFINE@", "0", config))

for lib in ("", "audio", "video", "pbutils"):
    headers = core if not lib else base/lib
    dest = out/lib/((lib+"-" if lib else "gst")+"enumtypes.h")
    dest.parent.mkdir(exist_ok=True)
    subprocess.run([sys.argv[1], "--fhead", "#pragma once\n#include <glib-object.h>\nG_BEGIN_DECLS",
                    "--eprod", "GType @enum_name@_get_type (void);\n#define @ENUMPREFIX@_TYPE_@ENUMSHORT@ (@enum_name@_get_type())",
                    "--ftail", "G_END_DECLS", "--output", str(dest),
                    *sorted(map(str, (h for h in headers.glob("*.h") if h.name != "navigation.h")))], check=True)

# Compile only the decoder, its mapping helpers and plugin entry point.
# No demuxer, encoder, protocol, other decoder or encoder option table.
src = (av/"gstav.c").read_text()
src = src[:src.index("int\ngst_ffmpeg_av_find_stream_info")] + src[src.index("#ifndef GST_DISABLE_GST_DEBUG"):]
src = src[:src.index("  /* build global")] + "  gst_ffmpegviddec_register (plugin);\n\n" + src[src.index("  /* Now we can return"):]
src = src.replace("All libav codecs and formats", "H.264 decoder for HSR Preview")
Path("entry.c").write_text(src)

# Avoid FFmpeg frame-thread lookahead while a cutscene is waiting for frame 0.
# Keep slice threading available for streams that have multiple slices.
video = (av/"gstavviddec.c").read_text()
video, changes = re.subn(r"(?m)^(#define DEFAULT_THREAD_TYPE[ \t]+)0$", r"\g<1>FF_THREAD_SLICE", video)
if changes != 1:
    raise SystemExit("Unexpected gst-libav threading defaults")
Path("video.c").write_text(video)
