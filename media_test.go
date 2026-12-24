package main

import (
	"os"
	"strings"
	"testing"
)

func TestIsolatedMediaEnvironment(t *testing.T) {
	runtime := join(temp(t), "副本 1", "Contents", "SharedSupport", "CrossOver")
	data := join(temp(t), "缓存 1")
	for _, backend := range []string{"dxmt", "d3dmetal"} {
		input := []string{"GST_PLUGIN_FEATURE_RANK=vtdec_hw:MAX", "GST_PLUGIN_PATH=stale", "GST_PLUGIN_PATH_1_0=other", "GST_REGISTRY=shared", "GST_REGISTRY_1_0=old", "GST_PLUGIN_SYSTEM_PATH=/wrong", "GST_PLUGIN_SYSTEM_PATH_1_0=/wrong", "GST_REGISTRY_UPDATE=no", "CX_GRAPHICS_BACKEND=" + backend, "WINEDLLOVERRIDES=dxgi=n;d3d11=n,b", "GST_DEBUG=2"}
		want := strings.Join(input, "\n")
		vars := map[string]string{}
		for _, kv := range mediaEnvironment(input, runtime, data) {
			k, v, _ := strings.Cut(kv, "=")
			if _, exists := vars[k]; exists {
				t.Fatal("duplicate", k)
			}
			vars[k] = v
		}
		if strings.Join(input, "\n") != want || vars["CX_GRAPHICS_BACKEND"] != backend || vars["WINEDLLOVERRIDES"] != "dxgi=n;d3d11=n,b" || vars["GST_DEBUG"] != "2" {
			t.Fatal(vars)
		}
		for _, suffix := range []string{"", "_1_0"} {
			if vars["GST_PLUGIN_PATH"+suffix] != join(runtime, lib, "media") || vars["GST_PLUGIN_SYSTEM_PATH"+suffix] != join(runtime, "lib/aarch64/gstreamer-1.0") || vars["GST_REGISTRY"+suffix] != join(data, "gst-arm64-"+build+"-"+version+".bin") {
				t.Fatal(vars)
			}
		}
		if vars["GST_PLUGIN_FEATURE_RANK"] != "avdec_h264:MAX" || vars["GST_REGISTRY_UPDATE"] != "yes" {
			t.Fatal(vars)
		}
	}
}
func TestPrivateDecoderDirectory(t *testing.T) {
	root := temp(t)
	if checkMediaDirectory(root) == nil {
		t.Fatal("missing plugin")
	}
	if payloadFile(mediaPlugin) != join(lib, "media", mediaPlugin) || payloadFile(videoFixture) != join(lib, "tests", videoFixture) || payloadFile(videoProbe) != join(lib, "tests", videoProbe) {
		t.Fatal("unexpected payload layout")
	}
	plugin := join(root, payloadFile(mediaPlugin))
	ok(t, write(plugin, []byte("test")))
	ok(t, checkMediaDirectory(root))
	extra := join(root, lib, "media", "other.dylib")
	ok(t, write(extra, []byte("unexpected")))
	if checkMediaDirectory(root) == nil {
		t.Fatal("accepted unexpected plugin")
	}
	ok(t, os.Remove(plugin))
	ok(t, os.Rename(extra, join(root, "outside")))
	ok(t, os.Symlink(join(root, "outside"), plugin))
	if checkMediaDirectory(root) == nil {
		t.Fatal("followed symlink")
	}
}
func TestActualDecoderSelection(t *testing.T) {
	const selected = `creating element "avdec_h264"`
	for _, tc := range []struct {
		log   string
		valid bool
	}{
		{selected + " changes=23 first=2 elapsed=210", true},
		{selected + " changes=23 first=1 elapsed=200", true},
		{selected + " changes=23 first=12 elapsed=200", false},
		{selected + ` creating element "vtdec_hw" changes=23 first=2 `, false},
		{"avdec_h264:MAX changes=23 first=2 ", false},
		{"", false},
	} {
		if got := checkVideoTrace(tc.log) == nil; got != tc.valid {
			t.Fatal(tc)
		}
	}
}
