package main

import (
	"bytes"
	_ "embed"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
)

//go:embed launch.pl
var launch []byte

type installRecord struct {
	Product  string
	Version  string
	ID       string
	Build    string
	Original string
	Launcher string
	Helper   string
}

func root(a string) string      { return join(a, runtimePath) }
func installed(a string) string { return join(root(a), lib, "install.json") }

// Keep the physical path ASCII. The Wine wrapper failed to launch even
// tasklist.exe when its own application filename contained CJK characters.
const copyName = "CrossOver Preview-HSR.app"
const copyID = "io.aiwentongxue.HSRPreview"

func copyPath(src string) string { return join(filepath.Dir(src), copyName) }
func copyMetadata(a string) error {
	p := join(a, "Contents/Info.plist")
	if e := safeFile(p); e != nil {
		return e
	}
	// Only edit the private clone. Give it a separate identity and keep it
	// out of the source application's file, URL and update registrations.
	for _, op := range [][]string{
		{"-replace", "CFBundleIdentifier", "-string", copyID},
		{"-insert", "CFBundleDisplayName", "-string", "CrossOver Preview（星穹铁道）"},
		{"-insert", "SUEnableAutomaticChecks", "-bool", "NO"},
		{"-insert", "SUAutomaticallyUpdate", "-bool", "NO"},
		{"-remove", "CFBundleDocumentTypes"},
		{"-remove", "CFBundleURLTypes"},
		{"-remove", "UTExportedTypeDeclarations"},
	} {
		if out, e := exec.Command("/usr/bin/plutil", append(op, p)...).CombinedOutput(); e != nil {
			return fmt.Errorf("无法配置副本 %s %s (%w)", op[1], out, e)
		}
	}
	return nil
}
func copyIdentity(a string) error {
	if e := folder(a, false); e != nil {
		return e
	}
	p := join(a, "Contents/Info.plist")
	if e := safeFile(p); e != nil {
		return e
	}
	b, e := exec.Command("/usr/bin/plutil", "-extract", "CFBundleIdentifier", "raw", p).Output()
	if e != nil || strings.TrimSpace(string(b)) != copyID {
		return fmt.Errorf("无法识别星穹铁道副本，未覆盖已有项目")
	}
	return nil
}
func payloadFile(name string) string {
	if name == mediaPlugin {
		return join(lib, "media", name)
	}
	if strings.HasSuffix(name, ".exe") || name == videoFixture {
		return join(lib, "tests", name)
	}
	return join(lib, "graphics", name)
}
func codesign(a string) error {
	out, e := exec.Command("/usr/bin/codesign", "--verify", "--deep", "--strict", a).CombinedOutput()
	if e != nil {
		return fmt.Errorf("App 签名校验失败 %s (%s)", a, strings.TrimSpace(string(out)))
	}
	return nil
}
func previewVersion(a, date, expectedBuild string) error {
	p := join(a, "Contents/Info.plist")
	if e := safeFile(p); e != nil {
		return e
	}
	for _, field := range []struct{ key, want string }{
		{"CFBundleVersion", expectedBuild}, {"CFBundleShortVersionString", date},
	} {
		out, e := exec.Command("/usr/bin/plutil", "-extract", field.key, "raw", p).Output()
		if e != nil {
			return fmt.Errorf("无法读取 Preview 的 %s", field.key)
		}
		if got := strings.TrimSpace(string(out)); got != field.want {
			return fmt.Errorf("需要 CrossOver Preview %s（%s），检测到 %s", date, expectedBuild, got)
		}
	}
	return nil
}
func official(a string) error {
	if runtime.GOARCH != "arm64" {
		return fmt.Errorf("仅支持 Apple 芯片")
	}
	if e := folder(root(a), false); e != nil {
		return e
	}
	if e := previewVersion(a, previewDate, build); e != nil {
		return e
	}
	if !noEntry(join(root(a), lib)) {
		return fmt.Errorf("已有 lib/hsr 目录，保留原状")
	}
	if e := codesign(a); e != nil {
		return e
	}
	req := `=anchor apple generic and identifier "com.codeweavers.CrossOver" and certificate leaf[subject.OU] = "9C6B7X7Z8E"`
	if e := exec.Command("/usr/bin/codesign", "--verify", "--strict", "-R", req, a).Run(); e != nil {
		return fmt.Errorf("无法确认 CodeWeavers 原始签名")
	}
	return verifyFolder(root(a), "preview")
}
func builtIn() error {
	for f, h := range manifest("payload") {
		b, e := assets.ReadFile("payload/" + f)
		if e != nil || sha(b) != h {
			return fmt.Errorf("内置组件校验失败 %s", f)
		}
	}
	return nil
}
func readRecord(a string) (r installRecord, e error) {
	if e = readJSON(installed(a), &r); e != nil {
		return
	}
	if r.Product != product || r.Version != version || r.Build != build || !idPattern.MatchString(r.ID) || r.Original != manifest("preview")["bin/wine"] || len(r.Launcher) != 64 || len(r.Helper) != 64 {
		e = fmt.Errorf("副本记录异常，请保留现有文件检查")
	}
	return
}
func verifyInstall(a string, deep bool) (r installRecord, e error) {
	if e = copyIdentity(a); e != nil {
		return
	}
	if r, e = readRecord(a); e != nil {
		return
	}
	if deep {
		if e = previewVersion(a, previewDate, build); e != nil {
			return
		}
		exe, x := os.Executable()
		if x != nil {
			return r, x
		}
		exe, x = filepath.EvalSymlinks(exe)
		if x != nil {
			return r, x
		}
		if x = check(exe, r.Helper); x != nil {
			return r, fmt.Errorf("已有副本由其他版本的工具生成，未更改该副本 (%w)", x)
		}
		if e = codesign(a); e != nil {
			return
		}
		script, x := read(join(root(a), "bin/wine"))
		if x != nil {
			return r, x
		}
		if bytes.Count(script, launch) != 1 || sha(bytes.Replace(script, launch, nil, 1)) != r.Original {
			return r, fmt.Errorf("副本的启动入口与本版不匹配")
		}
	}
	files := map[string]string{join(lib, "graphics", "dxgi.dll"): dxgiSHA, join(lib, "graphics", filepath.Base(catalog)): catSHA, join(lib, "hsr-run"): r.Helper, "bin/wine": r.Launcher}
	for f, h := range manifest("payload") {
		files[payloadFile(f)] = h
	}
	for f, h := range manifest("preview") {
		if f != "bin/wine" && deep {
			files[f] = h
		}
	}
	if e = checkMediaDirectory(root(a)); e != nil {
		return
	}
	for f, h := range files {
		if e = check(join(root(a), f), h); e != nil {
			return
		}
	}
	return
}
func stage(dest, msu, tmp, id string) error {
	dll, cat, e := microsoft(msu, tmp)
	if e != nil {
		return e
	}
	binary, e := os.Executable()
	if e != nil {
		return e
	}
	binary, e = filepath.EvalSymlinks(binary)
	if e != nil {
		return e
	}
	helper, e := read(binary)
	if e != nil {
		return e
	}
	r := root(dest)
	if e = transfer(app, dest, true); e != nil {
		return e
	}
	if e = official(dest); e != nil {
		return e
	}
	b, e := read(join(r, "bin/wine"))
	if e != nil {
		return e
	}
	anchor := []byte("exec $cmd, @wine_args, @args\n")
	if bytes.Count(b, anchor) != 1 {
		return fmt.Errorf("找不到唯一的 Preview 启动入口")
	}
	changed := bytes.Replace(b, anchor, append(bytes.Clone(launch), anchor...), 1)
	entries := map[string][]byte{join(lib, "graphics", "dxgi.dll"): dll, join(lib, "graphics", filepath.Base(catalog)): cat, join(lib, "hsr-run"): helper, "bin/wine": changed}
	for f := range manifest("payload") {
		if entries[payloadFile(f)], e = assets.ReadFile("payload/" + f); e != nil {
			return e
		}
	}
	for name, buf := range entries {
		path := join(r, name)
		if e = write(path, buf); e != nil {
			return e
		}
		if name == "bin/wine" || name == join(lib, "hsr-run") {
			if e = os.Chmod(path, 0755); e != nil {
				return e
			}
		}
	}
	rec := installRecord{product, version, id, build, sha(b), sha(changed), sha(helper)}
	if e = jsonFile(installed(dest), rec); e != nil {
		return e
	}
	if e = copyMetadata(dest); e != nil {
		return e
	}
	// Sign the outer clone with its separate identifier.
	// Nested frameworks, Wine, graphics runtimes and user system policies are untouched.
	out, e := exec.Command("/usr/bin/codesign", "--force", "--sign", "-", "--timestamp=none", "--identifier", copyID, "--preserve-metadata=entitlements", dest).CombinedOutput()
	if e != nil {
		return fmt.Errorf("本地签名失败 %v %s", e, out)
	}
	if _, e = verifyInstall(dest, true); e != nil {
		return e
	}
	if out, e = exec.Command(join(root(dest), "bin/wine"), "--help").CombinedOutput(); e != nil {
		return fmt.Errorf("Preview 启动脚本预检失败 %v %.320s", e, out)
	}
	return nil
}

func status() error {
	if e := builtIn(); e != nil {
		return e
	}
	if e := official(app); e != nil {
		return fmt.Errorf("请选择未修改的 CrossOver Preview 官方原版 (%w)", e)
	}
	say("官方原版 %s（%s），CodeWeavers 签名和运行库校验通过。", previewDate, build)
	dest := copyPath(app)
	if noEntry(dest) {
		say("待生成副本 %s", dest)
		return nil
	}
	if _, e := verifyInstall(dest, true); e != nil {
		if previousVersion, previousErr := previousCopy(dest); previousErr == nil {
			say("可更新副本 v%s → v%s", previousVersion, version)
			return nil
		}
		return fmt.Errorf("副本位置已有项目，未覆盖 %s (%w)", dest, e)
	}
	say("副本已就绪，v%s · 本地签名、图形组件和 ARM64 H.264 解码插件校验通过。", version)
	say("副本位置 %s", dest)
	return nil
}

func install(msu string) error {
	// The source path is read-only throughout. A concurrent creator wins
	// without being replaced: final publication uses RENAME_EXCL.
	if e := status(); e != nil {
		return e
	}
	dest := copyPath(app)
	if !noEntry(dest) {
		if _, previousErr := previousCopy(dest); previousErr == nil {
			return fmt.Errorf("检测到旧版，请选择「更新副本」或执行 upgrade")
		}
		return nil
	}
	orig, e := os.Stat(app)
	if e != nil {
		return e
	}
	tmp, e := os.MkdirTemp(filepath.Dir(app), ".hsr-preview-")
	if e != nil {
		return fmt.Errorf("无法在原版旁边生成副本，请检查所在目录写权限 (%w)", e)
	}
	defer os.RemoveAll(tmp)
	msu, e = download(cache, msu)
	if e != nil {
		return e
	}
	work := join(tmp, copyName)
	say("正在克隆 Preview、安装副本组件并本地签名。")
	if e = stage(work, msu, tmp, uuid()); e != nil {
		return e
	}
	if e = official(app); e != nil {
		return e
	}
	current, e := os.Stat(app)
	if e != nil || !os.SameFile(orig, current) {
		return fmt.Errorf("原版位置发生变化，已中止生成")
	}
	if e = transfer(work, dest, false); e != nil {
		return e
	}
	if _, e = verifyInstall(dest, true); e != nil {
		return fmt.Errorf("请检查已生成的副本 %s (%w)", dest, e)
	}
	say("已生成 %s。官方原版未改动。", dest)
	say("打开副本，在原有 ARM64 容器中选 D3DMetal 或 DXMT，再用「运行命令」打开 StarRail.exe。")
	return nil
}
