# HSR Preview App Patch v1.2.2 源码与构建说明

[完整源码](https://github.com/aiwentongxue/HSR-Preview-App-Patch/tree/v1.2.2) · [源码 ZIP](https://github.com/aiwentongxue/HSR-Preview-App-Patch/archive/refs/tags/v1.2.2.zip) · [构建与测试](https://github.com/aiwentongxue/HSR-Preview-App-Patch/blob/v1.2.2/docs/构建与测试.md)

## 随工具分发的组件

- SwiftUI 界面、Go 启动程序、D3D11 适配层、Metal 辅助模块和图形测试代码位于本仓库。`scripts/build-payload.zsh` 生成适配模块和测试程序，`scripts/build.zsh` 把这些产物嵌入启动程序。
- DXMT 时域超分辨率前端基于 [3Shain/dxmt v0.80](https://github.com/3Shain/dxmt/tree/v0.80/src/nvngx)。适配后的代码位于 `src/dxmt/src/`，接口声明、实现和编译选项随本项目源码提供。
- 微软更新包解码使用 [tinyrange/trex 的 msdelta](https://github.com/tinyrange/trex/tree/6b527388eb11/windows/msdelta)。`go.mod` 固定模块版本为 `v0.0.0-20261211070427-6b527388eb11`，`go.sum` 记录依赖摘要。
- 构建环境为 Apple 芯片 Mac、macOS 27、Xcode 命令行工具、Go 1.27.4、MinGW-w64 14、GCC 16.2 和 Python 3。第三方许可与声明见 [THIRD_PARTY_NOTICES.md](https://github.com/aiwentongxue/HSR-Preview-App-Patch/blob/v1.2.2/THIRD_PARTY_NOTICES.md) 和 [licenses](https://github.com/aiwentongxue/HSR-Preview-App-Patch/tree/v1.2.2/licenses)。

## 在本机取得的组件

CrossOver Preview 及其图形运行库来自使用者安装的官方原版。游戏程序与资源由使用者通过官方启动器安装。

首次生成副本时，安装工具从微软更新目录获取 [KB2670838 x64](https://catalog.s.download.windowsupdate.com/msdownload/update/software/ftpk/2013/02/windows6.1-kb2670838-x64_9f667ff60e80b64cbed2774681302baeaf0fc6a6.msu)。工具先验证 MSU 的 SHA-256，再核对提取的 CAB、DXGI 与配套目录文件。具体摘要见 [components.go](https://github.com/aiwentongxue/HSR-Preview-App-Patch/blob/v1.2.2/components.go)。这些原厂文件不随 DMG 分发。

## 重新构建

在解压后的项目根目录运行以下命令。

```zsh
go mod download
go mod verify
./scripts/build-app.zsh
go test -count=1 ./...
go vet ./...
python3 scripts/package.py
(cd dist && shasum -a 256 -c SHA256SUMS)
```

生成的 DMG 和本地源码包位于 `dist/`。构建过程会更新 `checksums/payload.sha256`，可用 `git diff -- checksums/payload.sha256` 对照发布标签中的组件摘要。Release 的 `SHA256SUMS` 用于核对下载的发行附件。

## 项目许可

原创代码与文档采用以下 MIT 许可证。第三方组件保留各自的版权声明及许可条款。

```text
MIT License

Copyright (c) 2026 aiwentongxue

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

```
