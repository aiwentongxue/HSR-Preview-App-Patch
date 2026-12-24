package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

// Identify previous patch releases by the signed bundle, helper and payload.
// Never execute a helper from an old or unrecognized installation.
type previousRelease struct {
	helper  string
	payload string
}

var releases = map[string]previousRelease{
	"1.0.0": {"7ce999705dee8ae15f87c85a5130850c9ae53735371d7608ce5e1e29e84882a9", "v100"},
	"1.1.0": {"f5309bf0a06f5662e7f0db1146ba25d0f936cc0c0d740ad4d63ca23fbef4a236", "v110"},
	"1.2.0": {"eaf1206afbbc63faf7bff7a675a352fee8f1c25362c7963879efe9859f448c1f", "v110"},
	"1.2.1": {"f70f4b4ba26c6bc4f4d1ab91fe6171782a6fcbbe992e35fd9fe57930ea4c4cc6", "v110"},
	"1.2.2": {"70e91a847f6d7d4d61dae6bdab228618f4625296033549dffe4750435c89ffa8", "v110"},
	"1.3.0": {"a9e9075fbabf1c12cd1a24d9f9d2cdf876ffc04b080129ee47788296b17f4e29", "v130"},
}

// All releases up to 1.2.2 were built from Preview 20261211. This manifest
// is only for recognizing an old copy, never for staging or running a new one.
const previousBuild = "27.0.0.41428"
const previousLauncher = "792d5962205f1afac0b7453104b8e0a3fc9936d196315c7ce6b193fce3187bbe"

func previousCopy(a string) (string, error) {
	if e := copyIdentity(a); e != nil {
		return "", e
	}
	var old installRecord
	if e := readJSON(installed(a), &old); e != nil {
		return "", e
	}
	release, known := releases[old.Version]
	date, number, launcher, list := "20261211", previousBuild, previousLauncher, "preview-41428"
	if old.Version == "1.3.0" {
		date, number, launcher, list = previewDate, build, "ec7ee23ca12d7d0e2de77e7e588df10a9ac8274490a94ccf2994f106cc8188d3", "preview"
	}
	stock := manifest(list)
	if !known || old.Product != product || old.Build != number ||
		old.Helper != release.helper || old.Launcher != launcher || !idPattern.MatchString(old.ID) ||
		old.Original != stock["bin/wine"] {
		return "", fmt.Errorf("无法确认旧版副本，保留现有文件")
	}
	if e := previewVersion(a, date, number); e != nil {
		return "", e
	}
	files := map[string]string{join(lib, "graphics", "dxgi.dll"): dxgiSHA,
		join(lib, "graphics", filepath.Base(catalog)): catSHA, join(lib, "hsr-run"): release.helper, "bin/wine": launcher}
	for name, h := range manifest(release.payload) {
		files[payloadFile(name)] = h
	}
	for name, h := range stock {
		if name != "bin/wine" {
			files[name] = h
		}
	}
	for name, h := range files {
		if e := check(join(root(a), name), h); e != nil {
			return "", e
		}
	}
	if e := codesign(a); e != nil {
		return "", e
	}
	return old.Version, nil
}

func canExchange(a string) error {
	if e := noGame(); e != nil {
		return e
	}
	d := join(support, "Sessions")
	if !noEntry(d) {
		if e := folder(d, false); e != nil {
			return e
		}
		entries, e := os.ReadDir(d)
		if e != nil {
			return e
		}
		if len(entries) != 0 {
			return fmt.Errorf("请先用旧版工具恢复中断的临时映射")
		}
	}
	lines, e := exec.Command("/bin/ps", "-axww", "-o", "comm=").Output()
	if e != nil {
		return fmt.Errorf("无法确认副本是否已退出")
	}
	for _, s := range strings.Split(string(lines), "\n") {
		path := strings.TrimSpace(s)
		if path == join(a, "Contents/MacOS/CrossOver Preview") || path == join(root(a), lib, "hsr-run") {
			return fmt.Errorf("请先退出星穹铁道副本再更新")
		}
	}
	return nil
}

// A single APFS exchange publishes the validated new copy and preserves the
// original directory at the reported backup location. Cleanup after publication
// must never remove the exchanged application, even if a later check fails.
func upgrade(msu string) error {
	if e := builtIn(); e != nil {
		return e
	}
	if e := official(app); e != nil {
		return e
	}
	dest := copyPath(app)
	previousVersion, e := previousCopy(dest)
	if e != nil {
		return e
	}
	if e := canExchange(dest); e != nil {
		return e
	}
	old, e := os.Stat(dest)
	if e != nil {
		return e
	}
	base := join(support, "Backups")
	if e = folder(base, true); e != nil {
		return e
	}
	temp, e := os.MkdirTemp(base, "v"+previousVersion+"-")
	if e != nil {
		return e
	}
	keep := false
	defer func() {
		if !keep {
			os.RemoveAll(temp)
		}
	}()
	work := join(temp, copyName)
	msu, e = download(cache, msu)
	if e != nil {
		return e
	}
	say("正在从官方原版生成新副本，旧副本将完整备份。")
	scratch, e := os.MkdirTemp(temp, ".msu-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(scratch)
	if e = stage(work, msu, scratch, uuid()); e != nil {
		return e
	}
	if e = official(app); e != nil {
		return e
	}
	confirmed, e := previousCopy(dest)
	if e != nil {
		return e
	}
	if confirmed != previousVersion {
		return fmt.Errorf("更新期间副本版本已变化，保留原状")
	}
	if e = canExchange(dest); e != nil {
		return e
	}
	before, e := os.Stat(dest)
	if e != nil || !os.SameFile(before, old) {
		return fmt.Errorf("副本位置发生变化，已停止更新")
	}
	if e = exchange(work, dest); e != nil {
		return e
	}
	keep = true
	say("已保留旧版副本 %s", work)
	backup, e := os.Stat(work)
	if e != nil || !os.SameFile(backup, old) {
		return fmt.Errorf("请检查副本和备份位置 %s 与 %s", dest, work)
	}
	if _, e = verifyInstall(dest, true); e != nil {
		return fmt.Errorf("更新后校验未通过，旧版保留在 %s (%w)", work, e)
	}
	say("副本已更新至 v%s，官方原版未改动。", version)
	return nil
}
