package main

import (
	"bytes"
	"context"
	"encoding/csv"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

// A finished game may leave the WebView updater and Wine services running.
// Only allow a known set of background services in the target bottle. Never
// terminate applications or change the services registered in the bottle.
func backgroundOnly(output []byte) error {
	rows := csv.NewReader(bytes.NewReader(output))
	rows.FieldsPerRecord = 5
	seenTaskList := false
	seenWrapper := false
	for {
		row, e := rows.Read()
		if e == io.EOF {
			break
		}
		if e != nil {
			return fmt.Errorf("无法判定容器内的进程")
		}
		switch strings.ToLower(row[0]) {
		case "services.exe", "winedevice.exe", "svchost.exe", "plugplay.exe", "rpcss.exe", "lsass.exe", "conhost.exe", "microsoftedgeupdate.exe":
		case "winewrapper.exe":
			if seenWrapper {
				return fmt.Errorf("容器内还有其他启动命令")
			}
			seenWrapper = true
		case "tasklist.exe":
			if seenTaskList {
				return fmt.Errorf("容器内还有其他检查命令")
			}
			seenTaskList = true
		default:
			return fmt.Errorf("请先退出当前容器内的 %s，再运行星穹铁道", row[0])
		}
	}
	if !seenTaskList || !seenWrapper {
		return fmt.Errorf("未能确认容器空闲")
	}
	return nil
}

// Preview may start a short-lived Wine service when the user first selects
// the bottle. If it exits during tasklist, wait for the server *itself* to
// report idle. Never assume an unsuccessful tasklist means no clients.
func waitForClients(wait func(time.Duration) error, inspect func() error) error {
	if wait(2500*time.Millisecond) == nil {
		return nil
	}
	e := inspect()
	if e == nil {
		return nil
	}
	if wait(14*time.Second) == nil {
		return nil
	}
	return e
}
func available(p string) error {
	return waitForClients(func(t time.Duration) error { return idle(p, t) }, func() error { return checkClients(p) })
}
func checkClients(p string) error {
	m := manifest("preview")
	for name, hash := range map[string]string{join(cx, loader): m[loader], join(cx, wrapper): m[wrapper], join(p, system32, "tasklist.exe"): m["lib/wine/aarch64-windows/tasklist.exe"]} {
		if e := check(name, hash); e != nil {
			return e
		}
	}
	ctx, cancel := context.WithTimeout(context.Background(), 12*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, join(cx, loader), join(cx, wrapper), "--run", "--", `C:\windows\system32\tasklist.exe`, "/fo", "csv", "/nh")
	cmd.Dir = join(p, system32)
	cmd.Env = append(os.Environ(), "WINEPREFIX="+p, "WINEMSYNC=0", "CX_ROOT="+cx, "CX_BOTTLE="+filepath.Base(p))
	cmd.WaitDelay = 2 * time.Second
	output, e := cmd.Output()
	if e != nil {
		return fmt.Errorf("请在 Preview 退出此容器的程序再试 (%v)", e)
	}
	return backgroundOnly(output)
}
