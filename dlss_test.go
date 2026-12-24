package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestRendererSwitches(t *testing.T) {
	for _, tc := range []struct{ backend, enabled, metal, overrides string }{
		{"d3dmetal", "1", "1", "dxgi=n;d3d11=n,b"},
		{"d3dmetal", "0", "0", "dxgi=n;d3d11=n,b"},
		{"dxmt", "0", "0", "dxgi=n;d3d11=n,b"},
		{"dxmt", "1", "0", "dxgi=n;d3d11=n,b;nvngx=n"},
	} {
		t.Run(tc.backend+tc.enabled, func(t *testing.T) {
			t.Setenv("D3DM_ENABLE_METALFX", tc.enabled)
			t.Setenv("DXMT_ENABLE_NVEXT", tc.enabled)
			t.Setenv("WINEDLLOVERRIDES", "stale")
			s := session{Backend: tc.backend, TemporalDXMT: tc.backend == "dxmt" && tc.enabled == "1"}
			env := map[string]string{}
			for _, kv := range graphicsEnvironment(s, "3", "1", "0") {
				k, v, _ := strings.Cut(kv, "=")
				env[k] = v
			}
			for k, want := range map[string]string{"WINEDLLOVERRIDES": tc.overrides, "D3DM_ENABLE_METALFX": tc.metal, "DXMT_ENABLE_NVEXT": tc.enabled, "CX_GRAPHICS_BACKEND": tc.backend, "WINEMSYNC": "0", "D3DM_MTL4": "1"} {
				if env[k] != want {
					t.Fatalf("%s: expected %q, got %q", k, want, env[k])
				}
			}
			if os.Getenv("WINEDLLOVERRIDES") != "stale" || os.Getenv("D3DM_ENABLE_METALFX") != tc.enabled {
				t.Error("changed parent environment")
			}
		})
	}
}

func TestExtensionSlotIsOptInAndVerified(t *testing.T) {
	p := fixture(t)
	n := join(p, system32, "nvngx.dll")
	data := []byte("unrelated module")
	ok(t, write(n, data))
	for _, tc := range []struct {
		backend, enabled string
		accept           bool
	}{{"d3dmetal", "1", true}, {"dxmt", "0", true}, {"dxmt", "1", false}} {
		t.Setenv("DXMT_ENABLE_NVEXT", tc.enabled)
		s, e := prepare(p, tc.backend)
		if tc.accept {
			ok(t, e)
			if s.TemporalDXMT {
				t.Fatal("unexpected extension")
			}
			ok(t, s.undo())
		} else {
			fail(t, e)
		}
		ok(t, check(n, sha(data)))
		if !noEntry(s.dir()) {
			t.Fatal("left a pending journal")
		}
	}
}

func TestTemporalCrashBoundaries(t *testing.T) {
	orig := os.Getenv("HSR_TEST_NGX")
	if orig == "" {
		t.Skip("set HSR_TEST_NGX to an unused Preview ARM64 template's nvngx.dll")
	}
	ok(t, check(orig, stockNGX))
	stub, e := read(orig)
	ok(t, e)
	t.Setenv("DXMT_ENABLE_NVEXT", "1")
	for step := 0; step <= 8; step++ {
		p := fixture(t)
		name := join(p, system32, "nvngx.dll")
		ok(t, write(name, stub))
		before, e := os.Stat(name)
		ok(t, e)
		conf, e := getconf(p)
		ok(t, e)
		s := session{Prefix: p, ID: bottleID(conf), PreviewBuild: build, Backend: "dxmt", TemporalDXMT: true}
		if step == 8 {
			s, e = prepare(p, "dxmt")
			ok(t, e)
			if !s.TemporalDXMT || !okLink(name, join(cx, lib, "graphics", "nvngx.dll")) {
				t.Fatal("missing NV extension")
			}
		} else {
			ok(t, jsonFile(s.meta(), s))
			for i, x := range s.slots() {
				if x.keep == "" {
					if step == 7 {
						ok(t, os.Symlink(x.target, x.file))
					}
					continue
				}
				if step >= i*2+1 {
					ok(t, os.Symlink(x.target, x.keep))
				}
				if step >= i*2+2 {
					ok(t, exchange(x.file, x.keep))
				}
			}
		}
		// A settings change must not affect recovery of a previous session.
		t.Setenv("DXMT_ENABLE_NVEXT", "0")
		var restored session
		ok(t, readJSON(s.meta(), &restored))
		ok(t, restored.undo())
		after, e := os.Stat(name)
		ok(t, e)
		if !os.SameFile(before, after) || !noEntry(s.dir()) {
			t.Fatalf("restoration failed at step %d", step)
		}
		for _, x := range s.slots() {
			if x.keep != "" {
				ok(t, check(x.file, x.originalHash))
			} else if !noEntry(x.file) {
				t.Fatal(filepath.Base(x.file))
			}
		}
		t.Setenv("DXMT_ENABLE_NVEXT", "1")
	}
}

func TestIncompleteSessionBlocksUpgrade(t *testing.T) {
	old := support
	support = temp(t)
	t.Cleanup(func() { support = old })
	ok(t, folder(join(support, "Sessions", "not-restored"), true))
	fail(t, canExchange(join(support, copyName)))
}
