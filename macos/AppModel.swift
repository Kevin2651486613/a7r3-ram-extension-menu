import AppKit
import Combine
import Foundation

enum CameraState: Equatable {
    case checking
    case noCamera
    case massStorage
    case serviceMode(String)
    case failed(String)

    var canInject: Bool {
        switch self {
        case .massStorage, .serviceMode:
            return true
        default:
            return false
        }
    }

    var isServiceMode: Bool {
        if case .serviceMode = self { return true }
        return false
    }
}

enum OutcomeTone {
    case neutral
    case success
    case danger
}

struct Outcome: Equatable {
    let text: String
    let tone: OutcomeTone
}

enum ThemePreference: String, CaseIterable {
    case light
    case dark
    case system

    var title: String {
        switch self {
        case .light: return "白色"
        case .dark: return "黑色"
        case .system: return "跟随系统"
        }
    }

    var appearance: NSAppearance? {
        switch self {
        case .light: return NSAppearance(named: .aqua)
        case .dark: return NSAppearance(named: .darkAqua)
        case .system: return nil
        }
    }
}

struct PlanFailure: Error {
    let message: String
}

struct DeployPlan: Equatable {
    let featureIDs: [String]
    let soURL: URL?
    let usesKernelModule: Bool
    let temporaryDirectory: URL?
    let artifactLabel: String
    let compiledOnDemand: Bool

    var consoleArguments: [String] {
        var arguments = ["deploy"]
        if let soURL = soURL {
            arguments += ["--so", soURL.path]
        }
        if !usesKernelModule {
            arguments.append("--no-lut")
        }
        return arguments
    }
}

private enum SwitchOutcome {
    case success(String)
    case cancelled
    case failed(String)
}

final class AppModel: ObservableObject {
    @Published private(set) var cameraState: CameraState = .checking
    @Published private(set) var busy = false
    @Published private(set) var busyHeadline = ""
    @Published private(set) var busyMessage = ""
    @Published private(set) var outcome: Outcome?
    @Published private(set) var logText = ""
    @Published private(set) var selectedIDs: Set<String>
    @Published private(set) var customMode = false
    @Published private(set) var theme: ThemePreference

    let catalog: FeatureCatalog
    let manifestLoadError: String?

    private enum DefaultsKey {
        static let theme = "A7R3Injector.appearance"
        static let features = "A7R3Injector.selectedFeatures"
    }

    private let fm: FileManager
    private let persistsPreferences: Bool
    let logFileURL: URL
    private let resourcesURL: URL
    private let repoURL: URL
    private let variantsURL: URL
    private let helperURL: URL
    private let depsPythonURL: URL
    private let libusbURL: URL
    private let consoleURL: URL
    private let buildAddonURL: URL

    private var timer: Timer?
    private var detecting = false
    private var logHandle: FileHandle?
    private var actionOutput = ""
    private let stampFormatter: DateFormatter

    var appVersion: String {
        (Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String) ?? "2.5.0"
    }
    var upstreamRepo: String {
        (Bundle.main.object(forInfoDictionaryKey: "A7R3UpstreamRepo") as? String) ?? "Kevin2651486613/a7r3-ram-extension-menu"
    }
    var upstreamTag: String {
        (Bundle.main.object(forInfoDictionaryKey: "A7R3UpstreamTag") as? String) ?? "v3.4"
    }
    var upstreamCommit: String {
        (Bundle.main.object(forInfoDictionaryKey: "A7R3UpstreamCommit") as? String) ?? "64902c8"
    }

    init(persistsPreferences: Bool = true) {
        let fileManager = FileManager.default
        self.fm = fileManager
        self.persistsPreferences = persistsPreferences

        let resources = Bundle.main.resourceURL ?? URL(fileURLWithPath: "/", isDirectory: true)
        resourcesURL = resources
        repoURL = resources.appendingPathComponent("repo", isDirectory: true)
        variantsURL = resources.appendingPathComponent("variants", isDirectory: true)
        helperURL = resources.appendingPathComponent("bin/switch_senser")
        depsPythonURL = resources.appendingPathComponent("deps/python", isDirectory: true)
        libusbURL = resources.appendingPathComponent("deps/lib/libusb-1.0.0.dylib")
        consoleURL = repoURL.appendingPathComponent("tools/a7r3_addon_console.py")
        buildAddonURL = repoURL.appendingPathComponent("tools/build_addon.py")

        if persistsPreferences {
            logFileURL = fileManager.homeDirectoryForCurrentUser
                .appendingPathComponent("Library/Logs/A7R3Injector/last-run.log")
        } else {
            logFileURL = fileManager.temporaryDirectory
                .appendingPathComponent("a7r3-selftest-\(ProcessInfo.processInfo.processIdentifier).log")
        }

        let manifestURL = repoURL.appendingPathComponent("tools/features_manifest.json")
        var loadedCatalog = FeatureCatalog.empty
        var loadError: String?
        do {
            let data = try Data(contentsOf: manifestURL)
            loadedCatalog = try FeatureCatalog(manifestData: data)
        } catch {
            loadError = error.localizedDescription
        }
        catalog = loadedCatalog
        manifestLoadError = loadError

        let defaults = UserDefaults.standard
        let storedTheme = defaults.string(forKey: DefaultsKey.theme) ?? ""
        theme = ThemePreference(rawValue: storedTheme) ?? .system

        if persistsPreferences,
           let saved = defaults.stringArray(forKey: DefaultsKey.features),
           !loadedCatalog.features.isEmpty {
            selectedIDs = loadedCatalog.closure(of: saved.filter { loadedCatalog.feature($0) != nil })
        } else {
            selectedIDs = loadedCatalog.defaultSelection()
        }

        let formatter = DateFormatter()
        formatter.dateFormat = "HH:mm:ss"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        stampFormatter = formatter

        prepareLogFile()
    }

    deinit {
        timer?.invalidate()
        try? logHandle?.close()
    }

    // MARK: - Selection

    var activeProfile: FeatureCatalog.Profile? {
        guard !customMode else { return nil }
        return catalog.profiles.first { catalog.profileSet($0) == selectedIDs }
    }

    var isCustomMode: Bool {
        customMode || activeProfile == nil
    }

    var selectionSummary: String {
        if let profile = activeProfile {
            return "\(profile.title)预设 · \(selectedIDs.count) 项功能"
        }
        return "自定义组合 · \(selectedIDs.count) 项功能"
    }

    var estimatedKB: Int {
        catalog.estimatedKB(selectedIDs)
    }

    var canInjectNow: Bool {
        !busy && !detecting && !selectedIDs.isEmpty && manifestLoadError == nil && cameraState.canInject
    }

    var canSafelyUnload: Bool {
        !busy && !detecting && cameraState.isServiceMode
    }

    func applyPreset(_ profile: FeatureCatalog.Profile) {
        guard !busy else { return }
        customMode = false
        commit(catalog.profileSet(profile))
    }

    func applyCustom() {
        guard !busy else { return }
        customMode = true
        commit([])
    }

    func selectAllFeatures() {
        guard !busy else { return }
        customMode = true
        commit(catalog.closure(of: Set(catalog.features.map(\.id))))
    }

    func clearAllFeatures() {
        guard !busy else { return }
        customMode = true
        commit([])
    }

    func toggleFeature(_ id: String) {
        guard !busy else { return }
        customMode = true
        commit(catalog.toggle(id, in: selectedIDs))
    }

    /// 取消勾选这一项会同时移除多少项已选功能（含它自己）。
    func removalCount(for id: String) -> Int {
        guard selectedIDs.contains(id) else { return 0 }
        return selectedIDs.count - catalog.toggle(id, in: selectedIDs).count
    }

    private func commit(_ newSelection: Set<String>) {
        selectedIDs = newSelection
        outcome = nil
        if persistsPreferences {
            UserDefaults.standard.set(catalog.ordered(newSelection), forKey: DefaultsKey.features)
        }
    }

    // MARK: - Theme

    func setTheme(_ preference: ThemePreference) {
        theme = preference
        if persistsPreferences {
            UserDefaults.standard.set(preference.rawValue, forKey: DefaultsKey.theme)
        }
        applyTheme()
    }

    func applyTheme() {
        NSApp?.appearance = theme.appearance
    }

    // MARK: - Lifecycle

    func start() {
        let scheduled = Timer.scheduledTimer(withTimeInterval: 4.0, repeats: true) { [weak self] _ in
            self?.timerFired()
        }
        RunLoop.main.add(scheduled, forMode: .common)
        timer = scheduled
        refreshCameraState(showChecking: false)
    }

    func stop() {
        timer?.invalidate()
        timer = nil
        try? logHandle?.close()
        logHandle = nil
    }

    private func timerFired() {
        if busy || detecting { return }
        refreshCameraState(showChecking: false)
    }

    // MARK: - Camera detection

    func refreshCameraState(showChecking: Bool) {
        guard !busy, !detecting else { return }
        detecting = true
        let helperPath = helperURL.path
        if showChecking {
            cameraState = .checking
        }
        DispatchQueue.global(qos: .utility).async { [weak self] in
            let result = AppModel.runAndCollect(executable: helperPath, arguments: ["--dry"])
            DispatchQueue.main.async {
                guard let self = self else { return }
                self.detecting = false
                guard !self.busy else { return }
                self.applyDetection(status: result.status, output: result.text)
            }
        }
    }

    private func applyDetection(status: Int32, output: String) {
        let lower = output.lowercased()
        let newState: CameraState

        if status == 0 && (lower.contains("already_service") || lower.contains("054c:0336") || lower.contains("054c:02a9")) {
            let pid = lower.contains("054c:02a9") ? "054c:02a9" : "054c:0336"
            newState = .serviceMode(pid)
        } else if status == 0 && (lower.contains("dry_ok") || lower.contains("054c:0bff")) {
            newState = .massStorage
        } else if status == 2 || lower.contains("no_camera") {
            newState = .noCamera
        } else {
            let detail = conciseError(output) ?? "退出码 \(status)"
            newState = .failed(detail)
        }
        cameraState = newState
    }

    // MARK: - Injection flow

    func inject() {
        guard !busy, !detecting else { return }
        if let loadError = manifestLoadError {
            outcome = Outcome(text: "功能清单读取失败：\(loadError)", tone: .danger)
            return
        }
        guard !selectedIDs.isEmpty else {
            outcome = Outcome(text: "请至少勾选一项要注入的功能。", tone: .neutral)
            return
        }
        guard cameraState.canInject else { return }

        busy = true
        outcome = nil
        busyHeadline = "正在准备注入文件…"
        busyMessage = "正在核对功能组合并准备对应的二进制文件，尚未写入相机。"
        appendLog("— 开始注入准备：\(selectionSummary)（\(catalog.ordered(selectedIDs).joined(separator: ", "))）")

        preparePlan { [weak self] result in
            guard let self = self else { return }
            switch result {
            case .failure(let failure):
                self.appendLog("✗ 注入准备失败：\(failure.message)")
                self.finish(
                    with: Outcome(text: "注入未开始：\(failure.message)", tone: .danger),
                    recheck: false)
            case .success(let plan):
                self.appendLog("— 注入文件：\(plan.artifactLabel) · \(plan.featureIDs.count) 项 · 内核模块=\(plan.usesKernelModule ? "加载" : "跳过")")
                self.proceedToDeploy(plan)
            }
        }
    }

    /// 决定本次注入用哪个 .so：内置预编译预设直接复用，其余组合现场临时编译。
    func preparePlan(completion: @escaping (Result<DeployPlan, PlanFailure>) -> Void) {
        let chosen = selectedIDs
        let ids = catalog.ordered(chosen)
        let kernelModule = catalog.requiresKernelModule(chosen)

        for profile in catalog.profiles where catalog.profileSet(profile) == chosen {
            let bundled = variantsURL.appendingPathComponent("\(profile.id).so")
            if fm.fileExists(atPath: bundled.path) {
                completion(.success(DeployPlan(
                    featureIDs: ids,
                    soURL: bundled,
                    usesKernelModule: kernelModule,
                    temporaryDirectory: nil,
                    artifactLabel: "内置预设「\(profile.title)」",
                    compiledOnDemand: false)))
                return
            }
            if profile.id == "full" {
                let fallback = repoURL.appendingPathComponent("build/demo_native_tab7_ram.so")
                if fm.fileExists(atPath: fallback.path) {
                    completion(.success(DeployPlan(
                        featureIDs: ids,
                        soURL: fallback,
                        usesKernelModule: kernelModule,
                        temporaryDirectory: nil,
                        artifactLabel: "内置完整版",
                        compiledOnDemand: false)))
                    return
                }
            }
        }

        guard let python = findPython() else {
            completion(.failure(PlanFailure(message: "所选组合没有内置预编译产物，需要本机临时编译，但找不到可用的 Python 3（需要 3.10+）。可改用内置预设：完整 / 摄影 / 视频 / 精简。")))
            return
        }
        guard fm.fileExists(atPath: buildAddonURL.path) else {
            completion(.failure(PlanFailure(message: "应用资源不完整：缺少 \(buildAddonURL.lastPathComponent)，无法临时编译自定义组合。可改用内置预设。")))
            return
        }
        let toolchain = discoverToolchain()
        guard let llvmBin = toolchain.llvm, let fwLibDir = toolchain.fw else {
            var missing: [String] = []
            if toolchain.llvm == nil { missing.append("LLVM（需要 clang 与 ld.lld）") }
            if toolchain.fw == nil { missing.append("A7R3 v3.10 固件 /lib（需要 libc-2.11.2.so 等）") }
            completion(.failure(PlanFailure(message: "所选组合没有内置预编译产物，需要在本机临时编译，但未找到 \(missing.joined(separator: " 与 "))。\n可改用内置预设：完整 / 摄影 / 视频 / 精简；开发者可设置环境变量 A7R3_LLVM_BIN 与 A7R3_FW_LIB_DIR 后重启 App。")))
            return
        }
        guard let environment = consoleEnvironment(python: python) else {
            completion(.failure(PlanFailure(message: "无法准备编译环境。")))
            return
        }

        let dir = fm.temporaryDirectory.appendingPathComponent("a7r3-injector-build-\(UUID().uuidString)", isDirectory: true)
        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
        } catch {
            completion(.failure(PlanFailure(message: "无法创建临时编译目录：\(error.localizedDescription)")))
            return
        }
        let outURL = dir.appendingPathComponent("addon_custom.so")

        busyHeadline = "正在临时编译自定义组合…"
        busyMessage = "正在本机临时编译 \(ids.count) 项功能的二进制（不保存、不写入相机）；通常只需几秒。"
        appendLog("— 临时编译自定义组合（\(ids.count) 项），输出到临时目录：\(dir.path)")

        let arguments = [
            "-u", buildAddonURL.path,
            "--features", ids.joined(separator: ","),
            "--out", outURL.path,
            "--llvm-bin", llvmBin.path,
            "--fw-lib-dir", fwLibDir.path,
        ]
        AppModel.runStreaming(
            executable: python,
            arguments: arguments,
            environment: environment,
            workingDirectory: repoURL,
            onLine: { [weak self] line in
                guard !line.trimmingCharacters(in: .whitespaces).isEmpty else { return }
                self?.appendLog("[编译] \(line)")
            },
            completion: { [weak self] status, captured in
                guard let self = self else { return }
                guard status == 0, self.fm.fileExists(atPath: outURL.path) else {
                    self.discardTemporary(dir)
                    let detail = AppModel.tokenSummary(captured, fallback: "编译进程退出码 \(status)")
                    self.appendLog("✗ 临时编译失败（退出码 \(status)）")
                    completion(.failure(PlanFailure(message: "本机临时编译失败（退出码 \(status)）。\n\(detail)\n完整输出见下方运行日志；也可改用内置预设：完整 / 摄影 / 视频 / 精简。")))
                    return
                }
                self.appendLog("— 临时编译完成：\(outURL.lastPathComponent) 已就绪（\(kernelModule ? "需加载内核模块" : "不加载内核模块")）")
                completion(.success(DeployPlan(
                    featureIDs: ids,
                    soURL: outURL,
                    usesKernelModule: kernelModule,
                    temporaryDirectory: dir,
                    artifactLabel: "自定义编译 · \(ids.count) 项",
                    compiledOnDemand: true)))
            })
    }

    private func proceedToDeploy(_ plan: DeployPlan) {
        if cameraState.isServiceMode {
            startDeploy(plan)
            return
        }

        busyHeadline = "正在切换到 Service Mode…"
        busyMessage = "请在系统授权对话框中输入 Mac 管理员密码（仅此一次）；完成后会自动写入相机 RAM。"
        appendLog("— 相机处于 Mass Storage，开始切换到 Service Mode")
        switchToServiceMode { [weak self] result in
            guard let self = self else { return }
            switch result {
            case .success(let text):
                self.logSwitchOutput(text)
                let lower = text.lowercased()
                let pid = lower.contains("054c:02a9") ? "054c:02a9" : "054c:0336"
                self.cameraState = .serviceMode(pid)
                self.appendLog("— 已进入 Service Mode，准备开始纯 RAM 注入")
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) { [weak self] in
                    self?.startDeploy(plan)
                }
            case .cancelled:
                self.discardTemporaryIfNeeded(plan)
                self.appendLog("— 已取消管理员授权，未写入相机")
                self.finish(with: Outcome(text: "已取消管理员授权，没有写入任何内容。", tone: .neutral), recheck: false)
            case .failed(let message):
                self.discardTemporaryIfNeeded(plan)
                self.appendLog("切换失败：\(message)")
                self.finish(with: Outcome(text: "未能切换到 Service Mode：\(message)", tone: .danger), recheck: false)
            }
        }
    }

    private func startDeploy(_ plan: DeployPlan) {
        busyHeadline = "正在写入相机 RAM…"
        var message = "正在部署纯 RAM 拓展菜单（\(plan.artifactLabel)，\(plan.featureIDs.count) 项功能"
        message += plan.usesKernelModule ? "，含 a7r3_fl4.ko 内核模块" : "，不加载内核模块与 LUT 风格包"
        message += "）。请勿关闭相机、拔线或退出。"
        busyMessage = message
        appendLog("— 开始纯 RAM 注入（\(plan.consoleArguments.joined(separator: " "))）")

        runConsole(plan.consoleArguments) { [weak self] status, startupError in
            guard let self = self else { return }
            self.discardTemporaryIfNeeded(plan)
            if status == 0 {
                let text = "注入完成！按相机 MENU → 顶栏第 7 大类「拓展菜单」。\n本次注入 \(plan.featureIDs.count) 项功能（\(plan.artifactLabel)）。关闭相机或点「安全卸载」即可还原；没有写入相机闪存。"
                self.appendLog("✓ 部署完成。请在相机上按 MENU 查看第 7 大类「拓展菜单」。")
                self.finish(with: Outcome(text: text, tone: .success), recheck: true)
            } else {
                let detail = self.conciseError(self.actionOutput) ?? startupError ?? "请查看下方运行日志。"
                self.appendLog("✗ 注入失败（退出码 \(status)）。")
                self.finish(with: Outcome(text: "注入失败（退出码 \(status)）。\n\(detail)", tone: .danger), recheck: true)
            }
        }
    }

    func beginQuit() {
        guard canSafelyUnload else { return }

        busy = true
        outcome = nil
        busyHeadline = "正在安全卸载…"
        busyMessage = "正在通知相机中的拓展菜单退出并等待恢复全部原生钩子。请勿断电或拔线。"
        appendLog("— 开始安全卸载（quit）")

        runConsole(["quit"]) { [weak self] status, startupError in
            guard let self = self else { return }
            let noInstance = self.actionOutput.contains("无需卸载")
            let successMarker = self.actionOutput.contains("已安全卸载并恢复全部原生钩子")
            if status == 0 {
                if noInstance {
                    self.finish(with: Outcome(text: "当前没有运行中的拓展菜单实例，无需卸载。", tone: .neutral), recheck: true)
                } else if successMarker {
                    self.finish(with: Outcome(text: "已安全卸载并恢复原生钩子。\n相机仍处于 Service Mode；重启相机即可回到正常模式。", tone: .success), recheck: true)
                } else {
                    self.finish(with: Outcome(text: "卸载命令已完成。请查看下方运行日志确认结果。", tone: .neutral), recheck: true)
                }
            } else {
                let detail = self.conciseError(self.actionOutput) ?? startupError ?? "请查看下方运行日志。"
                self.appendLog("✗ 卸载失败（退出码 \(status)）。")
                self.finish(with: Outcome(text: "卸载失败（退出码 \(status)）。\n\(detail)", tone: .danger), recheck: true)
            }
        }
    }

    private func finish(with outcome: Outcome, recheck: Bool) {
        busy = false
        busyHeadline = ""
        busyMessage = ""
        self.outcome = outcome
        refreshCameraState(showChecking: recheck)
    }

    private func logSwitchOutput(_ text: String) {
        for rawLine in text.split(whereSeparator: { $0.isNewline }) {
            let line = rawLine.trimmingCharacters(in: .whitespaces)
            if !line.isEmpty {
                appendLog("[switch_senser] \(line)")
            }
        }
    }

    private func discardTemporaryIfNeeded(_ plan: DeployPlan) {
        if let dir = plan.temporaryDirectory {
            discardTemporary(dir)
        }
    }

    /// 只清理本次自己创建的临时编译目录。
    func discardTemporary(_ dir: URL) {
        guard dir.lastPathComponent.hasPrefix("a7r3-injector-build-") else { return }
        try? fm.removeItem(at: dir)
    }

    // MARK: - Service-mode switch helper

    private func switchToServiceMode(completion: @escaping (SwitchOutcome) -> Void) {
        let helperPath = helperURL.path
        guard fm.isExecutableFile(atPath: helperPath) else {
            completion(.failed("应用内缺少 switch_senser 辅助程序。"))
            return
        }

        DispatchQueue.global(qos: .userInitiated).async {
            // First try the cached sudo credential: no prompt when it works.
            let sudo = AppModel.runAndCollect(executable: "/usr/bin/sudo", arguments: ["-n", helperPath])
            let sudoLower = sudo.text.lowercased()
            if sudo.status == 0 && (sudoLower.contains("service_mode_ok") || sudoLower.contains("already_service")) {
                DispatchQueue.main.async { completion(.success(sudo.text)) }
                return
            }

            // A single native macOS administrator dialog, only for the USB mode switch.
            let osa = AppModel.runAndCollect(
                executable: "/usr/bin/osascript",
                arguments: [
                    "-e", "on run argv",
                    "-e", "do shell script (quoted form of item 1 of argv) with administrator privileges with prompt \"A7R3 一键注入 需要一次管理员授权，把相机 USB 接口从 Mass Storage 切换到 Service Mode。此操作只切换 USB 模式，不写入相机存储。\"",
                    "-e", "end run",
                    "--", helperPath,
                ])
            let osaLower = osa.text.lowercased()
            DispatchQueue.main.async {
                if osa.status == 0 {
                    if osaLower.contains("service_mode_ok") || osaLower.contains("already_service") {
                        completion(.success(osa.text))
                    } else {
                        completion(.failed(AppModel.shortSummary(osa.text, fallback: "系统授权脚本已结束，但未确认进入 Service Mode。")))
                    }
                } else if osaLower.contains("-128") || osaLower.contains("cancel") || osaLower.contains("取消") || osaLower.contains("not authori") || osaLower.contains("denied") {
                    completion(.cancelled)
                } else {
                    completion(.failed(AppModel.shortSummary(osa.text, fallback: "管理员授权失败（退出码 \(osa.status)）。")))
                }
            }
        }
    }

    // MARK: - Toolchain discovery

    func discoverToolchain() -> (llvm: URL?, fw: URL?) {
        let env = ProcessInfo.processInfo.environment
        let home = fm.homeDirectoryForCurrentUser

        var llvmCandidates: [URL] = []
        if let value = env["A7R3_LLVM_BIN"], !value.isEmpty {
            llvmCandidates.append(URL(fileURLWithPath: (value as NSString).expandingTildeInPath, isDirectory: true))
        }
        llvmCandidates.append(home.appendingPathComponent(".local/opt/llvm/bin", isDirectory: true))
        if let optEntries = try? fm.contentsOfDirectory(at: home.appendingPathComponent(".local/opt", isDirectory: true), includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]) {
            for entry in optEntries.sorted(by: { $0.lastPathComponent < $1.lastPathComponent }) where entry.lastPathComponent.hasPrefix("LLVM-") {
                llvmCandidates.append(entry.appendingPathComponent("bin", isDirectory: true))
            }
        }
        llvmCandidates.append(URL(fileURLWithPath: "/opt/homebrew/opt/llvm/bin", isDirectory: true))
        llvmCandidates.append(URL(fileURLWithPath: "/usr/local/opt/llvm/bin", isDirectory: true))
        let llvm = llvmCandidates.first { dir in
            fm.isExecutableFile(atPath: dir.appendingPathComponent("clang").path)
                && fm.isExecutableFile(atPath: dir.appendingPathComponent("ld.lld").path)
        }

        var fwCandidates: [URL] = []
        if let value = env["A7R3_FW_LIB_DIR"], !value.isEmpty {
            fwCandidates.append(URL(fileURLWithPath: (value as NSString).expandingTildeInPath, isDirectory: true))
        }
        fwCandidates.append(home.appendingPathComponent("Documents/A7R3/firmware/decrypted/fs_nflasha7/lib", isDirectory: true))
        fwCandidates.append(repoURL.appendingPathComponent("firmware/lib", isDirectory: true))
        fwCandidates.append(repoURL.appendingPathComponent("extraction/files/lib", isDirectory: true))
        let fw = fwCandidates.first { dir in
            ["libc-2.11.2.so", "libdl-2.11.2.so", "libpthread-2.11.2.so"].allSatisfy {
                fm.fileExists(atPath: dir.appendingPathComponent($0).path)
            }
        }
        return (llvm, fw)
    }

    // MARK: - Subprocesses

    private static func runAndCollect(executable: String, arguments: [String]) -> (status: Int32, text: String) {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: executable)
        process.arguments = arguments
        process.standardInput = FileHandle.nullDevice
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = pipe
        do {
            try process.run()
        } catch {
            return (-1, "无法启动 \(executable): \(error.localizedDescription)")
        }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        process.waitUntilExit()
        return (process.terminationStatus, String(decoding: data, as: UTF8.self))
    }

    private static func runStreaming(
        executable: URL,
        arguments: [String],
        environment: [String: String],
        workingDirectory: URL?,
        onLine: @escaping (String) -> Void,
        completion: @escaping (Int32, String) -> Void
    ) {
        let process = Process()
        process.executableURL = executable
        process.arguments = arguments
        process.environment = environment
        if let workingDirectory = workingDirectory {
            process.currentDirectoryURL = workingDirectory
        }
        process.standardInput = FileHandle.nullDevice
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = pipe

        DispatchQueue.global(qos: .userInitiated).async {
            do {
                try process.run()
            } catch {
                let message = "无法启动 \(executable.lastPathComponent)：\(error.localizedDescription)"
                DispatchQueue.main.async { completion(-1, message) }
                return
            }
            let handle = pipe.fileHandleForReading
            var pending: [UInt8] = []
            var captured = ""
            func emit(_ line: String) {
                captured += line + "\n"
                DispatchQueue.main.async { onLine(line) }
            }
            while true {
                let data = handle.availableData
                if data.isEmpty { break }
                pending.append(contentsOf: data)
                while let newline = pending.firstIndex(of: 0x0A) {
                    let lineBytes = pending[pending.startIndex..<newline]
                    pending.removeSubrange(pending.startIndex...newline)
                    var line = String(decoding: lineBytes, as: UTF8.self)
                    if line.hasSuffix("\r") { line.removeLast() }
                    emit(line)
                }
            }
            if !pending.isEmpty {
                var line = String(decoding: pending, as: UTF8.self)
                if line.hasSuffix("\r") { line.removeLast() }
                emit(line)
            }
            process.waitUntilExit()
            let status = process.terminationStatus
            DispatchQueue.main.async { completion(status, captured) }
        }
    }

    private func findPython() -> URL? {
        let bundled = resourcesURL.appendingPathComponent("python-runtime/bin/python3")
        if fm.isExecutableFile(atPath: bundled.path) {
            return bundled
        }
        var candidates: [String] = []
        if let envPython = ProcessInfo.processInfo.environment["A7R3_PYTHON"], !envPython.isEmpty {
            candidates.append((envPython as NSString).expandingTildeInPath)
        }
        let versions = ["3.14", "3.13", "3.12", "3.11", "3.10"]
        for version in versions {
            candidates.append("/Library/Frameworks/Python.framework/Versions/\(version)/bin/python3")
        }
        candidates.append("/Library/Frameworks/Python.framework/Versions/Current/bin/python3")
        for version in versions {
            candidates.append("/opt/homebrew/bin/python\(version)")
        }
        candidates.append(contentsOf: [
            "/opt/homebrew/bin/python3",
            "/usr/local/bin/python3.14",
            "/usr/local/bin/python3.13",
            "/usr/local/bin/python3.12",
            "/usr/local/bin/python3",
            "/usr/bin/python3",
        ])
        for path in candidates where fm.isExecutableFile(atPath: path) {
            return URL(fileURLWithPath: path)
        }
        return nil
    }

    private func consoleEnvironment(python: URL) -> [String: String]? {
        var env = ProcessInfo.processInfo.environment
        let runtime = resourcesURL.appendingPathComponent("python-runtime", isDirectory: true)
        if python.standardizedFileURL.path == runtime.appendingPathComponent("bin/python3").standardizedFileURL.path {
            env["PYTHONHOME"] = runtime.path
        }
        env["PYTHONPATH"] = depsPythonURL.path
        env["A7R3_LIBUSB_PATH"] = libusbURL.path
        env["PYTHONUNBUFFERED"] = "1"
        env["PYTHONIOENCODING"] = "utf-8"
        env["PYTHONUTF8"] = "1"
        env["PYTHONDONTWRITEBYTECODE"] = "1"
        env["PYTHONNOUSERSITE"] = "1"
        env["SSL_CERT_FILE"] = "/etc/ssl/cert.pem"
        let currentPath = env["PATH"] ?? "/usr/bin:/bin:/usr/sbin:/sbin"
        env["PATH"] = "/opt/homebrew/bin:/usr/local/bin:" + currentPath
        return env
    }

    private func runConsole(_ arguments: [String], completion: @escaping (Int32, String?) -> Void) {
        guard let python = findPython() else {
            DispatchQueue.main.async {
                completion(-1, "找不到可用的 Python 3：内置 Python 运行时缺失，且系统未安装 Python 3.10+。请重新安装完整的 App。")
            }
            return
        }
        guard fm.fileExists(atPath: consoleURL.path) else {
            DispatchQueue.main.async {
                completion(-1, "应用资源不完整：缺少 \(self.consoleURL.lastPathComponent)。")
            }
            return
        }
        guard let env = consoleEnvironment(python: python) else { return }
        actionOutput = ""
        let arguments = ["-u", consoleURL.path] + arguments
        AppModel.runStreaming(
            executable: python,
            arguments: arguments,
            environment: env,
            workingDirectory: repoURL,
            onLine: { [weak self] line in self?.consumeOutputLine(line) },
            completion: { [weak self] status, captured in
                if status == -1, (self?.actionOutput.isEmpty ?? true) {
                    completion(-1, captured)
                } else {
                    completion(status, nil)
                }
            })
    }

    private func consumeOutputLine(_ raw: String) {
        actionOutput += raw + "\n"
        if raw.trimmingCharacters(in: .whitespaces).isEmpty { return }
        appendLog(raw)
    }

    // MARK: - Errors & summaries

    private func conciseError(_ text: String) -> String? {
        let lines = text
            .split(whereSeparator: { $0.isNewline })
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
        guard let last = lines.last else { return nil }
        return String(last.prefix(300))
    }

    private static func shortSummary(_ text: String, fallback: String) -> String {
        let lines = text
            .split(whereSeparator: { $0.isNewline })
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
        guard !lines.isEmpty else { return fallback }
        return String(lines.suffix(2).joined(separator: " ").prefix(400))
    }

    private static func tokenSummary(_ text: String, fallback: String) -> String {
        let lines = text
            .split(whereSeparator: { $0.isNewline })
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
        guard !lines.isEmpty else { return fallback }
        let tail = lines.suffix(4).joined(separator: "\n")
        return String(tail.suffix(400))
    }

    // MARK: - Logging

    private func prepareLogFile() {
        do {
            try fm.createDirectory(at: logFileURL.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data().write(to: logFileURL)
            logHandle = try FileHandle(forWritingTo: logFileURL)
            modelLogSessionHeader()
        } catch {
            logHandle = nil
        }
    }

    private func modelLogSessionHeader() {
        let header = "=== A7R3 一键注入 v\(appVersion) · last-run log ===\n"
        if let data = header.data(using: .utf8) {
            try? logHandle?.write(contentsOf: data)
        }
    }

    /// 追加一行到界面日志与本机日志文件。
    func appendLog(_ raw: String) {
        let line = "[\(stampFormatter.string(from: Date()))] \(raw)\n"
        logText += line
        if let data = line.data(using: .utf8) {
            try? logHandle?.write(contentsOf: data)
        }
    }

    /// 仅测试用：记录一条独立于界面的日志。
    func noteForTest(_ text: String) {
        appendLog("[自检] \(text)")
    }

    func openLog() {
        NSWorkspace.shared.open(logFileURL)
    }

    func warnBusy() {
        NSSound.beep()
        let alert = NSAlert()
        alert.messageText = "注入正在进行中"
        alert.informativeText = "请等待当前操作完成后再关闭窗口或退出。中途断电、拔线或中断进程都可能使相机进入异常状态。"
        alert.addButton(withTitle: "知道了")
        alert.runModal()
    }
}
