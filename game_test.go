package main

import (
	"crypto/md5"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Local test data is never executed. Test images use our own existing PE
// probe and adapter, with distinct contents for every simulated update.
func exampleClient(t *testing.T, dir, v string) {
	t.Helper()
	for i, name := range gameFiles {
		var b []byte
		path := ""
		switch name {
		case "StarRail.exe":
			path = "payload/HSRGPU.exe"
		case "UnityPlayer.dll", "GameAssembly.dll":
			path = "payload/HSRDXMT.dll"
		case appInfo:
			b = []byte("miHoYo\r\n崩坏：星穹铁道\r\n")
		}
		if path != "" {
			var e error
			b, e = assets.ReadFile(path)
			ok(t, e)
		}
		if name != appInfo {
			b = append(b, fmt.Sprintf("/%s.%d", v, i)...)
		}
		ok(t, write(join(dir, name), b))
	}
	ok(t, write(join(dir, "config.ini"), []byte("\ufeff[General]\r\ngame_version="+v+"\r\n")))
	testManifest(t, dir)
}

func testManifest(t *testing.T, dir string) {
	t.Helper()
	var out strings.Builder
	out.WriteString("\ufeff\r\n")
	for _, name := range gameFiles {
		if noEntry(join(dir, name)) {
			continue
		}
		b, e := read(join(dir, name))
		ok(t, e)
		row := map[string]any{"remoteName": strings.ReplaceAll(name, "/", `\`), "fileSize": len(b), "md5": fmt.Sprintf("%X", md5.Sum(b)), "extra": "unrelated"}
		if name == appInfo {
			row["sha256"] = sha(b)
			delete(row, "md5")
		}
		if name == "UnityPlayer.dll" {
			row["fileSize"] = fmt.Sprint(len(b))
			row["sha256"] = sha(b)
		}
		js, e := json.Marshal(row)
		ok(t, e)
		out.Write(js)
		out.WriteString("\r\n")
	}
	out.WriteString(`{"remoteName":"StarRail_Data/extra.bin","fileSize":95,"other":true}`)
	ok(t, write(join(dir, "pkg_version"), []byte(out.String())))
}

func TestUpdatedClientSameDirectory(t *testing.T) {
	d := join(temp(t), "测试 任意目录")
	var last *gameInstall
	for _, version := range []string{"4.7.0", "4.8.0", "4.8.1", "12.30.7-beta+2", "999.1.1234.5"} {
		exampleClient(t, d, version)
		if last != nil {
			fail(t, last.unchanged())
		}
		g, e := checkGame(d)
		ok(t, e)
		if g.version != version || g.exe != join(d, "StarRail.exe") {
			t.Fatal(g)
		}
		ok(t, g.unchanged())
		last = g
	}
	ok(t, os.Remove(join(d, "config.ini")))
	g, e := checkGame(d)
	ok(t, e)
	if g.version != "版本未知" {
		t.Fatal(g.version)
	}
	ok(t, write(join(d, "config.ini"), []byte("game_version=wrong label\\x00\n")))
	g, e = checkGame(d)
	ok(t, e)
	if g.version != "版本未知" {
		t.Fatal(g.version)
	}
	ok(t, checkGameCommand([]string{d}))
	ok(t, checkGameCommand([]string{join(d, "StarRail.exe")}))
	fail(t, checkGameCommand([]string{join(d, "UnityPlayer.dll")}))
	fail(t, checkGameCommand(nil))
}

func TestClientLineEndingsAndPaths(t *testing.T) {
	root := temp(t)
	d := join(root, "中文 游戏")
	exampleClient(t, d, "7.5.0")
	ok(t, folder(join(root, "dosdevices"), true))
	ok(t, os.Symlink(root, join(root, "dosdevices/g:")))
	ok(t, os.Symlink("/", join(root, "dosdevices/z:")))
	for _, name := range []string{join(d, "StarRail.exe"), windows(join(d, "StarRail.exe")), `G:\中文 游戏\StarRail.exe`, "StarRail.exe"} {
		g, e := gamePath(root, name, []string{"--workdir", `G:\中文 游戏`})
		ok(t, e)
		if g.exe != join(d, "StarRail.exe") {
			t.Fatal(g.exe)
		}
	}
	a := join(root, "StarRail.exe")
	ok(t, os.Symlink(join(d, "StarRail.exe"), a))
	_, e := gamePath(root, a, nil)
	fail(t, e)
	b, e := read(join(d, "pkg_version"))
	ok(t, e)
	s := strings.ReplaceAll(string(b), "\r\n", "\n")
	s = strings.ReplaceAll(s, "StarRail.exe", "./STARRAIL.EXE")
	ok(t, write(join(d, "pkg_version"), []byte(s+"\n")))
	_, e = checkGame(d)
	ok(t, e)
}

func TestClientPartialUpdatesAndIdentity(t *testing.T) {
	for _, name := range gameFiles {
		t.Run(name, func(t *testing.T) {
			d := temp(t)
			exampleClient(t, d, "6.0.0")
			path := join(d, name)
			old, e := read(path)
			ok(t, e)
			b := append([]byte{}, old...)
			b[len(b)-1] ^= 1
			ok(t, write(path, b))
			_, e = checkGame(d)
			fail(t, e)
			if !strings.Contains(e.Error(), name) {
				t.Fatal(e)
			}
			ok(t, write(path, append(b, 0)))
			_, e = checkGame(d)
			fail(t, e)
			ok(t, os.Remove(path))
			_, e = checkGame(d)
			fail(t, e)
			other := join(d, "other")
			ok(t, write(other, old))
			ok(t, os.Symlink(other, path))
			_, e = checkGame(d)
			fail(t, e)
		})
	}
	for _, name := range []string{"StarRail.exe", "UnityPlayer.dll", "GameAssembly.dll", appInfo} {
		t.Run("identity-"+name, func(t *testing.T) {
			d := temp(t)
			exampleClient(t, d, "7.0.0")
			ok(t, write(join(d, name), []byte("some unrelated file")))
			testManifest(t, d)
			_, e := checkGame(d)
			fail(t, e)
		})
	}
	d := temp(t)
	exampleClient(t, d, "7.0.1")
	b, e := read(join(d, "UnityPlayer.dll"))
	ok(t, e)
	ok(t, write(join(d, "StarRail.exe"), b))
	testManifest(t, d)
	_, e = checkGame(d)
	fail(t, e)
}

func TestManifestFailures(t *testing.T) {
	d := temp(t)
	exampleClient(t, d, "5.0.1")
	src := join(d, "pkg_version")
	raw, e := read(src)
	ok(t, e)
	s := string(raw)
	for name, issue := range map[string]string{
		"empty": "", "truncated": s[:len(s)-2],
		"absent":         strings.Replace(s, "StarRail.exe", "absent.exe", 1),
		"traversal":      strings.Replace(s, "StarRail.exe", "../StarRail.exe", 1),
		"absolute":       strings.Replace(s, "StarRail.exe", "/StarRail.exe", 1),
		"badHash":        strings.Replace(s, `"md5":"`, `"md5":"X`, 1),
		"badSize":        strings.Replace(s, `"fileSize":`, `"fileSize":-`, 1),
		"wrongAlgorithm": strings.Replace(s, `"md5"`, `"crc"`, 1),
		"shaMismatch":    strings.Replace(s, `"sha256"`, `"sha256":"`+strings.Repeat("7", 64)+`","ignored"`, 1),
		"duplicate":      s + "\n" + `{"remoteName":"STARRAIL.EXE"}`,
	} {
		t.Run(name, func(t *testing.T) {
			ok(t, write(src, []byte(issue)))
			_, e := checkGame(d)
			fail(t, e)
		})
	}
	ok(t, os.Remove(src))
	_, e = checkGame(d)
	fail(t, e)
	other := join(d, "borrowed")
	ok(t, write(other, raw))
	ok(t, os.Symlink(other, src))
	_, e = checkGame(d)
	fail(t, e)
}

func TestLaunchRevalidation(t *testing.T) {
	d := temp(t)
	exampleClient(t, d, "9.0.1")
	g, e := checkGame(d)
	ok(t, e)
	for _, n := range []string{"d3d11.dll", "dxgi.dll", "nvngx.dll", "HSRDXMT.dll", "HSRMetal.dll", "dxmtcore.dll"} {
		f := join(d, n)
		ok(t, write(f, []byte("conflict")))
		fail(t, g.unchanged())
		_, e = checkGame(d)
		fail(t, e)
		ok(t, os.Remove(f))
	}
	ok(t, g.unchanged())
	old, e := read(join(d, "pkg_version"))
	ok(t, e)
	ok(t, write(join(d, "pkg_version"), old))
	fail(t, g.unchanged())
	g, e = checkGame(d)
	ok(t, e)
	ok(t, os.Rename(join(d, "StarRail_Data"), join(d, "moved")))
	ok(t, os.Symlink(join(d, "moved"), join(d, "StarRail_Data")))
	fail(t, g.unchanged())
	_, e = checkGame(d)
	fail(t, e)
}

func TestRealGameReadOnly(t *testing.T) {
	dir := os.Getenv("HSR_TEST_GAME")
	if dir == "" {
		t.Skip("set HSR_TEST_GAME to an idle game directory")
	}
	path, e := filepath.EvalSymlinks(dir)
	ok(t, e)
	g, e := checkGame(path)
	ok(t, e)
	ok(t, g.unchanged())
	t.Logf("read-only client verification %s", g.version)
}
