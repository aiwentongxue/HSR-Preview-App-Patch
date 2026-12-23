# 第三方组件

## 发行包

- 安装工具由 Go 1.27.4 构建。标准库及运行库许可见 [Go BSD License](licenses/go-BSD.txt)。
- 提取微软更新文件使用 [tinyrange/trex](https://github.com/tinyrange/trex/tree/6b527388eb11) 的 `windows/msdelta`、`compression/lzms`、`compression/xpress` 和 `compression/internal/wincontainer`。对应的模块版本和校验值见源码包的 `go.mod` 和 `go.sum`。保留[上游许可](licenses/trex-Apache-2.0.txt)、[NOTICE](licenses/trex-NOTICE)、[第三方说明](licenses/trex-third-party.md)、[格式参考说明](licenses/third-party-format-references.md)及[相关许可](licenses/playback.LICENSE)。上游仓库的完整依赖列表涵盖本工具没有链接的模块。
- Windows 侧辅助程序使用 MinGW-w64 14 及 GCC 16.2 构建。相关文本见 [MinGW-w64](licenses/mingw-w64.txt)、[GCC Runtime Library Exception](licenses/gcc-COPYING.RUNTIME.txt) 和 [GNU GPL v3](licenses/gcc-COPYING3.txt)。
- 补丁工具界面使用 SwiftUI 和 AppKit 构建。`HSRDXMT.dll`、`HSRMetal.dll` 和 `MetalFactory.so` 为适配模块。可在对应版本的源码包中查看构建脚本与实现。

- DXMT 的时域超分辨率前端根据 [3Shain/dxmt v0.80](https://github.com/3Shain/dxmt/tree/v0.80/src/nvngx) 的公开代码和 [D3D11 扩展接口](https://github.com/3Shain/dxmt/blob/v0.80/src/d3d11/d3d11_interfaces.hpp) 构建。Copyright (c) 2023 Feifan He，见 [MIT 许可](licenses/DXMT-MIT.txt)。本版使用活动的 DXMT D3D11 上下文查询和调用 MetalFX，适配 MinGW-w64 编译与系统 DXGI，补充参数检查与资源释放。此模块在副本中命名为 `nvngx.dll`。

## 仅在本机使用的文件

- CrossOver Preview、Wine、CrossArchitecture、Apple D3DMetal、DXMT 及相关运行库来自用户本机的原版 CrossOver Preview 安装。运行时读取所选 Preview 的运行库。
- Microsoft KB2670838 x64 由安装器直接从微软更新目录下载，或由用户指定离线包。安装器只使用按清单还原的原始 DXGI 文件和对应目录文件。
- 《崩坏：星穹铁道》的程序、资源和账户来自本机游戏。

以上原厂程序、微软安装包、游戏素材、账户、个人注册表及游戏截图均不随补丁工具或源码包分发。各产品名称及商标归各自权利人所有。
