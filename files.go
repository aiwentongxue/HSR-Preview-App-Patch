package main

/*
#include <sys/clonefile.h>
#include <stdlib.h>
#include <stdio.h>
*/
import "C"

import (
	"crypto/rand"
	"crypto/sha256"
	"embed"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"syscall"
	"unsafe"
)

//go:embed payload/* checksums/*.sha256
var assets embed.FS

var join = filepath.Join

func transfer(src, dst string, clone bool) error {
	a, b := C.CString(src), C.CString(dst)
	defer C.free(unsafe.Pointer(a))
	defer C.free(unsafe.Pointer(b))
	if clone {
		// clonefile fails if APFS cannot clone. Keep the untouched app available until commit.
		if rc, e := C.clonefile(a, b, C.CLONE_NOFOLLOW); rc != 0 {
			return fmt.Errorf("无法在原版所在的 APFS 卷中克隆应用 (%w)", e)
		}
	} else {
		if rc, e := C.renamex_np(a, b, C.RENAME_EXCL); rc != 0 {
			return fmt.Errorf("不能无覆盖移动 %s 到 %s (%w)", src, dst, e)
		}
	}
	return nil
}
func uuid() string {
	b := make([]byte, 16)
	rand.Read(b)
	b[6] = b[6]&0x0f | 0x40
	b[8] = b[8]&0x3f | 0x80
	return fmt.Sprintf("%X-%X-%X-%X-%X", b[:4], b[4:6], b[6:8], b[8:10], b[10:])
}
func noEntry(p string) bool { _, e := os.Lstat(p); return errors.Is(e, os.ErrNotExist) }
func regular(p string) error {
	i, e := os.Lstat(p)
	if e != nil {
		return e
	}
	if !i.Mode().IsRegular() {
		return fmt.Errorf("拒绝处理非常规文件 %s", p)
	}
	return nil
}

// Check every component before changing the bottle. Wine drive aliases are
// permitted only where we explicitly read or create them as symbolic links.
func folder(p string, create bool) error {
	if !filepath.IsAbs(p) {
		return fmt.Errorf("需要绝对路径 %s", p)
	}
	d := "/"
	for _, part := range strings.Split(filepath.Clean(p), "/") {
		if part == "" {
			continue
		}
		d = join(d, part)
		i, e := os.Lstat(d)
		if create && errors.Is(e, os.ErrNotExist) {
			if e = os.Mkdir(d, 0700); e != nil && !os.IsExist(e) {
				return e
			}
			i, e = os.Lstat(d)
		}
		if e != nil {
			return e
		}
		if !i.IsDir() {
			return fmt.Errorf("拒绝处理符号链接或非常规目录 %s", d)
		}
	}
	return nil
}
func safeFile(p string) error {
	if e := folder(filepath.Dir(p), false); e != nil {
		return e
	}
	return regular(p)
}
func read(p string) ([]byte, error) {
	if e := safeFile(p); e != nil {
		return nil, e
	}
	return os.ReadFile(p)
}
func write(p string, b []byte) error {
	dir := filepath.Dir(p)
	if e := folder(dir, true); e != nil {
		return e
	}
	if !noEntry(p) {
		if e := regular(p); e != nil {
			return e
		}
	}
	f, e := os.CreateTemp(dir, ".hsr-*")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	_, e = f.Write(b)
	if e == nil {
		e = f.Sync()
	}
	ce := f.Close()
	if e != nil {
		return e
	}
	if ce != nil {
		return ce
	}
	return os.Rename(f.Name(), p)
}
func sha(b []byte) string { return fmt.Sprintf("%x", sha256.Sum256(b)) }
func digest(p string) (string, error) {
	if e := safeFile(p); e != nil {
		return "", e
	}
	f, e := os.Open(p)
	if e != nil {
		return "", e
	}
	defer f.Close()
	h := sha256.New()
	if _, e = io.Copy(h, f); e != nil {
		return "", e
	}
	return fmt.Sprintf("%x", h.Sum(nil)), nil
}
func check(p, expected string) error {
	s, e := digest(p)
	if e != nil {
		return e
	}
	if s != expected {
		return fmt.Errorf("校验不符 %s，实际 SHA-256 为 %s", p, s)
	}
	return nil
}
func manifest(name string) map[string]string {
	b, e := assets.ReadFile("checksums/" + name + ".sha256")
	if e != nil {
		panic(e)
	}
	m := map[string]string{}
	for _, ln := range strings.Split(strings.TrimSpace(string(b)), "\n") {
		h, n, ok := strings.Cut(ln, "  ")
		if !ok || len(h) != 64 || !filepath.IsLocal(n) || m[n] != "" {
			panic("包内校验清单异常")
		}
		m[n] = h
	}
	return m
}
func verifyFolder(d, set string) error {
	for n, h := range manifest(set) {
		if e := check(join(d, n), h); e != nil {
			return e
		}
	}
	return nil
}
func lock(support string) (*os.File, error) {
	if e := folder(support, true); e != nil {
		return nil, e
	}
	f, e := os.OpenFile(join(support, ".lock"), os.O_RDWR|os.O_CREATE|syscall.O_NOFOLLOW, 0600)
	if e != nil {
		return nil, e
	}
	if e = syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); e != nil {
		f.Close()
		if errors.Is(e, syscall.EWOULDBLOCK) {
			return nil, errBusy
		}
		return nil, fmt.Errorf("无法锁定补丁目录 (%w)", e)
	}
	return f, nil
}

// Swap two existing names on the same APFS volume, with no missing-file window.
func exchange(a, b string) error {
	x, y := C.CString(a), C.CString(b)
	defer C.free(unsafe.Pointer(x))
	defer C.free(unsafe.Pointer(y))
	if rc, e := C.renamex_np(x, y, C.RENAME_SWAP); rc != 0 {
		return fmt.Errorf("原子交换失败 %s 和 %s (%w)", a, b, e)
	}
	return nil
}
