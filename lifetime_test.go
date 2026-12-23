package main

import (
	"errors"
	"os"
	"os/exec"
	"slices"
	"strings"
	"syscall"
	"testing"
	"time"
)

func TestGameProcessIdentity(t *testing.T) {
	for _, tc := range []struct {
		listing string
		want    int
	}{
		{"    1 /sbin/launchd\n  42 Z:\\Windows Games\\Star Rail Game\\StarRail.exe\n", 42},
		{"21 /Games/星穹铁道/sTaRrAIl.exe\n", 21},
		{"48 StarRail.exe\n", 48},
		{"46 /path/OtherStarRail.exe\n55 StarRail.exe.bak\n12 StarRail.exe helper\n76 /bin/winewrapper.exe\n", 0},
	} {
		pid, e := findGame(tc.listing)
		ok(t, e)
		if pid != tc.want {
			t.Fatalf("%q got %d", tc.listing, pid)
		}
	}
	for _, listing := range []string{"", "ps unavailable", "12"} {
		_, e := findGame(listing)
		fail(t, e)
	}
}

func TestWaitOnlyForSelectedGame(t *testing.T) {
	exe := `D:\Star Rail Game\StarRail.exe`
	args := launchArguments([]string{"--wait-children", "--workdir", `X:\`, "--no-wait", "--wait", "--start-verb", "open", "--no-convert", "--other"}, exe, "dxmt", []string{"--wait-children", "a b"})
	want := []string{"--other", "--workdir", `D:\Star Rail Game\`, "--run", "--", exe, "--wait-children", "a b", "-force-d3d11", "-disable-gpu-skinning"}
	if !slices.Equal(args, want) {
		t.Fatalf("lost or leaked wait flags: %q", args)
	}
}

func TestSessionLockNeverStealsOrReplaces(t *testing.T) {
	dir := temp(t)
	held, e := lock(dir)
	ok(t, e)
	defer held.Close()
	old, e := held.Stat()
	ok(t, e)
	idle := func() error { return nil }
	_, e = sessionLock(dir, idle, time.Second)
	if !errors.Is(e, errBusy) {
		t.Fatalf("non-session lock: %v", e)
	}
	ok(t, folder(join(dir, "Sessions", "active"), true))
	active := errors.New("a game is running")
	_, e = sessionLock(dir, func() error { return active }, time.Second)
	if !errors.Is(e, active) {
		t.Fatalf("lost live-game reason: %v", e)
	}
	_, e = sessionLock(dir, idle, 10*time.Millisecond)
	if e == nil || !strings.Contains(e.Error(), "恢复中断的临时映射") {
		t.Fatalf("timeout: %v", e)
	}
	if _, e = lock(dir); !errors.Is(e, errBusy) {
		t.Fatalf("existing holder lost lock: %v", e)
	}
	// Release only after contention has been detected.
	released := make(chan error, 1)
	got, e := sessionLock(dir, func() error { released <- held.Close(); return nil }, time.Second)
	ok(t, e)
	defer got.Close()
	ok(t, <-released)
	current, e := got.Stat()
	ok(t, e)
	if !os.SameFile(old, current) {
		t.Fatal("lock file was replaced")
	}
}

func TestLauncherKeepsLiveAndUnknownSessions(t *testing.T) {
	for _, tc := range []string{"game", "server", "lookup failure", "startup", "relaunch", "single offline probe"} {
		t.Run(tc, func(t *testing.T) {
			sig := make(chan os.Signal, 1)
			sig <- syscall.SIGTERM
			n, probes := 0, 0
			w := exitWatch{interval: 10 * time.Millisecond, lookup: func() (int, error) {
				n++
				switch tc {
				case "game":
					return os.Getpid(), nil
				case "lookup failure":
					return 0, errors.New("no process list")
				case "relaunch":
					if n >= 3 {
						return os.Getpid(), nil
					}
				}
				return 0, nil
			}, offline: func() bool {
				probes++
				return tc != "server" && (tc != "single offline probe" || probes%2 == 1)
			}}
			if tc == "startup" {
				sig = nil
				w.startup = time.Minute
			}
			cmd := exec.Command("/bin/sleep", "0.22")
			ok(t, runWithOutput(cmd, w, sig))
			if n == 0 {
				t.Fatal("watch never checked the client")
			}
			if (tc == "game" || tc == "lookup failure" || tc == "startup") && probes > 0 {
				t.Fatal("unexpected server probe")
			}
			if tc == "relaunch" && (probes != 2 || n < 3) {
				t.Fatal("did not re-check for a relaunch")
			}
		})
	}
}

func TestOrphanedLauncherReleasesLock(t *testing.T) {
	old := support
	support = temp(t)
	t.Cleanup(func() { support = old })
	original, e := lock(support)
	ok(t, e)
	defer original.Close()
	sig := make(chan os.Signal, 1)
	sig <- syscall.SIGHUP
	n := 0
	w := exitWatch{interval: 10 * time.Millisecond, startup: time.Minute,
		lookup:  func() (int, error) { return 0, nil },
		offline: func() bool { n++; return n != 2 },
	}
	cmd := exec.Command("/bin/sleep", "3")
	e = runWithOutput(cmd, w, sig)
	if e == nil || !strings.Contains(e.Error(), "Wine") || n < 4 || cmd.ProcessState.Sys().(syscall.WaitStatus).Signal() != syscall.SIGTERM {
		t.Fatalf("missing consecutive confirmations or wrong termination: %d %v %v", n, e, cmd.ProcessState)
	}
	ok(t, original.Close())
	next, e := lock(support)
	ok(t, e)
	ok(t, next.Close())
}

func TestLauncherOutputAndExitStatus(t *testing.T) {
	w := exitWatch{interval: time.Hour}
	cmd := exec.Command("/bin/sh", "-c", "exit 23")
	var ex *exec.ExitError
	if e := runWithOutput(cmd, w, nil); !errors.As(e, &ex) || ex.ExitCode() != 23 {
		t.Fatalf("exit status changed: %v", e)
	}
	start := time.Now()
	ok(t, runWithOutput(exec.Command("/bin/sh", "-c", "/bin/sleep 3 & exit 0"), w, nil))
	if time.Since(start) > 2*time.Second {
		t.Fatal("inherited pipes kept the launcher alive")
	}
}

func TestHandoffWaitsAndFailsClosed(t *testing.T) {
	cmd := exec.Command("/bin/sleep", "0.13")
	ok(t, cmd.Start())
	result := make(chan error, 1)
	go func() { result <- cmd.Wait() }()
	n := 0
	ok(t, waitForHandoff(func() (int, error) {
		n++
		if n == 1 {
			return cmd.Process.Pid, nil
		}
		return 0, nil
	}, 5*time.Millisecond))
	ok(t, <-result)
	if n != 2 {
		t.Fatal("replacement was not rechecked")
	}
	fail(t, waitForHandoff(func() (int, error) { return 0, errors.New("ps failed") }, time.Millisecond))
}
