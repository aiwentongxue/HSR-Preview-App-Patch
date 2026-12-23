package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"syscall"
	"time"
)

var errBusy = errors.New("另一个补丁操作正在运行，请稍后重试")

// A transaction may still be putting the original DLLs back after the game
// exits. Keep the same lock inode and let its owner finish. Never use a PID
// from a journal or infer that an existing .lock file is stale.
func sessionLock(dir string, check func() error, budget time.Duration) (*os.File, error) {
	f, err := lock(dir)
	if !errors.Is(err, errBusy) {
		return f, err
	}
	if err = check(); err != nil {
		return nil, err
	}
	entries, e := os.ReadDir(join(dir, "Sessions"))
	if e != nil || len(entries) == 0 {
		return nil, errBusy
	}
	deadline := time.Now().Add(budget)
	for time.Now().Before(deadline) {
		time.Sleep(200 * time.Millisecond)
		f, err = lock(dir)
		if !errors.Is(err, errBusy) {
			return f, err
		}
	}
	if err = check(); err != nil {
		return nil, err
	}
	return nil, fmt.Errorf("上次启动仍在收尾。请在 Preview 中退出该容器的程序，再用补丁工具的「更多」→「恢复中断的临时映射」")
}

func findGame(out string) (int, error) {
	valid := false
	for _, line := range strings.Split(out, "\n") {
		fields := strings.Fields(line)
		if len(fields) < 2 {
			continue
		}
		id, err := strconv.Atoi(fields[0])
		if err != nil || id < 0 {
			return 0, fmt.Errorf("无法识别进程列表")
		}
		valid = true
		cmd := strings.TrimSpace(strings.TrimPrefix(strings.TrimSpace(line), fields[0]))
		if i := strings.LastIndexAny(cmd, `\/`); i >= 0 {
			cmd = cmd[i+1:]
		}
		if strings.EqualFold(cmd, "StarRail.exe") && id > 0 {
			return id, nil
		}
	}
	if !valid {
		return 0, fmt.Errorf("进程列表为空")
	}
	return 0, nil
}

func gamePID() (int, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
	defer cancel()
	out, e := exec.CommandContext(ctx, "/bin/ps", "-axww", "-o", "pid=,comm=").Output()
	if e != nil {
		return 0, fmt.Errorf("无法确认游戏进程状态")
	}
	return findGame(string(out))
}

func noGame() error {
	id, e := gamePID()
	if e != nil {
		return e
	}
	if id != 0 {
		return fmt.Errorf("StarRail.exe 正在运行，请先退出游戏，等待图形文件还原后再启动")
	}
	return nil
}

// Close only the direct launcher we started. A stopped Wine server can
// strand winewrapper in a wait even after the Windows program disappears.
// Never signal game processes, a process group, or the server itself.
type exitWatch struct {
	lookup   func() (int, error)
	offline  func() bool
	interval time.Duration
	startup  time.Duration
}

func wineWatch(prefix string) exitWatch {
	return exitWatch{gamePID, func() bool { return idle(prefix, 750*time.Millisecond) == nil }, 2 * time.Second, 45 * time.Second}
}

// A live cached game only needs an existence check, not a recurring ps
// subprocess. Re-scan before any action; a reused PID cannot be signalled.
func (w exitWatch) watch(child *os.Process, done <-chan error, signals <-chan os.Signal) error {
	tick := time.NewTicker(w.interval)
	defer tick.Stop()
	start := time.Now()
	var detached, seen, stopping bool
	var pid, clear int
	for {
		select {
		case err := <-done:
			if stopping {
				return fmt.Errorf("Wine 服务意外退出，已结束本次启动等待。请重新运行游戏")
			}
			return err
		case sig := <-signals:
			if sig != syscall.SIGPIPE {
				detached = true
			}
			continue
		case <-tick.C:
		}
		if pid > 0 && syscall.Kill(pid, 0) == nil {
			continue
		}
		id, e := w.lookup()
		if e != nil || id != 0 {
			clear = 0
			if e == nil {
				pid = id
				seen = true
			}
			continue
		}
		if !seen && time.Since(start) < w.startup {
			// A GUI killed without notice can leave us reparented to launchd.
			if (!detached && os.Getppid() != 1) || time.Since(start) < 4*w.interval {
				continue
			}
		}
		if !w.offline() {
			clear = 0
			continue
		}
		clear++
		if clear < 2 {
			continue
		}
		// A restart can race the server check. Recheck the process table.
		if id, e = w.lookup(); e != nil || id != 0 {
			clear = 0
			continue
		}
		select {
		case err := <-done:
			return err
		default:
		}
		if !stopping {
			if e = child.Signal(syscall.SIGTERM); e == nil {
				stopping = true
				logEvent("游戏已退出且容器的 Wine 服务已停止，结束本次启动等待")
			}
		} else {
			// Only our unreaped direct child, after two more independent checks.
			_ = child.Kill()
		}
		clear = 0
	}
}

// A replacement game process can outlive its original launcher. Keep the
// exclusive mapping until it too is gone. On inspection failure leave the
// journal for the existing checked recovery path.
func waitForHandoff(lookup func() (int, error), interval time.Duration) error {
	for {
		pid, e := lookup()
		if e != nil || pid == 0 {
			return e
		}
		for {
			time.Sleep(interval)
			if syscall.Kill(pid, 0) != nil {
				break
			}
		}
	}
}
