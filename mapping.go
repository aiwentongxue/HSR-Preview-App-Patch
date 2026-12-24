package main

import (
	"context"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

// The Preview ARM64 Windows 10 template creates a 1032-byte placeholder for
// nvngx.dll. Never substitute a user-installed copy or an unknown template.
const stockNGX = "76935dbf9665ab75549e61de1c912dd41f34c81bbf6cd985386717e3a2bb439b"

// This record describes only the fixed graphics slots. Store neither
// user-controlled target paths nor any game data in the recovery journal.
type session struct {
	Prefix            string
	ID                string
	PreviewBuild      string
	Backend           string
	ExistingCatalog   bool
	TemporalDXMT      bool
	CreatedCatalogDir *catalogIdentity `json:",omitempty"`
}

// Some fresh Preview bottles have catroot but no graphics catalog subdirectory.
// Only record the identity of a directory that we created exclusively. Its
// path is fixed by the package, never taken from the recovery journal.
type catalogIdentity struct {
	Device int32
	Inode  uint64
}

func catalogDirID(dir string) (catalogIdentity, error) {
	var st syscall.Stat_t
	if e := syscall.Lstat(dir, &st); e != nil {
		return catalogIdentity{}, e
	}
	if st.Mode&syscall.S_IFMT != syscall.S_IFDIR {
		return catalogIdentity{}, fmt.Errorf("图形目录不是常规文件夹 %s", dir)
	}
	return catalogIdentity{st.Dev, st.Ino}, nil
}

func (s session) catalogDir() string {
	return filepath.Dir(join(s.Prefix, system32, catalog))
}

func (s session) removeCatalogDir() error {
	if s.CreatedCatalogDir == nil || s.ExistingCatalog {
		return nil
	}
	dir := s.catalogDir()
	id, e := catalogDirID(dir)
	if os.IsNotExist(e) {
		return nil
	}
	if e != nil {
		return e
	}
	if id != *s.CreatedCatalogDir {
		return nil
	}
	// Never use recursive removal. Windows may have populated this directory.
	if e = syscall.Rmdir(dir); e == syscall.ENOTEMPTY || os.IsNotExist(e) {
		return nil
	}
	return e
}

type slot struct{ file, target, keep, originalHash string }

func (s session) dir() string  { return join(support, "Sessions", s.ID) }
func (s session) meta() string { return join(s.dir(), "session.json") }
func (s session) slots() []slot {
	system := join(s.Prefix, system32)
	p := join(cx, lib, "graphics")
	d3d := "HSRDXMT.dll"
	if s.Backend == "d3dmetal" {
		d3d = "HSRMetal.dll"
	}
	stock := manifest("preview")
	slots := []slot{}
	for _, x := range [][2]string{{"dxgi.dll", "dxgi.dll"}, {"d3d11.dll", d3d}} {
		slots = append(slots, slot{join(system, x[0]), join(p, x[1]), join(s.dir(), x[0]), stock["lib/wine/aarch64-windows/"+x[0]]})
	}
	if s.TemporalDXMT {
		const n = "nvngx.dll"
		slots = append(slots, slot{join(system, n), join(p, n), join(s.dir(), n), stockNGX})
	}
	if !s.ExistingCatalog {
		slots = append(slots, slot{join(system, catalog), join(p, filepath.Base(catalog)), "", ""})
	}
	return slots
}
func okLink(file, target string) bool {
	v, e := os.Readlink(file)
	return e == nil && v == target
}
func (s session) validate() error {
	// A pre-41531 journal has no build field. Its original DLLs have different
	// hashes, so refuse it before undo can touch even the shared catalog link.
	if s.PreviewBuild != build {
		return fmt.Errorf("临时映射来自其他 Preview 版本，请用创建它的补丁工具和副本恢复")
	}
	if (s.TemporalDXMT && s.Backend != "dxmt") || !idPattern.MatchString(s.ID) || !supported(s.Backend) || filepath.Clean(s.Prefix) != s.Prefix || !filepath.IsAbs(s.Prefix) {
		return fmt.Errorf("恢复记录参数无效")
	}
	c, e := getconf(s.Prefix)
	if e != nil {
		return e
	}
	if bottleID(c) != s.ID {
		return fmt.Errorf("容器标识已变化，未改动文件")
	}
	if sectionKey(c, "Bottle", "Version") != s.PreviewBuild {
		return fmt.Errorf("容器版本已变化，已保留临时映射和原文件")
	}
	if e = folder(s.catalogDir(), false); e != nil {
		// Retrying recovery after rmdir must still restore an interrupted session.
		if s.CreatedCatalogDir == nil || s.ExistingCatalog || !os.IsNotExist(e) {
			return e
		}
		if e = folder(filepath.Dir(s.catalogDir()), false); e != nil {
			return e
		}
	}
	return folder(s.dir(), false)
}
func (s session) undo() error {
	if e := s.validate(); e != nil {
		return e
	}
	slots := s.slots()
	for i := len(slots) - 1; i >= 0; i-- {
		x := slots[i]
		if x.keep == "" {
			if noEntry(x.file) {
				continue
			}
			if !okLink(x.file, x.target) {
				return fmt.Errorf("目录文件已改变，保留原状 %s", x.file)
			}
			if e := os.Remove(x.file); e != nil {
				return e
			}
			continue
		}
		// Every state below is idempotent, even after a crash between any two operations.
		if okLink(x.file, x.target) {
			if e := check(x.keep, x.originalHash); e != nil {
				return e
			}
			if e := exchange(x.file, x.keep); e != nil {
				return e
			}
		}
		if e := check(x.file, x.originalHash); e != nil {
			return fmt.Errorf("未覆盖变化的文件，原件请检查 %s (%w)", s.dir(), e)
		}
		if !noEntry(x.keep) {
			if !okLink(x.keep, x.target) {
				return fmt.Errorf("备份状态异常，保留 %s", x.keep)
			}
			if e := os.Remove(x.keep); e != nil {
				return e
			}
		}
	}
	if e := s.removeCatalogDir(); e != nil {
		return e
	}
	if e := os.Remove(s.meta()); e != nil {
		return e
	}
	if e := os.Remove(s.dir()); e != nil {
		return e
	}
	logEvent("原位恢复并核验 " + filepath.Base(s.Prefix))
	return nil
}
func prepare(p, backend string) (s session, err error) {
	c, e := getconf(p)
	if e != nil {
		return s, e
	}
	if e = validateBottle(c); e != nil {
		return s, e
	}
	if !supported(backend) {
		return s, fmt.Errorf("请在 Preview 图形设置中选择 D3DMetal 或 DXMT")
	}
	if !noEntry(join(p, ".hsr-preview-patch.json")) {
		return s, fmt.Errorf("请为旧版专用容器使用原有的 HSR.exe")
	}
	if z, e := os.Readlink(join(p, "dosdevices/z:")); e != nil || z != "/" {
		return s, fmt.Errorf("需要 Preview 的默认 Z 盘映射")
	}
	cat := join(p, system32, catalog)
	dir := filepath.Dir(cat)
	if e = folder(filepath.Dir(dir), false); e != nil {
		return s, e
	}
	missingDir := noEntry(dir)
	if !missingDir {
		if e = folder(dir, false); e != nil {
			return s, e
		}
	}
	s = session{
		Prefix: p, ID: bottleID(c), PreviewBuild: build, Backend: backend, ExistingCatalog: !missingDir && !noEntry(cat),
		TemporalDXMT: backend == "dxmt" && os.Getenv("DXMT_ENABLE_NVEXT") == "1",
	}
	if s.ExistingCatalog {
		if e = check(cat, catSHA); e != nil {
			return s, e
		}
	}
	for _, x := range s.slots() {
		if x.keep != "" {
			if e = check(x.file, x.originalHash); e != nil {
				if s.TemporalDXMT && filepath.Base(x.file) == "nvngx.dll" {
					return s, fmt.Errorf("容器的 nvngx.dll 与 Preview 原版不符，未覆盖文件。请关闭容器的 DLSS 开关或选择 D3DMetal 再试 (%w)", e)
				}
				return s, fmt.Errorf("仅接受 Preview 原版系统组件，未覆盖 %w", e)
			}
		}
		if e = safeFile(x.target); e != nil {
			return s, e
		}
	}
	if e = folder(filepath.Dir(s.dir()), true); e != nil {
		return s, e
	}
	if e = os.Mkdir(s.dir(), 0700); e != nil {
		return s, e
	}
	if missingDir {
		if e = os.Mkdir(dir, 0700); e != nil {
			os.Remove(s.dir())
			return s, e
		}
		id, statErr := catalogDirID(dir)
		if statErr != nil {
			os.Remove(s.dir())
			return s, statErr
		}
		s.CreatedCatalogDir = &id
	}
	if e = s.validate(); e == nil {
		e = jsonFile(s.meta(), s)
	}
	if e != nil {
		s.removeCatalogDir()
		os.Remove(s.dir())
		return s, e
	}
	// Leave the directory and journal intact in case of an unexpected change.
	defer func() {
		if err != nil {
			if e := s.undo(); e != nil {
				err = fmt.Errorf("%v，恢复时遇到 %w", err, e)
			}
		}
	}()
	for _, x := range s.slots() {
		if x.keep == "" {
			if e = os.Symlink(x.target, x.file); e != nil {
				return s, e
			}
			continue
		}
		if e = os.Symlink(x.target, x.keep); e != nil {
			return s, e
		}
		if e = check(x.file, x.originalHash); e != nil {
			return s, e
		}
		if e = exchange(x.file, x.keep); e != nil {
			return s, e
		}
		if !okLink(x.file, x.target) {
			return s, fmt.Errorf("无法确认临时映射 %s", x.file)
		}
		if e = check(x.keep, x.originalHash); e != nil {
			return s, e
		}
	}
	return s, nil
}
func idle(prefix string, timeout time.Duration) error {
	if e := check(join(cx, "bin/wineserver-arm64"), manifest("preview")["bin/wineserver-arm64"]); e != nil {
		return e
	}
	ctx, cancel := context.WithTimeout(context.Background(), timeout)
	defer cancel()
	cmd := exec.CommandContext(ctx, join(cx, "bin/wineserver-arm64"), "-w")
	cmd.Env = append(os.Environ(), "WINEPREFIX="+prefix, "CX_ROOT="+cx, "CX_BOTTLE="+filepath.Base(prefix))
	if e := cmd.Run(); e != nil {
		return fmt.Errorf("请先退出容器 %s 中的程序再试 (%v)", filepath.Base(prefix), e)
	}
	return nil
}
func recoverAll() error {
	d := join(support, "Sessions")
	if noEntry(d) {
		return nil
	}
	if e := folder(d, false); e != nil {
		return e
	}
	dirs, e := os.ReadDir(d)
	if e != nil {
		return e
	}
	for _, dir := range dirs {
		if !dir.IsDir() || !idPattern.MatchString(dir.Name()) {
			return fmt.Errorf("保留未识别的会话项目 %s", dir.Name())
		}
		dest := join(d, dir.Name())
		var s session
		if noEntry(join(dest, "session.json")) {
			if e = os.Remove(dest); e != nil {
				return e
			}
			continue
		}
		if e = readJSON(join(dest, "session.json"), &s); e != nil {
			return e
		}
		if s.ID != dir.Name() {
			return fmt.Errorf("会话标识不匹配，保留 %s", dest)
		}
		if e = s.validate(); e != nil {
			return e
		}
		if e = noGame(); e != nil {
			return e
		}
		if e = idle(s.Prefix, 12*time.Second); e != nil {
			return e
		}
		if e = s.undo(); e != nil {
			return e
		}
		say("已恢复上一次意外中断的容器 %s", strings.TrimSpace(filepath.Base(s.Prefix)))
	}
	return nil
}
