package main

import (
	"bufio"
	"bytes"
	"crypto/md5" // The local HoYoPlay manifest supplies this checksum, not a signature.
	"crypto/sha256"
	"debug/pe"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"syscall"
)

// Only these local names are ever opened. A path in pkg_version is data, never
// an instruction to open an arbitrary file. No client release numbers or per-
// release hashes are compiled into the launcher.
const appInfo = "StarRail_Data/app.info"

var gameFiles = [...]string{"StarRail.exe", "UnityPlayer.dll", "GameAssembly.dll", appInfo, "mhypbase.dll", "HoYoKProtect.sys"}

type localEntry struct {
	Size   json.Number `json:"fileSize"`
	MD5    string      `json:"md5"`
	SHA256 string      `json:"sha256"`
}

type gameInstall struct {
	exe     string
	version string
	checked map[string]os.FileInfo
}

var versionLabel = regexp.MustCompile(`^[0-9][0-9A-Za-z.+_-]{0,63}$`)

// This label is strictly informational. Unusual or absent launcher metadata
// must never make an otherwise valid game unlaunchable.
func gameVersion(dir string) string {
	f, _, e := openClientFile(join(dir, "config.ini"))
	if e == nil {
		defer f.Close()
		lines := bufio.NewScanner(io.LimitReader(f, 64<<10))
		for lines.Scan() {
			k, v, found := strings.Cut(strings.TrimPrefix(lines.Text(), "\ufeff"), "=")
			v = strings.Trim(strings.TrimSpace(v), `"`)
			if found && strings.EqualFold(strings.TrimSpace(k), "game_version") && versionLabel.MatchString(v) {
				return v
			}
		}
	}
	return "版本未知"
}

func openClientFile(p string) (*os.File, os.FileInfo, error) {
	if e := safeFile(p); e != nil {
		return nil, nil, e
	}
	f, e := os.OpenFile(p, os.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
	if e != nil {
		return nil, nil, e
	}
	st, e := f.Stat()
	if e != nil || !st.Mode().IsRegular() {
		f.Close()
		return nil, nil, fmt.Errorf("无法读取常规文件 %s", filepath.Base(p))
	}
	return f, st, nil
}

func validSum(value string, size int) bool {
	if value == "" {
		return true
	}
	if len(value) != size*2 {
		return false
	}
	_, e := hex.DecodeString(value)
	return e == nil
}

func manifestEntries(reader io.Reader) (map[string]localEntry, error) {
	entries := make(map[string]localEntry)
	allowed := make(map[string]string, len(gameFiles))
	for _, name := range gameFiles {
		allowed[strings.ToLower(name)] = name
	}
	lines := bufio.NewScanner(reader)
	lines.Buffer(make([]byte, 64<<10), 2<<20)
	for n := 1; lines.Scan(); n++ {
		line := bytes.TrimSpace(lines.Bytes())
		if n == 1 {
			line = bytes.TrimPrefix(line, []byte("\xef\xbb\xbf"))
		}
		if len(line) == 0 {
			continue
		}
		var header struct {
			Name string `json:"remoteName"`
		}
		if e := json.Unmarshal(line, &header); e != nil {
			return nil, fmt.Errorf("pkg_version 第 %d 行格式异常", n)
		}
		key := strings.ReplaceAll(header.Name, `\`, "/")
		key = strings.TrimPrefix(key, "./")
		name, ok := allowed[strings.ToLower(key)]
		if !ok {
			continue
		}
		if _, dup := entries[name]; dup {
			return nil, fmt.Errorf("pkg_version 中 %s 的记录重复", name)
		}
		var entry localEntry
		if e := json.Unmarshal(line, &entry); e != nil {
			return nil, fmt.Errorf("pkg_version 中 %s 的记录无效", name)
		}
		size, e := entry.Size.Int64()
		if e != nil || size <= 0 {
			return nil, fmt.Errorf("pkg_version 中 %s 的文件大小无效", name)
		}
		if entry.MD5 == "" && entry.SHA256 == "" {
			return nil, fmt.Errorf("pkg_version 缺少 %s 的校验值", name)
		}
		if !validSum(entry.MD5, md5.Size) || !validSum(entry.SHA256, sha256.Size) {
			return nil, fmt.Errorf("pkg_version 中 %s 的校验值格式异常", name)
		}
		entries[name] = entry
	}
	if e := lines.Err(); e != nil {
		return nil, fmt.Errorf("无法完整读取 pkg_version (%w)", e)
	}
	return entries, nil
}

func verifyImage(f *os.File, name string) error {
	img, e := pe.NewFile(f)
	if e != nil {
		return fmt.Errorf("%s 不是有效的 Windows 程序", name)
	}
	defer img.Close()
	_, wide := img.OptionalHeader.(*pe.OptionalHeader64)
	if !wide || img.Machine != pe.IMAGE_FILE_MACHINE_AMD64 || img.Characteristics&pe.IMAGE_FILE_EXECUTABLE_IMAGE == 0 ||
		(img.Characteristics&pe.IMAGE_FILE_DLL != 0) != (name != "StarRail.exe") {
		return fmt.Errorf("%s 与所需的 Windows x64 客户端不匹配", name)
	}
	return nil
}

func verifyClientFile(f *os.File, name string, st os.FileInfo, entry localEntry) error {
	size, _ := entry.Size.Int64()
	if size != st.Size() {
		return fmt.Errorf("%s 大小与当前 pkg_version 不符", name)
	}
	switch name {
	case "StarRail.exe", "UnityPlayer.dll", "GameAssembly.dll":
		if e := verifyImage(f, name); e != nil {
			return e
		}
	case appInfo:
		b, e := io.ReadAll(io.LimitReader(f, 4097))
		if e != nil || len(b) > 4096 {
			return fmt.Errorf("无法识别 %s", appInfo)
		}
		text := strings.TrimSpace(strings.TrimPrefix(string(b), "\ufeff"))
		developer, title, found := strings.Cut(text, "\n")
		if !found || !strings.EqualFold(strings.TrimSpace(developer), "miHoYo") ||
			strings.ReplaceAll(strings.TrimSpace(title), "：", ":") != "崩坏:星穹铁道" {
			return fmt.Errorf("%s 未识别为国服《崩坏：星穹铁道》", appInfo)
		}
	}
	if _, e := f.Seek(0, io.SeekStart); e != nil {
		return e
	}
	md, sh := md5.New(), sha256.New()
	var writer io.Writer
	switch {
	case entry.MD5 == "":
		writer = sh
	case entry.SHA256 == "":
		writer = md
	default:
		writer = io.MultiWriter(md, sh)
	}
	n, e := io.Copy(writer, f)
	if e != nil || n != size {
		return fmt.Errorf("读取 %s 时文件发生变化或读取失败", name)
	}
	if (entry.MD5 != "" && !strings.EqualFold(hex.EncodeToString(md.Sum(nil)), entry.MD5)) ||
		(entry.SHA256 != "" && !strings.EqualFold(hex.EncodeToString(sh.Sum(nil)), entry.SHA256)) {
		return fmt.Errorf("%s 内容与当前 pkg_version 不符", name)
	}
	return nil
}

// A launcher or updater may start while Wine is waiting for the bottle. Check
// names and file identities again before any temporary DLL mapping is made.
func (g *gameInstall) unchanged() error {
	dir := filepath.Dir(g.exe)
	if e := folder(join(dir, "StarRail_Data"), false); e != nil {
		return e
	}
	for _, name := range []string{"dxgi.dll", "d3d11.dll", "HSRDXMT.dll", "HSRMetal.dll", "dxmtcore.dll", "nvngx.dll"} {
		if !noEntry(join(dir, name)) {
			return fmt.Errorf("游戏目录含冲突的 %s，请选择干净的游戏目录", name)
		}
	}
	for p, old := range g.checked {
		now, e := os.Lstat(p)
		if old == nil && os.IsNotExist(e) {
			continue
		}
		if e != nil || old == nil || !os.SameFile(old, now) || old.Size() != now.Size() || !old.ModTime().Equal(now.ModTime()) {
			return fmt.Errorf("检查期间 %s 已变化，请等更新完成后再试", filepath.Base(p))
		}
	}
	return nil
}

func inspectClient(dir string) (*gameInstall, error) {
	if e := folder(join(dir, "StarRail_Data"), false); e != nil {
		return nil, fmt.Errorf("需要游戏目录中的 StarRail.exe 和 StarRail_Data (%w)", e)
	}
	g := &gameInstall{exe: join(dir, "StarRail.exe"), version: gameVersion(dir), checked: map[string]os.FileInfo{}}
	manifestPath := join(dir, "pkg_version")
	f, st, e := openClientFile(manifestPath)
	if e != nil {
		return nil, fmt.Errorf("无法读取游戏清单 pkg_version (%w)", e)
	}
	entries, e := manifestEntries(f)
	f.Close()
	if e != nil {
		return nil, e
	}
	g.checked[manifestPath] = st
	for _, name := range gameFiles {
		p := join(dir, name)
		entry, ok := entries[name]
		if !ok {
			// Components may be retired in a future client. If either side
			// lists one, require both the file and its matching record.
			if (name == "mhypbase.dll" || name == "HoYoKProtect.sys") && noEntry(p) {
				g.checked[p] = nil
				continue
			}
			return nil, fmt.Errorf("pkg_version 缺少 %s", name)
		}
		f, st, e := openClientFile(p)
		if e != nil {
			return nil, fmt.Errorf("无法读取 %s (%w)", name, e)
		}
		e = verifyClientFile(f, name, st, entry)
		f.Close()
		if e != nil {
			return nil, e
		}
		g.checked[p] = st
	}
	if e := g.unchanged(); e != nil {
		return nil, e
	}
	return g, nil
}

func checkGame(dir string) (*gameInstall, error) {
	g, e := inspectClient(dir)
	if e != nil {
		return nil, fmt.Errorf("%w。请确认已选中原版游戏，等待更新结束或用官方启动器修复后重试", e)
	}
	return g, nil
}

func checkGameCommand(args []string) error {
	if len(args) != 1 || args[0] == "" {
		return fmt.Errorf("用法 check-game 游戏目录或 StarRail.exe 路径")
	}
	p, e := filepath.Abs(args[0])
	if e != nil {
		return e
	}
	if strings.EqualFold(filepath.Base(p), "StarRail.exe") {
		if e = regular(p); e != nil {
			return e
		}
		p = filepath.Dir(p)
	}
	p, e = filepath.EvalSymlinks(p)
	if e != nil {
		return e
	}
	g, e := checkGame(p)
	if e != nil {
		return e
	}
	say("国服 %s · 游戏核心文件与当前 pkg_version 一致。", g.version)
	say("已核对游戏标识和 Windows x64 组件。此检查不会启动游戏。")
	return nil
}
