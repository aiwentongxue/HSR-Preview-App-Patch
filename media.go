package main

import (
	"fmt"
	"os"
	"strings"
)

const (
	mediaPlugin  = "libgstlibav.dylib"
	videoFixture = "HSRGray.h264"
	videoProbe   = "HSRVideo.exe"
)

// GStreamer scans the entire plugin directory. Keep the single decoder apart
// from executables, graphics libraries and the offline test stream.
func checkMediaDirectory(root string) error {
	dir := join(root, lib, "media")
	if err := folder(dir, false); err != nil {
		return err
	}
	list, err := os.ReadDir(dir)
	if err != nil {
		return err
	}
	if len(list) != 1 || list[0].Name() != mediaPlugin || !list[0].Type().IsRegular() {
		return fmt.Errorf("副本的 H.264 插件目录不符合预期，请检查 %s", dir)
	}
	return nil
}

// Only the StarRail child and the offline diagnostics inherit these settings.
// Isolate both the registry and the search path from ordinary CrossOver apps.
// Preserve the Apple decoders for other codecs and as a fallback.
func mediaEnvironment(env []string, runtime, data string) []string {
	private := join(runtime, lib, "media")
	system := join(runtime, "lib/aarch64/gstreamer-1.0")
	registry := join(data, "gst-arm64-"+build+"-"+version+".bin")
	out := make([]string, 0, len(env)+8)
	for _, v := range env {
		key, _, _ := strings.Cut(v, "=")
		switch key {
		case "GST_PLUGIN_PATH", "GST_PLUGIN_PATH_1_0", "GST_PLUGIN_SYSTEM_PATH", "GST_PLUGIN_SYSTEM_PATH_1_0",
			"GST_REGISTRY", "GST_REGISTRY_1_0", "GST_PLUGIN_FEATURE_RANK", "GST_REGISTRY_UPDATE":
			continue
		}
		out = append(out, v)
	}
	return append(out, "GST_PLUGIN_PATH="+private, "GST_PLUGIN_PATH_1_0="+private,
		"GST_PLUGIN_SYSTEM_PATH="+system, "GST_PLUGIN_SYSTEM_PATH_1_0="+system,
		"GST_REGISTRY="+registry, "GST_REGISTRY_1_0="+registry, "GST_REGISTRY_UPDATE=yes",
		"GST_PLUGIN_FEATURE_RANK=avdec_h264:MAX")
}

func checkVideoTrace(trace string) error {
	// Check the actual factory selection. A plugin file or a rank alone is
	// insufficient, since GStreamer can fall back to VideoToolbox.
	if !strings.Contains(trace, `creating element "avdec_h264"`) || strings.Contains(trace, `creating element "vtdec`) {
		return fmt.Errorf("视频自检未确认 FFmpeg H.264 解码，请检查副本中的 ARM64 媒体插件")
	}
	if !strings.Contains(trace, "changes=23 first=1 ") && !strings.Contains(trace, "changes=23 first=2 ") {
		return fmt.Errorf("视频自检未能在前两个输入帧内输出首帧")
	}
	return nil
}
