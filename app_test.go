package main

import (
	"errors"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestPreviewVersionPair(t *testing.T) {
	a := join(temp(t), appName)
	for _, tc := range []struct {
		date, number string
		accept       bool
	}{
		{"20261223", "27.0.0.41531", true},
		{"20261211", "27.0.0.41428", false},
		{"20261223", "27.0.0.41428", false},
		{"20261211", "27.0.0.41531", false},
		{"20261223", "27.0.0.41532", false},
	} {
		p := `<plist version="1.0"><dict><key>CFBundleVersion</key><string>` + tc.number +
			`</string><key>CFBundleShortVersionString</key><string>` + tc.date + `</string></dict></plist>`
		ok(t, write(join(a, "Contents/Info.plist"), []byte(p)))
		if e := previewVersion(a, previewDate, build); (e == nil) != tc.accept {
			t.Fatalf("%s %s: %v", tc.date, tc.number, e)
		}
	}
}

func TestClientChecks(t *testing.T) {
	busy := errors.New("still busy")
	denied := errors.New("tasklist failed")
	for _, tc := range []struct {
		name                       string
		first, probe, last, expect error
		checks                     int
	}{
		{"idle", nil, denied, busy, nil, 1},
		{"background", busy, nil, busy, nil, 2},
		{"transient", busy, denied, nil, nil, 3},
		{"unknown", busy, denied, busy, denied, 3},
	} {
		t.Run(tc.name, func(t *testing.T) {
			count := 0
			got := waitForClients(func(d time.Duration) error {
				count++
				if count == 1 && d == 2500*time.Millisecond {
					return tc.first
				}
				if count == 3 && d == 14*time.Second {
					return tc.last
				}
				t.Fatal("bad wait sequence")
				return busy
			}, func() error {
				count++
				if count != 2 {
					t.Fatal("unexpected inspection")
				}
				return tc.probe
			})
			if got != tc.expect || count != tc.checks {
				t.Fatalf("result=%v checks=%d", got, count)
			}
		})
	}
}
func TestSiblingCannotOverwrite(t *testing.T) {
	dir := temp(t)
	original := join(dir, "Preview with spaces.app")
	ok(t, folder(original, true))
	ok(t, write(join(original, "proof"), []byte("official")))
	dst := copyPath(original)
	if original == dst || filepath.Dir(dst) != dir || strings.ContainsFunc(filepath.Base(dst), func(r rune) bool { return r > 127 }) {
		t.Fatal("need a distinct ASCII sibling")
	}
	stage := join(dir, "stage")
	ok(t, transfer(original, stage, true))
	ok(t, write(join(stage, "proof"), []byte("private change")))
	ok(t, check(join(original, "proof"), sha([]byte("official"))))
	ok(t, os.Symlink(original, dst))
	fail(t, transfer(stage, dst, false))
	fail(t, copyIdentity(dst))
	if !okLink(dst, original) {
		t.Fatal("destination link was touched")
	}
	ok(t, os.Remove(dst))
	ok(t, folder(dst, true))
	ok(t, write(join(dst, "proof"), []byte("unrelated")))
	fail(t, transfer(stage, dst, false))
	ok(t, check(join(dst, "proof"), sha([]byte("unrelated"))))
	ok(t, check(join(original, "proof"), sha([]byte("official"))))
}

func TestGameArguments(t *testing.T) {
	cases := []struct {
		backend string
		args    []string
		want    string
	}{
		{"dxmt", nil, "-force-d3d11 -disable-gpu-skinning"},
		{"d3dmetal", nil, "-force-d3d11"},
		{"dxmt", []string{"-logFile", "path with spaces", "-FORCE-D3D11"}, "-logFile path with spaces -FORCE-D3D11 -disable-gpu-skinning"},
		{"dxmt", []string{"-DISABLE-GPU-SKINNING"}, "-DISABLE-GPU-SKINNING -force-d3d11"},
		{"d3dmetal", []string{"-disable-gpu-skinning"}, "-disable-gpu-skinning -force-d3d11"},
	}
	for _, c := range cases {
		got := gameArguments(c.backend, c.args)
		if strings.Join(got, " ") != c.want {
			t.Fatalf("%s: %q", c.backend, got)
		}
		if len(c.args) > 1 && got[1] != c.args[1] {
			t.Fatalf("argument quoting lost")
		}
	}
}
