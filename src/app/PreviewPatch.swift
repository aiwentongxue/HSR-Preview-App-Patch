import AppKit
import SwiftUI
import UniformTypeIdentifiers

@MainActor final class Patch: ObservableObject {
    enum State { case checking, original, upgrade, installed, error }
    @Published var state: State = .checking
    @Published var application = URL(fileURLWithPath: UserDefaults.standard.string(forKey: "officialPreview") ?? "/Applications/CrossOver Preview.app")
    @Published var working = false
    @Published var progress = ""
    @Published var feedback = ""
    @Published var detail = ""
    @Published var profile = "smooth"
    @Published var upgradeTitle = "可更新副本"
    let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? ""
    var installed: Bool { state == .installed }
    var valid: Bool { installed || state == .original || state == .upgrade }
    var title: String {
        if working { return progress }
        switch state {
        case .checking: return "正在检查"
        case .original: return "官方原版已验证"
        case .installed: return "副本已就绪 · v\(version)"
        case .upgrade: return upgradeTitle
        case .error: return "需要检查"
        }
    }
    var helper: URL { Bundle.main.bundleURL.appendingPathComponent("Contents/Helpers/hsr-preview-app-patch") }
    var dataFolder: URL {
        FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support/HSR-Preview-App-Patch")
    }
    var copy: URL { application.deletingLastPathComponent().appendingPathComponent("CrossOver Preview-HSR.app") }
    var receipt: URL { copy.appendingPathComponent("Contents/SharedSupport/CrossOver/lib/hsr/install.json") }
    func select() {
        let panel = NSOpenPanel()
        panel.title = "选择官方原版 CrossOver Preview"
        panel.allowedContentTypes = [.applicationBundle]
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        panel.directoryURL = application.deletingLastPathComponent()
        panel.prompt = "选择"
        if panel.runModal() == .OK, let url = panel.url {
            application = url
            check()
        }
    }
    func chooseGame() {
        let panel = NSOpenPanel()
        panel.title = "检查游戏文件"
        panel.prompt = "检查"
        panel.message = "选择游戏目录里的 StarRail.exe。仅核对当前核心文件，不会启动游戏。"
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        if let exe = UTType(filenameExtension: "exe") { panel.allowedContentTypes = [exe] }
        if panel.runModal() == .OK, let url = panel.url {
            execute("check-game", game: url)
        }
    }
    func check() {
        let url = dataFolder.appendingPathComponent("presentation.txt")
        let text = try? String(contentsOf: url, encoding: .utf8)
        profile = text?.trimmingCharacters(in: .whitespacesAndNewlines) == "latency" ? "latency" : "smooth"
        execute("status")
    }
    func execute(_ action: String, game: URL? = nil) {
        guard !working else { return }
        working = true
        progress = ["check-game": "正在核对游戏核心文件", "status": "正在检查签名和组件", "install": "正在生成独立副本", "upgrade": "正在备份并更新副本", "open": "正在验证副本", "recover": "正在检查临时映射", "profile": "正在保存显示设置"][action]!
        if game == nil {
            feedback = ""
            detail = ""
        }
        let target = application, program = helper, choice = profile
        Task {
            let (ok, text) = await Task.detached(priority: .userInitiated) { () -> (Bool, String) in
                let p = Process(), pipe = Pipe()
                p.executableURL = program
                if let game {
                    p.arguments = ["check-game", game.path]
                } else if action == "profile" {
                    p.arguments = [action, choice]
                } else {
                    p.arguments = [action == "open" ? "status" : action, "--app", target.path]
                }
                p.standardOutput = pipe
                p.standardError = pipe
                p.standardInput = FileHandle.nullDevice
                do {
                    try p.run()
                    let result = pipe.fileHandleForReading.readDataToEndOfFile()
                    p.waitUntilExit()
                    return (p.terminationStatus == 0, String(decoding: result, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines))
                } catch { return (false, error.localizedDescription) }
            }.value
            working = false
            if game != nil {
                let alert = NSAlert()
                alert.messageText = ok ? "游戏核心文件检查通过" : "游戏文件需要检查"
                alert.informativeText = text.replacingOccurrences(of: "HSR Preview App Patch · ", with: "")
                alert.alertStyle = ok ? .informational : .warning
                alert.addButton(withTitle: "完成")
                alert.runModal()
                return
            }
            detail = text
            if !ok {
                if action == "profile" { profile = choice == "smooth" ? "latency" : "smooth" }
                if action == "status" || action == "open" || action == "install" || action == "upgrade" { state = .error }
                feedback = text.components(separatedBy: .newlines).last?.replacingOccurrences(of: "HSR Preview App Patch · ", with: "") ?? "操作失败"
                return
            }
            if action == "recover" { feedback = text; return }
            if action == "profile" { return }
            UserDefaults.standard.set(target.path, forKey: "officialPreview")
            if FileManager.default.fileExists(atPath: receipt.path),
               Bundle(url: copy)?.bundleIdentifier == "io.aiwentongxue.HSRPreview" {
                if let line = text.components(separatedBy: .newlines).first(where: { $0.hasPrefix("可更新副本 ") }) {
                    upgradeTitle = line
                    state = .upgrade
                    feedback = "请先退出游戏和旧版副本。更新会从官方原版重新生成副本，并将旧版完整保存在 Backups 文件夹。"
                    return
                }
                state = .installed
                if action == "upgrade" { feedback = "已更新副本。可从「更多」查看旧版备份。" }
                if action == "open" {
                    NSWorkspace.shared.openApplication(at: copy, configuration: NSWorkspace.OpenConfiguration()) { _, error in
                        if let error {
                            Task { @MainActor in self.feedback = error.localizedDescription }
                        }
                    }
                }
            } else {
                state = .original
                if action != "status" { feedback = "没有找到可用的副本，请重新检查状态。" }
            }
        }
    }
}

struct Panel: View {
    @ObservedObject var model: Patch
    @State private var details = false
    var body: some View {
        VStack(alignment: .leading, spacing: 19) {
            HStack(spacing: 15) {
                Image(nsImage: NSApplication.shared.applicationIconImage).resizable().frame(width: 66, height: 66)
                VStack(alignment: .leading, spacing: 4) {
                    Text("星穹铁道 Preview 补丁").font(.system(size: 23, weight: .semibold))
                    Text("国服 PC   ·   Apple 芯片   ·   ARM64 容器").foregroundStyle(.secondary)
                }
                Spacer()
            }
            GroupBox {
                VStack(alignment: .leading, spacing: 12) {
                    HStack(spacing: 11) {
                        Image(nsImage: NSWorkspace.shared.icon(forFile: model.application.path)).resizable().frame(width: 40, height: 40)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(model.application.deletingPathExtension().lastPathComponent).lineLimit(1).font(.headline)
                            Text(model.application.path).font(.callout).foregroundStyle(.secondary).lineLimit(1).truncationMode(.middle).help(model.application.path)
                        }
                        Spacer()
                        Button("选择原版…", action: model.select).disabled(model.working)
                    }
                    Divider()
                    HStack(spacing: 11) {
                        Image(systemName: "doc.on.doc").font(.title2).frame(width: 40)
                            .foregroundStyle(Color.accentColor)
                        VStack(alignment: .leading, spacing: 4) {
                            Text("CrossOver Preview（星穹铁道）").font(.headline)
                            Text(model.copy.path).font(.callout).foregroundStyle(.secondary).lineLimit(1).truncationMode(.middle).help(model.copy.path)
                        }
                        Spacer()
                        if model.installed {
                            Button("在访达中显示") {
                                NSWorkspace.shared.activateFileViewerSelecting([model.copy])
                            }.disabled(model.working)
                        }
                    }
                    Divider()
                    HStack(spacing: 8) {
                        if model.working {
                            ProgressView().controlSize(.small)
                        } else {
                            Image(systemName: model.valid ? "checkmark.circle.fill" : "exclamationmark.triangle.fill").foregroundStyle(model.valid ? Color.green : Color.orange)
                        }
                        Text(model.title).fontWeight(.medium)
                        Spacer()
                        Text("适配 20261223（27.0.0.41531）").font(.callout).foregroundStyle(.secondary)
                    }
                }.padding(9)
            }
            VStack(alignment: .leading, spacing: 9) {
                Label("在副本里选择原容器和 D3DMetal 或 DXMT，直接运行 StarRail.exe。", systemImage: "gamecontroller")
                Label("游戏更新后自动核对新清单。可在「更多」中单独检查游戏文件。", systemImage: "checklist")
                Label("原版保留官方签名，副本使用本地签名。", systemImage: "externaldrive.badge.checkmark")
                Label("过场动画自动优先使用 ARM64 版 FFmpeg 解码，无需另装媒体补丁。", systemImage: "film")
                Label("不复制游戏。运行时临时切换容器图形文件，退出后恢复。", systemImage: "arrow.triangle.2.circlepath")
                Label("在容器里打开 DLSS，再进游戏选择「质量」。手动调渲染精度时先关闭游戏内 DLSS。", systemImage: "display")
                Label("DXMT 使用 CPU 计算角色蒙皮，减少角色和衣物闪烁。", systemImage: "figure.stand")
            }.foregroundStyle(.secondary).font(.system(size: 13)).labelStyle(.titleAndIcon)
            VStack(alignment: .leading, spacing: 7) {
                HStack {
                    Text("D3DMetal 4").font(.headline)
                    Spacer()
                    Picker("呈现模式", selection: Binding(get: { model.profile }, set: { next in
                        guard next != model.profile else { return }
                        model.profile = next
                        model.execute("profile")
                    })) {
                        Text("流畅优先").tag("smooth")
                        Text("低延迟").tag("latency")
                    }.labelsHidden().pickerStyle(.segmented).frame(width: 216).disabled(model.working || !model.valid)
                }
                Text((model.profile == "smooth" ? "三缓冲，优先保持帧率。" : "双缓冲，限制画面排队。") + "下次启动游戏生效。")
                    .font(.callout).foregroundStyle(.secondary)
            }
            if model.feedback != "" {
                Text(model.feedback).lineLimit(3).textSelection(.enabled).font(.callout)
                    .foregroundStyle(model.valid && (model.feedback.hasPrefix("已恢复") || model.feedback.hasPrefix("没有待恢复") || model.feedback.hasPrefix("已更新") || model.state == .upgrade) ? Color.secondary : Color.orange)
            }
            HStack {
                Menu("更多") {
                    Button("检查游戏文件…", action: model.chooseGame)
                    Divider()
                    if FileManager.default.fileExists(atPath: model.dataFolder.appendingPathComponent("Backups").path) {
                        Button("查看旧版备份") { NSWorkspace.shared.open(model.dataFolder.appendingPathComponent("Backups")) }
                    }
                    Button("查看检查结果…") { details = true }.disabled(model.detail.isEmpty)
                    Button("在访达中显示原版") { NSWorkspace.shared.activateFileViewerSelecting([model.application]) }
                    Button("恢复中断的临时映射") { model.execute("recover") }.disabled(!FileManager.default.fileExists(atPath: model.receipt.path))
                    Divider()
                    Button("使用说明") {
                        if let url = Bundle.main.url(forResource: "使用说明", withExtension: "txt") { NSWorkspace.shared.open(url) }
                    }
                }.fixedSize()
                Spacer()
                Button("检查状态", action: model.check)
                Button(model.installed ? "打开副本" : model.state == .upgrade ? "更新副本" : "生成副本") {
                    model.execute(model.installed ? "open" : model.state == .upgrade ? "upgrade" : "install")
                }.buttonStyle(.borderedProminent).disabled(!model.valid)
            }.controlSize(.large).disabled(model.working)
        }
        .padding(.horizontal, 24).padding(.vertical, 22).frame(width: 564)
        .task { model.check() }
        .interactiveDismissDisabled(model.working)
        .sheet(isPresented: $details) {
            VStack(alignment: .leading, spacing: 14) {
                Text("检查结果").font(.title2.bold())
                ScrollView { Text(model.detail).textSelection(.enabled).font(.system(size: 12, design: .monospaced)).frame(maxWidth: .infinity,alignment: .leading) }
                HStack { Spacer();Button("完成") { details = false }.keyboardShortcut(.defaultAction) }
            }.padding(22).frame(width: 530, height: 320)
        }
    }
}

@main struct PreviewPatchApp: App {
    @StateObject private var model = Patch()
    var body: some Scene {
        Window("星穹铁道 Preview 补丁", id: "main") {
            Panel(model: model)
        }
        .windowResizability(.contentSize)
        .commands { CommandGroup(replacing: .newItem) { } }
    }
}
