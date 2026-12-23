package main

import (
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"syscall"
	"time"
)

const (
	version     = "1.2.1"
	product     = "HSR-Preview-App-Patch"
	build       = "27.0.0.41428"
	runtimePath = "Contents/SharedSupport/CrossOver"
	appName     = "CrossOver Preview.app"
	lib         = "lib/hsr"
	loader      = "lib/wine/aarch64-unix/wine.app/Contents/MacOS/wine"
	wrapper     = "lib/wine/aarch64-windows/winewrapper.exe"
)

var (
	app            = join("/Applications", appName)
	cx             = join(app, runtimePath)
	support, cache string
)

func say(f string, a ...any) { fmt.Printf(f+"\n", a...) }
func jsonFile(name string, v any) error {
	b, e := json.MarshalIndent(v, "", "  ")
	if e != nil {
		return e
	}
	return write(name, append(b, '\n'))
}
func readJSON(name string, v any) error {
	b, e := read(name)
	if e != nil {
		return e
	}
	return json.Unmarshal(b, v)
}
func logEvent(s string) {
	if folder(support, true) != nil {
		return
	}
	f, e := os.OpenFile(join(support, "session.log"), os.O_APPEND|os.O_CREATE|os.O_WRONLY|syscall.O_NOFOLLOW, 0600)
	if e != nil {
		return
	}
	defer f.Close()
	fmt.Fprintln(f, time.Now().Format(time.RFC3339), strings.ReplaceAll(s, "\n", " "))
}
func main() {
	syscall.Umask(0077)
	if e := run(os.Args[1:]); e != nil {
		var ex *exec.ExitError
		if len(os.Args) > 1 && os.Args[1] == "session" && support != "" {
			logEvent("失败 " + e.Error())
		}
		fmt.Fprintln(os.Stderr, "HSR Preview App Patch ·", e)
		if errors.As(e, &ex) && ex.ExitCode() > 0 {
			os.Exit(ex.ExitCode())
		}
		os.Exit(1)
	}
}
func run(args []string) error {
	if len(args) == 0 || args[0] == "--help" || args[0] == "-h" || args[0] == "help" {
		say("HSR Preview App Patch %s · 国服 PC · CrossOver Preview %s", version, build)
		say("可在操作名后加 --app 路径，默认使用 /Applications/CrossOver Preview.app")
		say("install [--msu 文件]   只在原版旁生成独立副本（不覆盖）\nupgrade [--msu 文件]   备份并更新已验证的 v1.0.0、v1.1.0 或 v1.2.0 副本\ncheck-game 路径        只读核对当前游戏目录或 StarRail.exe\nstatus                 检查官方原版与副本\nrecover                空闲时恢复中断的临时映射\nprofile smooth|latency  D3DMetal 流畅优先或低延迟\ndoctor --bottle 名称   用副本进行离线图形测试")
		return nil
	}
	if os.Geteuid() == 0 {
		return fmt.Errorf("请用当前用户运行，无需 sudo")
	}
	home, e := os.UserHomeDir()
	if e != nil {
		return e
	}
	support = join(home, "Library/Application Support", product)
	cache = join(home, "Library/Caches/HSR-Preview-Patch")
	if args[0] == "check-game" {
		return checkGameCommand(args[1:])
	}
	if args[0] == "session" {
		exe, err := os.Executable()
		if err != nil {
			return err
		}
		suffix := "/" + join(runtimePath, lib, "hsr-run")
		if !strings.HasSuffix(exe, suffix) {
			return fmt.Errorf("请使用 App 内的运行组件")
		}
		app = strings.TrimSuffix(exe, suffix)
		cx = root(app)
		return runSession(args[1:])
	}
	if len(args) > 1 && args[1] == "--app" {
		if len(args) < 3 || args[2] == "" {
			return fmt.Errorf("请选择 Preview.app")
		}
		a, err := filepath.Abs(args[2])
		if err != nil {
			return err
		}
		if !strings.EqualFold(filepath.Ext(a), ".app") || strings.ContainsAny(a, "\n\r:") {
			return fmt.Errorf("请选择 Preview.app")
		}
		if err = folder(a, false); err != nil {
			return err
		}
		app = a
		cx = root(a)
		args = append([]string{args[0]}, args[3:]...)
	}
	if args[0] == "profile" && len(args) == 2 {
		return selectProfile(args[1])
	}
	if args[0] == "doctor" || args[0] == "recover" {
		app = copyPath(app)
		cx = root(app)
	}
	if args[0] == "doctor" {
		return doctor(args[1:])
	}
	var msu string
	if args[0] == "install" || args[0] == "upgrade" {
		f := flag.NewFlagSet(args[0], flag.ContinueOnError)
		f.StringVar(&msu, "msu", "", "离线微软 MSU")
		if e = f.Parse(args[1:]); e != nil {
			return e
		}
		if f.NArg() != 0 {
			return fmt.Errorf("不支持的参数")
		}
		if msu != "" {
			msu, e = filepath.Abs(msu)
			if e != nil {
				return e
			}
		}
	} else if len(args) > 1 {
		return fmt.Errorf("意外的参数")
	}
	if args[0] == "status" {
		return status()
	}
	if args[0] != "recover" && args[0] != "install" && args[0] != "upgrade" {
		return fmt.Errorf("未知操作，请查看 --help")
	}
	l, e := lock(support)
	if e != nil {
		return e
	}
	defer l.Close()
	if args[0] == "upgrade" {
		return upgrade(msu)
	}
	if args[0] == "install" {
		return install(msu)
	}
	if _, e = verifyInstall(app, true); e != nil {
		return e
	}
	if e = recoverAll(); e != nil {
		return e
	}
	say("没有待恢复的临时映射。")
	return nil
}

var idPattern = regexp.MustCompile(`^[0-9A-F]{8}(-[0-9A-F]{4}){3}-[0-9A-F]{12}$`)

func sectionKey(conf, section, key string) string {
	active := false
	for _, s := range strings.Split(conf, "\n") {
		t := strings.TrimSpace(s)
		if strings.HasPrefix(t, "[") {
			active = t == "["+section+"]"
			continue
		}
		k, v, ok := strings.Cut(t, "=")
		if active && ok && strings.TrimSpace(k) == `"`+key+`"` {
			return strings.Trim(strings.TrimSpace(v), `"`)
		}
	}
	return ""
}
func getconf(p string) (string, error) { b, e := read(join(p, "cxbottle.conf")); return string(b), e }
func bottleID(c string) string         { return sectionKey(c, "Bottle", "BottleID") }
func mode(c string) string {
	return strings.ToLower(sectionKey(c, "EnvironmentVariables", "CX_GRAPHICS_BACKEND"))
}
func supported(s string) bool { return s == "dxmt" || s == "d3dmetal" }
func validateBottle(c string) error {
	for k, v := range map[string]string{"Version": build, "Preview": "1", "WineArch": "arm64", "Template": "win10_64"} {
		if sectionKey(c, "Bottle", k) != v {
			return fmt.Errorf("需要 Preview %s 的 ARM64 Windows 10 模板（%s 应为 %s）", build, k, v)
		}
	}
	if !idPattern.MatchString(bottleID(c)) {
		return fmt.Errorf("源容器标识无效")
	}
	return nil
}
func noGame() error {
	lines, e := exec.Command("/bin/ps", "-axo", "comm=").Output()
	if e != nil {
		return fmt.Errorf("无法确认游戏进程状态")
	}
	for _, s := range strings.Split(string(lines), "\n") {
		if strings.HasSuffix(strings.ToLower(strings.TrimSpace(s)), "starrail.exe") {
			return fmt.Errorf("检测到正在运行的 StarRail.exe，请先正常退出游戏")
		}
	}
	return nil
}
