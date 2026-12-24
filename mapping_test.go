package main

import (
	"bytes"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func ok(t *testing.T, e error) {
	t.Helper()
	if e != nil {
		t.Fatal(e)
	}
}
func fail(t *testing.T, e error) {
	t.Helper()
	if e == nil {
		t.Fatal("expected rejection")
	}
}
func temp(t *testing.T) string {
	t.Helper()
	p, e := filepath.EvalSymlinks(t.TempDir())
	ok(t, e)
	return p
}

func TestDriveAndDirectory(t *testing.T) {
	p := temp(t)
	ok(t, os.Mkdir(join(p, "dosdevices"), 0700))
	ok(t, os.Symlink("/", join(p, "dosdevices/z:")))
	ok(t, os.Symlink(p, join(p, "dosdevices/q:")))
	file := join(p, "任意 名称", "StarRail.exe")
	ok(t, write(file, []byte("fixture")))
	for _, path := range []string{`Q:\任意 名称\StarRail.exe`, file, windows(file)} {
		a, e := diskPath(p, path)
		ok(t, e)
		if a != file {
			t.Fatalf("%s: %s != %s", path, a, file)
		}
	}
	for _, path := range []string{"", `X:\a\StarRail.exe`, "relative.exe", "~", "./a"} {
		_, e := diskPath(p, path)
		fail(t, e)
	}
	_, e := gamePath(p, file, nil)
	fail(t, e)
}
func TestLauncherScope(t *testing.T) {
	if bytes.Contains(launch, []byte("HSR-CN")) || !bytes.Contains(launch, []byte("StarRail[.]exe")) || !bytes.Contains(launch, []byte(".hsr-preview-patch.json")) {
		t.Fatal("scope")
	}
	ok(t, builtIn())
}
func TestExclusiveOperation(t *testing.T) {
	s := temp(t)
	a, e := lock(s)
	ok(t, e)
	_, e = lock(s)
	fail(t, e)
	ok(t, a.Close())
	b, e := lock(s)
	ok(t, e)
	b.Close()
}
func TestRefuseLinkParent(t *testing.T) {
	z := temp(t)
	d := join(z, "alias")
	ok(t, os.Symlink(z, d))
	fail(t, write(join(d, "sample"), []byte{1}))
	if !noEntry(join(z, "sample")) {
		t.Fatal("followed symlink")
	}
}
func fixture(t *testing.T) string {
	a := os.Getenv("HSR_TEST_APP")
	if a == "" {
		t.Skip("set HSR_TEST_APP to an installed test App for APFS tests")
	}
	previousCX, previousSupport := cx, support
	cx = root(a)
	support = temp(t)
	t.Cleanup(func() { cx = previousCX; support = previousSupport })
	p := join(temp(t), "随意命名的目录 with spaces")
	c := `[Bottle]
"Version" = "` + build + `"
"Preview" = "1"
"WineArch" = "arm64"
"Template" = "win10_64"
"BottleID" = "` + uuid() + `"
[EnvironmentVariables]
"CX_GRAPHICS_BACKEND" = "dxmt"
`
	ok(t, write(join(p, "cxbottle.conf"), []byte(c)))
	ok(t, folder(join(p, "dosdevices"), true))
	ok(t, os.Symlink("/", join(p, "dosdevices/z:")))
	ok(t, folder(filepath.Dir(join(p, system32, catalog)), true))
	for _, f := range []string{"d3d11.dll", "dxgi.dll"} {
		b, e := read(join(cx, "lib/wine/aarch64-windows", f))
		ok(t, e)
		ok(t, write(join(p, system32, f), b))
	}
	return p
}
func TestBothModesAndRestoration(t *testing.T) {
	p := fixture(t)
	for _, mode := range []string{"d3dmetal", "dxmt"} {
		paths := []string{join(p, system32, "d3d11.dll"), join(p, system32, "dxgi.dll")}
		before := map[string]os.FileInfo{}
		for _, f := range paths {
			var e error
			before[f], e = os.Stat(f)
			ok(t, e)
		}
		s, e := prepare(p, mode)
		ok(t, e)
		for _, x := range s.slots() {
			if !okLink(x.file, x.target) {
				t.Fatal(x.file)
			}
		}
		_, e = prepare(p, mode)
		fail(t, e)
		ok(t, s.undo())
		for _, f := range paths {
			after, e := os.Stat(f)
			ok(t, e)
			if !os.SameFile(before[f], after) {
				t.Fatal(f)
			}
		}
		if !noEntry(join(p, system32, catalog)) || !noEntry(s.dir()) {
			t.Fatal("temporary file remains")
		}
	}
}
func TestCrashRecoveryAtEachBoundary(t *testing.T) {
	for stage := 0; stage <= 5; stage++ {
		p := fixture(t)
		c, e := getconf(p)
		ok(t, e)
		s := session{Prefix: p, ID: bottleID(c), PreviewBuild: build, Backend: "dxmt"}
		ok(t, jsonFile(s.meta(), s))
		for i, x := range s.slots() {
			if i == 2 {
				if stage >= 5 {
					ok(t, os.Symlink(x.target, x.file))
				}
				continue
			}
			if stage >= i*2+1 {
				ok(t, os.Symlink(x.target, x.keep))
			}
			if stage >= i*2+2 {
				ok(t, exchange(x.file, x.keep))
			}
		}
		// Reopen exactly the journal on disk after a simulated interruption.
		var r session
		ok(t, readJSON(s.meta(), &r))
		ok(t, r.undo())
		for _, x := range s.slots() {
			if x.keep != "" {
				ok(t, check(x.file, x.originalHash))
			} else if !noEntry(x.file) {
				t.Fatal(x.file)
			}
		}
	}
}
func TestPreviewBuildIsolation(t *testing.T) {
	p := fixture(t)
	config := join(p, "cxbottle.conf")
	conf, e := getconf(p)
	ok(t, e)
	older := strings.Replace(conf, build, previousBuild, 1)
	ok(t, write(config, []byte(older)))
	_, e = prepare(p, "d3dmetal")
	fail(t, e)
	for _, name := range []string{"dxgi.dll", "d3d11.dll"} {
		ok(t, check(join(p, system32, name), manifest("preview")["lib/wine/aarch64-windows/"+name]))
	}
	ok(t, write(config, []byte(conf)))
	s, e := prepare(p, "d3dmetal")
	ok(t, e)
	var recorded session
	ok(t, readJSON(s.meta(), &recorded))
	if recorded.PreviewBuild != build {
		t.Fatal("missing Preview build in recovery journal")
	}
	for _, other := range []string{"", previousBuild, "27.0.0.99999"} {
		mismatch := recorded
		mismatch.PreviewBuild = other
		ok(t, jsonFile(s.meta(), mismatch))
		fail(t, recoverAll())
	}
	ok(t, jsonFile(s.meta(), recorded))
	ok(t, write(config, []byte(older)))
	fail(t, recoverAll())
	for _, x := range s.slots() {
		if !okLink(x.file, x.target) {
			t.Fatalf("wrong-build recovery touched %s", x.file)
		}
		if x.keep != "" {
			ok(t, check(x.keep, x.originalHash))
		}
	}
	ok(t, write(config, []byte(conf)))
	ok(t, recorded.undo())
}

func TestNeverOverwriteForeignFiles(t *testing.T) {
	p := fixture(t)
	file := join(p, system32, "dxgi.dll")
	original, e := read(file)
	ok(t, e)
	ok(t, write(file, []byte("foreign")))
	_, e = prepare(p, "dxmt")
	fail(t, e)
	ok(t, check(file, sha([]byte("foreign"))))
	ok(t, write(file, original))
	cat := join(p, system32, catalog)
	b, e := read(join(cx, lib, "graphics", filepath.Base(catalog)))
	ok(t, e)
	ok(t, write(cat, b))
	s, e := prepare(p, "dxmt")
	ok(t, e)
	if !s.ExistingCatalog {
		t.Fatal("pre-existing catalog not recognized")
	}
	x := s.slots()[1]
	ok(t, os.Remove(x.file))
	ok(t, write(x.file, []byte("changed during session")))
	fail(t, s.undo())
	ok(t, check(x.file, sha([]byte("changed during session"))))
	ok(t, os.Remove(x.file))
	ok(t, os.Symlink(x.target, x.file))
	ok(t, s.undo())
	ok(t, check(cat, catSHA))
	ok(t, write(cat, []byte("foreign")))
	_, e = prepare(p, "dxmt")
	fail(t, e)
	ok(t, check(cat, sha([]byte("foreign"))))
	conf, e := getconf(p)
	ok(t, e)
	fail(t, validateBottle(strings.Replace(conf, "arm64", "win64", 1)))
}

func TestFreshCatalogDirectory(t *testing.T) {
	p := fixture(t)
	t.Setenv("DXMT_ENABLE_NVEXT", "0")
	dir := filepath.Dir(join(p, system32, catalog))
	for _, backend := range []string{"dxmt", "d3dmetal"} {
		for _, state := range []string{"existing", "missing", "interrupted", "extra", "replacement", "symlink"} {
			t.Run(backend+"-"+state, func(t *testing.T) {
				ok(t, folder(dir, true))
				if state != "existing" {
					ok(t, os.Remove(dir))
				}
				if state == "symlink" {
					d := temp(t)
					ok(t, os.Symlink(d, dir))
					_, e := prepare(p, backend)
					fail(t, e)
					if !noEntry(join(d, filepath.Base(catalog))) {
						t.Fatal("followed catalog link")
					}
					ok(t, os.Remove(dir))
					return
				}
				s, e := prepare(p, backend)
				ok(t, e)
				var after session
				ok(t, readJSON(s.meta(), &after))
				if (after.CreatedCatalogDir == nil) != (state == "existing") {
					t.Fatal("wrong origin")
				}
				cat := join(p, system32, catalog)
				switch state {
				case "extra":
					ok(t, write(join(dir, "other.cat"), []byte("keep")))
				case "replacement":
					ok(t, os.Remove(cat))
					ok(t, os.Rename(dir, dir+".moved"))
					ok(t, os.Mkdir(dir, 0700))
				case "interrupted":
					ok(t, os.Remove(cat))
					ok(t, after.removeCatalogDir())
				}
				ok(t, after.undo())
				if !noEntry(cat) || !noEntry(s.dir()) {
					t.Fatal("residual mapping")
				}
				if state == "missing" || state == "interrupted" {
					if !noEntry(dir) {
						t.Fatal("empty test directory remains")
					}
				} else {
					ok(t, folder(dir, false))
					if state == "extra" {
						ok(t, check(join(dir, "other.cat"), sha([]byte("keep"))))
						ok(t, os.Remove(join(dir, "other.cat")))
					}
					if state == "replacement" {
						ok(t, os.Remove(dir+".moved"))
					}
				}
				for _, x := range s.slots() {
					if x.keep != "" {
						ok(t, check(x.file, x.originalHash))
					}
				}
			})
		}
	}
}

func TestBackgroundOnly(t *testing.T) {
	csv := func(n string) []byte { return []byte(`"` + n + `","212","Console","1","0 K"` + "\r\n") }
	a := append(csv("winewrapper.exe"), csv("tasklist.exe")...)
	for _, p := range []string{"services.exe", "winedevice.exe", "MicrosoftEdgeUpdate.exe", "conhost.exe"} {
		a = append(a, csv(p)...)
	}
	ok(t, backgroundOnly(a))
	for _, p := range []string{"another game.exe", "StarRail.exe", "winewrapper.exe", "msedge.exe", "tasklist.exe"} {
		fail(t, backgroundOnly(append(a, csv(p)...)))
	}
	fail(t, backgroundOnly(nil))
	fail(t, backgroundOnly([]byte("invalid name")))
}

func TestPreference(t *testing.T) {
	old := support
	support = temp(t)
	defer func() { support = old }()
	if drawables() != "3" {
		t.Fatal("default")
	}
	ok(t, selectProfile("latency"))
	if drawables() != "2" {
		t.Fatal("latency")
	}
	fail(t, selectProfile("unknown"))
	if drawables() != "2" {
		t.Fatal("unknown changed preference")
	}
	ok(t, selectProfile("smooth"))
	if drawables() != "3" {
		t.Fatal("smooth")
	}
}
