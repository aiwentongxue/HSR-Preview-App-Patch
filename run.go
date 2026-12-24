package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// Preview reads from pipes when the Run Command window is open. A background
// updater can outlive winewrapper. Forward its output until the game exits,
// without passing the GUI's pipe handles to any long-lived Wine services.
type forwarded struct{ file *os.File }

func (w forwarded) Write(b []byte) (int, error) {
	n, e := w.file.Write(b)
	if errors.Is(e, syscall.EPIPE) {
		return len(b), nil
	}
	return n, e
}

func runWithOutput(cmd *exec.Cmd, w exitWatch, signals <-chan os.Signal) error {
	cmd.Stdout = forwarded{os.Stdout}
	cmd.Stderr = forwarded{os.Stderr}
	cmd.WaitDelay = 700 * time.Millisecond
	if e := cmd.Start(); e != nil {
		return e
	}
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	e := w.watch(cmd.Process, done, signals)
	if errors.Is(e, exec.ErrWaitDelay) && cmd.ProcessState != nil && cmd.ProcessState.Success() {
		return nil
	}
	return e
}

func windows(p string) string { return "Z:" + strings.ReplaceAll(p, "/", `\`) }
func diskPath(p, name string) (string, error) {
	if name == "" || strings.ContainsAny(name, "\r\n\x00") {
		return "", fmt.Errorf("路径无效")
	}
	name = strings.ReplaceAll(name, `\`, "/")
	if len(name) >= 3 && name[1:3] == ":/" {
		letter := strings.ToLower(name[:1])
		if letter < "a" || letter > "z" {
			return "", fmt.Errorf("无效的盘符")
		}
		base, e := filepath.EvalSymlinks(join(p, "dosdevices", letter+":"))
		if e != nil {
			return "", e
		}
		name = join(base, filepath.Clean(name[2:]))
	}
	if !filepath.IsAbs(name) {
		return "", fmt.Errorf("请在 Preview 中选择 StarRail.exe 的完整路径")
	}
	if e := regular(name); e != nil {
		return "", e
	}
	return filepath.EvalSymlinks(name)
}
func gamePath(p, name string, opts []string) (*gameInstall, error) {
	if strings.EqualFold(name, "StarRail.exe") {
		wd, _ := os.Getwd()
		for i := 0; i+1 < len(opts); i++ {
			if opts[i] == "--workdir" {
				wd = opts[i+1]
				break
			}
		}
		name = wd + "/" + name
	}
	path, e := diskPath(p, name)
	if e != nil {
		return nil, e
	}
	if !strings.EqualFold(filepath.Base(path), "StarRail.exe") {
		return nil, fmt.Errorf("请直接选择 StarRail.exe")
	}
	return checkGame(filepath.Dir(path))
}
func doctor(args []string) error {
	if len(args) != 2 || args[0] != "--bottle" || !filepath.IsLocal(args[1]) || filepath.Base(args[1]) != args[1] || args[1] == "." {
		return fmt.Errorf("用法 doctor --bottle 容器名")
	}
	if _, e := verifyInstall(app, true); e != nil {
		return e
	}
	cmd := exec.Command(join(cx, "bin/wine"), "--bottle", args[1], "--no-gui", "--ux-app", join(cx, lib, "hsr-run"), "session", "diagnose")
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr
	return cmd.Run()
}

// Preserve Preview's per-bottle DLSS switch. Only the DXMT route needs a
// private NGX frontend, bound to the current D3D11 context and its MetalFX
// capability. Never route a DXMT device through Apple's D3DMetal NGX module.
func graphicsEnvironment(s session, pool, queue, sync string) []string {
	overrides := "dxgi=n;d3d11=n,b"
	if s.TemporalDXMT {
		overrides += ";nvngx=n"
	}
	env := append(os.Environ(),
		"HSR_CX_ROOT="+windows(cx), "CX_GRAPHICS_BACKEND="+s.Backend,
		"CX_X86_EMULATOR=crossarch", "WINEDLLOVERRIDES="+overrides,
		"WINEMSYNC="+sync, "D3DM_MTL4=1",
		"HSR_DRAWABLES="+pool, "HSR_QUEUE_DEPTH="+queue)
	if s.Backend == "dxmt" {
		env = append(env, "D3DM_ENABLE_METALFX=0")
	}
	return env
}

func runSession(args []string) (err error) {
	myself, e := os.Executable()
	if e != nil {
		return e
	}
	if myself != join(cx, lib, "hsr-run") || os.Getenv("CX_ROOT") != cx || os.Getenv("WINELOADER") != join(cx, loader) || os.Getenv("WINEWRAPPER") != join(cx, wrapper) {
		return fmt.Errorf("请通过匹配的 CrossOver Preview 启动")
	}
	p := os.Getenv("WINEPREFIX")
	if !filepath.IsAbs(p) || p != filepath.Clean(p) {
		return fmt.Errorf("容器路径无效")
	}
	config, e := getconf(p)
	if e != nil {
		return e
	}
	if e = validateBottle(config); e != nil {
		return e
	}
	backend := strings.ToLower(os.Getenv("CX_GRAPHICS_BACKEND"))
	if !supported(backend) {
		backend = mode(config)
	}
	if !supported(backend) {
		return fmt.Errorf("请在容器图形设置中选择 D3DMetal 或 DXMT")
	}
	diagnostic := len(args) == 1 && args[0] == "diagnose"
	var opts, extra []string
	var game *gameInstall
	var exePath string
	if !diagnostic {
		if len(args) < 6 || args[1] != join(cx, loader) || args[2] != join(cx, wrapper) {
			return fmt.Errorf("无法识别 Preview 命令")
		}
		n, e := strconv.Atoi(args[0])
		if e != nil || n < 3 || n > len(args)-3 || args[n+1] != "--" || (args[n] != "--run" && args[n] != "--start") {
			return fmt.Errorf("Preview 启动参数格式不符")
		}
		opts = args[3:n]
		if game, e = gamePath(p, args[2+n], opts); e != nil {
			return e
		}
		extra = args[3+n:]
		exePath = windows(game.exe)
		// Keep the drive the player selected in Preview, e.g. D:\Games\...
		requested := strings.ReplaceAll(args[2+n], "/", `\`)
		if len(requested) > 3 && requested[1:3] == `:\` {
			exePath = requested
		}
	}
	l, e := sessionLock(support, noGame, 12*time.Second)
	if e != nil {
		return e
	}
	defer l.Close()
	if e = noGame(); e != nil {
		return e
	}
	if e = recoverAll(); e != nil {
		return e
	}
	if _, e = verifyInstall(app, false); e != nil {
		return e
	}
	if e = available(p); e != nil {
		return e
	}
	if game != nil {
		if e = game.unchanged(); e != nil {
			return e
		}
	}
	// Do not abandon a live game if Preview exits before its Wine child.
	signals := make(chan os.Signal, 4)
	signal.Notify(signals, syscall.SIGINT, syscall.SIGHUP, syscall.SIGTERM, syscall.SIGPIPE)
	defer signal.Stop(signals)
	s, e := prepare(p, backend)
	if e != nil {
		return e
	}
	defer func() {
		if x := noGame(); x != nil {
			err = fmt.Errorf("游戏仍在运行。退出后执行 recover (%w)", x)
			return
		}
		if x := s.undo(); x != nil {
			err = fmt.Errorf("请在退出后执行 recover (%w)", x)
		}
	}()
	pool := drawables()
	// Blocking until every present is submitted caused sustained GPU downclocking
	// in the tested 5K scene. Allow one frame of CPU/GPU overlap.
	queue := "1"
	sync := "0"
	env := mediaEnvironment(graphicsEnvironment(s, pool, queue, sync), cx, support)
	run := func(argv []string) *exec.Cmd {
		cmd := exec.Command(join(cx, loader), append([]string{join(cx, wrapper)}, argv...)...)
		cmd.Env = env
		return cmd
	}
	if diagnostic {
		for _, t := range []struct {
			name       string
			argv, need []string
		}{
			{videoProbe, []string{windows(join(cx, lib, "tests", videoFixture)), "2560", "1440", "24", "YUY2"}, []string{"MFT inputs=24 outputs=24 changes=23 "}},
			{"HSRGPU.exe", []string{"11", "adapter", `C:\windows\system32\dxgi.dll`}, []string{"rgba_pixels_verified=1024", "wine_path.hit=1", "image.hit=1"}},
			{"HSRTemporal.exe", nil, []string{"temporal_color_readback=passed"}},
			{"HSRWindow.exe", []string{"original-hwnd", "hidden"}, []string{"backbuffer_pixels_verified=133532/133532", "backbuffer_pixels_verified=96000/96000", "frames=72"}},
		} {
			if t.name == "HSRTemporal.exe" && !s.TemporalDXMT {
				continue
			}
			cmd := run(append([]string{"--run", "--", windows(join(cx, lib, "tests", t.name))}, t.argv...))
			ctx, cancel := context.WithTimeout(context.Background(), 45*time.Second)
			bounded := exec.CommandContext(ctx, cmd.Path, cmd.Args[1:]...)
			bounded.Env = cmd.Env
			if t.name == videoProbe {
				bounded.Env = append(bounded.Env, "GST_DEBUG=GST_ELEMENT_FACTORY:4", "GST_DEBUG_NO_COLOR=1")
			}
			bounded.WaitDelay = 2 * time.Second
			out, e := bounded.CombinedOutput()
			expired := ctx.Err() != nil
			cancel()
			if expired {
				return fmt.Errorf("%s 自检超时，请检查副本路径和容器状态", t.name)
			}
			if errors.Is(e, exec.ErrWaitDelay) && bounded.ProcessState != nil && bounded.ProcessState.Success() {
				e = nil
			}
			if e != nil {
				return fmt.Errorf("%s 未通过自检 (%w) %.400s", t.name, e, out)
			}
			for _, n := range t.need {
				if !strings.Contains(string(out), n) {
					return fmt.Errorf("%s 自检缺少 %s", t.name, n)
				}
			}
			if t.name == videoProbe {
				if err := checkVideoTrace(string(out)); err != nil {
					return err
				}
				say("%s H.264 通过 avdec_h264 · 2560×1440 · 24 帧连续变化，前两帧内输出首帧", backend)
				continue
			}
			say("%s %s 通过 %s", backend, t.name, strings.Join(t.need, " "))
		}
		return nil
	}
	argv := launchArguments(opts, exePath, backend, extra)
	info := fmt.Sprintf("%s %s %s", game.version, filepath.Base(p), backend)
	if backend == "d3dmetal" {
		info += " Metal4 drawable=" + pool + " queue=" + queue
	} else {
		info += " -disable-gpu-skinning"
	}
	if s.TemporalDXMT || (backend == "d3dmetal" && os.Getenv("D3DM_ENABLE_METALFX") == "1") {
		info += " DLSS开关=开"
	} else {
		info += " DLSS开关=关"
	}
	if e = game.unchanged(); e != nil {
		return e
	}
	logEvent("直接启动 " + info + " msync=" + sync + " H.264首选=avdec_h264")
	cmd := run(argv)
	cmd.Dir = filepath.Dir(game.exe)
	e = runWithOutput(cmd, wineWatch(p), signals)
	if handoff := waitForHandoff(gamePID, 2*time.Second); handoff != nil {
		return handoff
	}
	logEvent(fmt.Sprintf("进程结束 %s (%v)", info, e))
	return e
}

func launchArguments(opts []string, exePath, backend string, extra []string) []string {
	// The original executable runs directly under winewrapper, never through a
	// second Windows launcher. Keep user arguments, replacing only wait/working dir.
	// The default --run waits for StarRail.exe itself. A web view or crash
	// reporter must not extend the lifetime of the mapping indefinitely.
	var argv []string
	for i := 0; i < len(opts); i++ {
		switch opts[i] {
		case "--no-wait", "--wait-children", "--wait", "--no-convert":
			continue
		case "--workdir", "--start-verb", "--start-class", "--start-mime":
			i++
			continue
		default:
			argv = append(argv, opts[i])
		}
	}
	argv = append(argv, "--workdir", exePath[:strings.LastIndex(exePath, `\`)+1], "--run", "--", exePath)
	argv = append(argv, gameArguments(backend, extra)...)
	return argv
}

// The DXMT session occasionally presents malformed skinned geometry for a
// single frame. Request Unity's CPU skinning path for this game and backend.
// No boot.config or other on-disk game preference is changed.
func gameArguments(backend string, supplied []string) []string {
	out := append([]string(nil), supplied...)
	add := func(flag string) {
		for _, v := range out {
			if strings.EqualFold(v, flag) {
				return
			}
		}
		out = append(out, flag)
	}
	add("-force-d3d11")
	if backend == "dxmt" {
		add("-disable-gpu-skinning")
	}
	return out
}
