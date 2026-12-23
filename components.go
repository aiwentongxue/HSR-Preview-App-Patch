package main

import (
	"context"
	"fmt"
	"os"
	"os/exec"
	"time"

	"github.com/tinyrange/trex/windows/msdelta"
)

const (
	updateName = "windows6.1-kb2670838-x64_9f667ff60e80b64cbed2774681302baeaf0fc6a6.msu"
	updateURL  = "https://catalog.s.download.windowsupdate.com/msdownload/update/software/ftpk/2013/02/" + updateName
	msuSHA     = "9fe71e7dcd2280ce323880b075ade6e56c49b68fc702a9b4c0a635f0f1fb9db8"
	cabSHA     = "470b9ab769a46bbd1acc5e352156e2173a57cbbff03ff6f950d0989d9a150fbc"
	catSHA     = "e59ec2c6a158da46bdd6b46cd86f6f744d9e5ad337e497c825c73a6b531ab2ec"
	dxgiSHA    = "f38029c8b36efd46b1f6cca0089ff4efb0ab246497e38edff6a67fac804d4a97"
	catalog    = "catroot/{127d0a1d-4ef2-11d1-8608-00c04fc295ee}/msft-kb2670838-graphics.cat"
	system32   = "drive_c/windows/system32"
)

func download(cache, local string) (string, error) {
	if local != "" {
		return local, check(local, msuSHA)
	}
	if e := folder(cache, true); e != nil {
		return "", e
	}
	p := join(cache, updateName)
	if !noEntry(p) {
		if e := check(p, msuSHA); e == nil {
			say("已校验本机缓存的微软组件。")
			return p, nil
		} else if e = regular(p); e != nil {
			return "", e
		}
	}
	t, e := os.MkdirTemp(cache, "fetch-")
	if e != nil {
		return "", e
	}
	defer os.RemoveAll(t)
	f := join(t, "package.msu")
	say("从微软更新目录下载 KB2670838 x64（约 12 MB）…")
	ctx, cancel := context.WithTimeout(context.Background(), 130*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, "/usr/bin/curl", "-q", "-fsSL", "--proto", "=https", "--proto-redir", "=https", "--retry", "1", "--max-time", "60", "--connect-timeout", "12", "--max-filesize", "15000000", "-o", f, updateURL)
	if e = cmd.Run(); e != nil {
		return "", fmt.Errorf("下载失败 (%v)，可用 --msu 指定离线包 %s", e, updateName)
	}
	if e = check(f, msuSHA); e != nil {
		return "", e
	}
	if e = os.Rename(f, p); e != nil {
		return "", e
	}
	return p, nil
}

func extract(file, entry string) ([]byte, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 25*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, join(cx, "bin/cabextract"), "-q", "-p", "-F", entry, file)
	b, e := cmd.Output()
	if e != nil || len(b) == 0 {
		return nil, fmt.Errorf("无法提取 %s (%v)", entry, e)
	}
	return b, nil
}

// The MSU is not bundled. Decode its original, unmodified files by following
// the four dependencies from the package manifests. Validate each result.
func microsoft(msu, tmp string) (dll, cat []byte, err error) {
	if err = check(msu, msuSHA); err != nil {
		return
	}
	raw, e := extract(msu, "Windows6.1-KB2670838-x64.cab")
	if e != nil {
		return nil, nil, e
	}
	if sha(raw) != cabSHA {
		return nil, nil, fmt.Errorf("微软 CAB 校验不符")
	}
	cab := join(tmp, "graphics.cab")
	if e = write(cab, raw); e != nil {
		return nil, nil, e
	}
	cat, e = extract(cab, "win8ip-microsoft-windows-graphics-package~31bf3856ad364e35~amd64~~7.1.7601.16492.cat")
	if e != nil {
		return nil, nil, e
	}
	if sha(cat) != catSHA {
		return nil, nil, fmt.Errorf("微软目录校验不符")
	}
	for _, s := range []struct {
		chunk string
		size  uint64
		hash  string
	}{
		{"0", 3419136, "82dc3ddb8c3441ef2de0eb43ed187bc56b747e422a2f240cd33c978356746a7d"},
		{"1", 3928064, "663f1d59ec1c014b9ea47a6cef71b3d43579e9759a82f3ee2cbd80b8c6d9e85f"},
		{"13", 1887232, "877db57223760608c0724481329f5ceb9f6f471c9137c75145893deb090a3af0"},
		{"21", 363008, dxgiSHA},
	} {
		delta, e := extract(cab, s.chunk)
		if e != nil {
			return nil, nil, e
		}
		dll, e = msdelta.ApplyBounded(dll, delta, s.size)
		if e != nil || len(dll) != int(s.size) || sha(dll) != s.hash {
			return nil, nil, fmt.Errorf("微软组件 %s 提取或校验失败 (%v)", s.chunk, e)
		}
	}
	return dll, cat, nil
}
