package main

import (
	"fmt"
	"strings"
)

func preference() string {
	b, e := read(join(support, "presentation.txt"))
	if e == nil && strings.TrimSpace(string(b)) == "latency" {
		return "latency"
	}
	return "smooth"
}
func selectProfile(v string) error {
	if v != "latency" && v != "smooth" {
		return fmt.Errorf("请选择 smooth 或 latency")
	}
	if e := write(join(support, "presentation.txt"), []byte(v+"\n")); e != nil {
		return e
	}
	say("已保存 D3DMetal 显示设置，下次启动星穹铁道时生效。")
	return nil
}
func drawables() string {
	if preference() == "latency" {
		return "2"
	}
	return "3"
}
