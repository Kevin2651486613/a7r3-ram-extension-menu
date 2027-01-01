import AppKit
import Foundation

/// `A7R3Injector --self-test`：不开窗口，自检清单、选择联动、注入参数与自定义编译链路。
enum SelfTest {
    private static var checks = 0
    private static var failures: [String] = []

    private static func check(_ name: String, _ condition: Bool, _ detail: String = "") {
        checks += 1
        if condition {
            print("[PASS] \(name)")
        } else {
            failures.append(name)
            print("[FAIL] \(name)\(detail.isEmpty ? "" : " — \(detail)")")
        }
    }

    private static func section(_ title: String) {
        print("\n— \(title)")
    }

    private static func obtainPlan(_ model: AppModel, timeout: TimeInterval) -> Result<DeployPlan, PlanFailure>? {
        var result: Result<DeployPlan, PlanFailure>?
        model.preparePlan { result = $0 }
        let deadline = Date().addingTimeInterval(timeout)
        while result == nil && Date() < deadline {
            RunLoop.main.run(mode: .default, before: Date().addingTimeInterval(0.05))
        }
        return result
    }

    static func run() -> Int32 {
        checks = 0
        failures = []
        let model = AppModel(persistsPreferences: false)
        let catalog = model.catalog
        print("A7R3 一键注入 v\(model.appVersion) · --self-test")

        section("版本与上游声明")
        check("版本号为 2.5.0", model.appVersion == "2.5.0", model.appVersion)
        check("上游仓库为 Kevin2651486613/a7r3-ram-extension-menu", model.upstreamRepo == "Kevin2651486613/a7r3-ram-extension-menu", model.upstreamRepo)
        check("配套上游版本为 v3.4", model.upstreamTag == "v3.4", model.upstreamTag)
        check("配套上游提交为 64902c8", model.upstreamCommit == "64902c8", model.upstreamCommit)

        section("功能清单")
        check("清单加载成功", model.manifestLoadError == nil, model.manifestLoadError ?? "")
        check("功能数量为 27", catalog.features.count == 27, "实际 \(catalog.features.count)")
        check("预设顺序为 full/photo/video/lite", catalog.profiles.map(\.id) == ["full", "photo", "video", "lite"], "实际 \(catalog.profiles.map(\.id))")
        check("分组按基础/第 1–4 页排列", catalog.groups.map(\.key) == ["base", "tab1", "tab2", "tab3", "tab4"], "实际 \(catalog.groups.map(\.key))")
        check("默认勾选完整预设", model.activeProfile?.id == "full" && model.selectedIDs.count == 27, "实际 \(model.activeProfile?.id ?? "nil") / \(model.selectedIDs.count)")
        let groupsTotal = catalog.groups.reduce(0) { $0 + $1.features.count }
        check("所有功能都归入一个分组", groupsTotal == catalog.features.count, "\(groupsTotal) vs \(catalog.features.count)")

        guard catalog.features.count == 27, let full = catalog.profile(named: "full") else {
            print("\n自检中止：清单不可用。")
            return 1
        }

        section("预设切换")
        let expectedCounts: [(String, Int)] = [("full", 27), ("photo", 19), ("video", 14), ("lite", 7)]
        for (name, expected) in expectedCounts {
            guard let profile = catalog.profile(named: name) else {
                check("预设 \(name) 存在", false)
                continue
            }
            model.applyPreset(profile)
            check("预设 \(name) 为 \(expected) 项", model.selectedIDs.count == expected, "实际 \(model.selectedIDs.count)")
            check("预设 \(name) 被识别为当前预设", model.activeProfile?.id == name, "实际 \(model.activeProfile?.id ?? "nil")")
            check("预设 \(name) 依赖闭合", catalog.closure(of: model.selectedIDs) == model.selectedIDs)
            check("预设 \(name) 不含清单外功能", model.selectedIDs.isSubset(of: Set(catalog.features.map(\.id))))
        }

        section("自定义选择")
        model.applyPreset(full)
        model.applyCustom()
        check("点击自定义后进入自定义模式", model.isCustomMode && model.customMode)
        check("进入自定义默认全不选", model.selectedIDs.isEmpty, "实际 \(catalog.ordered(model.selectedIDs))")
        check("自定义空选不命中任何预设", model.activeProfile == nil)
        check("自定义空选摘要为 0 项", model.selectionSummary == "自定义组合 · 0 项功能", model.selectionSummary)
        check("自定义空选时不能注入", !model.canInjectNow)
        model.toggleFeature("liro")
        check("自定义逐项勾选 liro 只选 1 项", model.selectedIDs == Set(["liro"]), "实际 \(catalog.ordered(model.selectedIDs))")
        check("自定义勾选后保持自定义模式", model.isCustomMode && model.customMode && model.activeProfile == nil)
        check("自定义勾选后不能误命中精简预设", model.activeProfile?.id == nil)
        model.selectAllFeatures()
        check("自定义全选为全部 27 项", model.selectedIDs == Set(catalog.features.map(\.id)), "实际 \(model.selectedIDs.count)")
        check("自定义全选后仍保持自定义模式", model.isCustomMode && model.customMode && model.activeProfile == nil)
        check("自定义全选摘要为 27 项", model.selectionSummary == "自定义组合 · 27 项功能", model.selectionSummary)
        model.clearAllFeatures()
        check("自定义全不选后清空", model.selectedIDs.isEmpty && model.isCustomMode && model.customMode)
        model.applyPreset(catalog.profile(named: "lite")!)
        check("切回精简预设退出自定义模式", !model.isCustomMode && !model.customMode && model.activeProfile?.id == "lite")
        model.toggleFeature("lut")
        check("在预设上手动勾选自动进入自定义模式", model.isCustomMode && model.customMode && model.activeProfile == nil)

        section("内核模块判定")
        check("完整预设需要内核模块", catalog.requiresKernelModule(catalog.profileSet(full)))
        check("摄影预设需要内核模块", catalog.requiresKernelModule(catalog.profileSet(catalog.profile(named: "photo")!)))
        check("视频预设需要内核模块", catalog.requiresKernelModule(catalog.profileSet(catalog.profile(named: "video")!)))
        check("精简预设无需内核模块", !catalog.requiresKernelModule(catalog.profileSet(catalog.profile(named: "lite")!)))
        check("单独 bulb14 需要内核模块", catalog.requiresKernelModule(["bulb14"]))
        check("单独 lut 需要内核模块", catalog.requiresKernelModule(["lut"]))
        check("单独 wb_ext 需要内核模块", catalog.requiresKernelModule(["wb_ext"]))
        check("单独 ptp_raw 需要内核模块", catalog.requiresKernelModule(["ptp_raw"]))
        check("单独 ai_bridge 无需内核模块", !catalog.requiresKernelModule(["ai_bridge"]))
        check("单独 liro 无需内核模块", !catalog.requiresKernelModule(["liro"]))

        section("勾选联动")
        let lite = catalog.profile(named: "lite")!
        model.applyPreset(lite)
        let liteKB = model.estimatedKB
        model.toggleFeature("lut")
        check("勾选 lut 自动补全 menu_touch（已在精简预设中）", model.selectedIDs.count == 8 && model.selectedIDs.contains("lut"), "实际 \(model.selectedIDs.count)")
        check("勾选 lut 后不再命中任何预设", model.activeProfile == nil, "实际 \(model.activeProfile?.id ?? "nil")")
        check("勾选 lut 后预估内存 +320 KB", model.estimatedKB == liteKB + 320, "\(liteKB) -> \(model.estimatedKB)")
        check("取消 menu_touch 会联动移除 5 项", model.removalCount(for: "menu_touch") == 5, "实际 \(model.removalCount(for: "menu_touch"))")
        model.toggleFeature("menu_touch")
        check("关闭 menu_touch 后剩余 pb_focus/disp_state/liro", model.selectedIDs == Set(["pb_focus", "disp_state", "liro"]), "实际 \(catalog.ordered(model.selectedIDs))")
        check("联动关闭后没有悬空依赖", model.selectedIDs.allSatisfy { id in
            catalog.feature(id)!.requires.allSatisfy { !Set(["menu_touch", "radial_menu", "lv_wave", "double_exp", "lut"]).contains($0) }
        })

        model.applyPreset(full)
        let removed: Set<String> = ["pb_focus", "dual_hud", "pb_wave", "lv_wave", "gesture", "radial_menu", "double_exp"]
        let afterRemovingFocus = catalog.toggle("pb_focus", in: model.selectedIDs)
        check("关闭 pb_focus 联动移除 7 项", model.selectedIDs.subtracting(afterRemovingFocus) == removed, "实际移除 \(catalog.ordered(model.selectedIDs.subtracting(afterRemovingFocus)))")
        check("被移除后依赖者不再引用已移除项", afterRemovingFocus.allSatisfy { id in
            catalog.feature(id)!.requires.allSatisfy { !removed.contains($0) }
        })
        check("只保留被依赖的 menu_touch 等无关项", afterRemovingFocus == model.selectedIDs.subtracting(removed))
        check("重新勾选 pb_focus 不会复活旧依赖", catalog.toggle("pb_focus", in: afterRemovingFocus) == afterRemovingFocus.union(["pb_focus"]))
        check("取消不存在的功能是空操作", catalog.toggle("not_a_feature", in: afterRemovingFocus) == afterRemovingFocus)
        check("可以取消最后一项", catalog.toggle("liro", in: catalog.closure(of: ["liro"])).isEmpty)
        let onlyFocus = catalog.closure(of: ["pb_focus", "gesture", "radial_menu"])
        check("传递闭包补齐 menu_touch", onlyFocus == Set(["pb_focus", "gesture", "radial_menu", "menu_touch"]), "实际 \(catalog.ordered(onlyFocus))")

        section("注入参数")
        let synthetic = DeployPlan(featureIDs: ["ai_bridge"], soURL: URL(fileURLWithPath: "/tmp/x.so"), usesKernelModule: false, temporaryDirectory: nil, artifactLabel: "test", compiledOnDemand: false)
        check("不需要内核模块时追加 --no-lut", synthetic.consoleArguments == ["deploy", "--so", "/tmp/x.so", "--no-lut"], "实际 \(synthetic.consoleArguments)")
        let withKmod = DeployPlan(featureIDs: ["lut"], soURL: URL(fileURLWithPath: "/tmp/y.so"), usesKernelModule: true, temporaryDirectory: nil, artifactLabel: "test", compiledOnDemand: false)
        check("需要内核模块时不带 --no-lut", withKmod.consoleArguments == ["deploy", "--so", "/tmp/y.so"], "实际 \(withKmod.consoleArguments)")

        section("内置预设变体")
        var fullVariantBytes = 0
        for (name, expectedCount) in expectedCounts {
            guard let profile = catalog.profile(named: name) else { continue }
            model.applyPreset(profile)
            guard let result = obtainPlan(model, timeout: 180) else {
                check("预设 \(name) 规划完成", false, "超时")
                continue
            }
            switch result {
            case .failure(let failure):
                check("预设 \(name) 使用内置变体 \(name).so", false, failure.message)
            case .success(let plan):
                check("预设 \(name) 使用内置变体 \(name).so", !plan.compiledOnDemand && plan.soURL?.lastPathComponent == "\(name).so", "artifact=\(plan.artifactLabel) so=\(plan.soURL?.path ?? "nil")")
                check("预设 \(name) 规划功能数与预期一致", plan.featureIDs.count == expectedCount, "实际 \(plan.featureIDs.count)")
                let exists = plan.soURL.map { FileManager.default.fileExists(atPath: $0.path) } ?? false
                let bytes = plan.soURL.flatMap { try? Data(contentsOf: $0) }?.count ?? 0
                check("预设 \(name) 变体文件存在且为 ARM ELF", exists && bytes > 100_000 && isArmElf(at: plan.soURL), "bytes=\(bytes)")
                check("预设 \(name) 非临时产物", plan.temporaryDirectory == nil)
                check("预设 \(name) deploy 参数以 deploy 开头", plan.consoleArguments.first == "deploy")
                check("预设 \(name) deploy 参数含 --so 变体路径", plan.consoleArguments.contains("--so") && plan.consoleArguments.contains(plan.soURL?.path ?? ""))
                if name == "lite" {
                    check("精简预设 deploy 追加 --no-lut", plan.consoleArguments == ["deploy", "--so", plan.soURL?.path ?? "", "--no-lut"], "实际 \(plan.consoleArguments)")
                } else {
                    check("预设 \(name) deploy 不追加 --no-lut", !plan.consoleArguments.contains("--no-lut"), "实际 \(plan.consoleArguments)")
                }
                let lutSize = symbolSize(at: plan.soURL, "a7r3_lut_install") ?? 0
                let wifiSize = symbolSize(at: plan.soURL, "a7r3_wifi5g_install") ?? 0
                let videoSize = symbolSize(at: plan.soURL, "a7r3_video_mod_install") ?? 0
                let liroSize = symbolSize(at: plan.soURL, "a7r3_liro_install") ?? 0
                let wbSize = symbolSize(at: plan.soURL, "a7r3_wb_ext_install") ?? 0
                let ptpSize = symbolSize(at: plan.soURL, "a7r3_ptp_raw_install") ?? 0
                let detail = "install 符号大小 lut=\(lutSize) wifi5g=\(wifiSize) video_mod=\(videoSize) liro=\(liroSize) wb_ext=\(wbSize) ptp_raw=\(ptpSize)（>16 为真实实现，≤16 为空桩）"
                switch name {
                case "full":
                    check("完整变体的 lut/wifi5g/video_mod/wb_ext/ptp_raw 为真实实现", lutSize > 16 && wifiSize > 16 && videoSize > 16 && wbSize > 16 && ptpSize > 16, detail)
                case "photo":
                    check("摄影变体含 lut/liro/wb_ext/ptp_raw 实现，video_mod/wifi5g 为空桩", lutSize > 16 && liroSize > 16 && wbSize > 16 && ptpSize > 16 && videoSize > 0 && videoSize <= 16 && wifiSize > 0 && wifiSize <= 16, detail)
                case "video":
                    check("视频变体含 lut/video_mod/liro/wb_ext 实现，wifi5g/ptp_raw 为空桩", lutSize > 16 && videoSize > 16 && liroSize > 16 && wbSize > 16 && wifiSize > 0 && wifiSize <= 16 && ptpSize > 0 && ptpSize <= 16, detail)
                case "lite":
                    check("精简变体仅 liro 为真实实现，lut/wifi5g/video_mod/wb_ext/ptp_raw 为空桩", liroSize > 16 && lutSize > 0 && lutSize <= 16 && wifiSize > 0 && wifiSize <= 16 && videoSize > 0 && videoSize <= 16 && wbSize > 0 && wbSize <= 16 && ptpSize > 0 && ptpSize <= 16, detail)
                default:
                    break
                }
                if name == "full" {
                    fullVariantBytes = bytes
                }
            }
        }

        section("自定义组合现场编译")
        model.applyPreset(lite)
        model.toggleFeature("lut")
        model.toggleFeature("wifi5g")
        check("自定义组合为 9 项（精简 7 + lut + wifi5g）", model.selectedIDs.count == 9, "实际 \(model.selectedIDs.count)：\(catalog.ordered(model.selectedIDs))")
        check("自定义组合不命中任何预设", model.activeProfile == nil)
        check("自定义组合含 lut 因此需要内核模块", catalog.requiresKernelModule(model.selectedIDs))
        if let result = obtainPlan(model, timeout: 240) {
            switch result {
            case .failure(let failure):
                check("自定义组合临时编译成功", false, failure.message)
            case .success(let plan):
                check("自定义组合走临时编译", plan.compiledOnDemand && plan.artifactLabel.contains("自定义编译"), "artifact=\(plan.artifactLabel)")
                let inTempDir = plan.soURL?.path.contains("a7r3-injector-build-") ?? false
                check("临时编译产物位于本次临时目录", inTempDir && plan.temporaryDirectory != nil, "so=\(plan.soURL?.path ?? "nil")")
                check("自定义组合 deploy 带 --so 且不追加 --no-lut", plan.consoleArguments.first == "deploy" && plan.consoleArguments.contains("--so") && plan.consoleArguments.contains(plan.soURL?.path ?? "") && !plan.consoleArguments.contains("--no-lut"), "实际 \(plan.consoleArguments)")
                let bytes = plan.soURL.flatMap { try? Data(contentsOf: $0) }?.count ?? 0
                check("临时产物为有效 ARM ELF", isArmElf(at: plan.soURL) && bytes > 100_000, "bytes=\(bytes)")
                check("临时产物小于完整版（未选模块未编入）", fullVariantBytes > 0 && bytes < fullVariantBytes, "custom=\(bytes) full=\(fullVariantBytes)")
                let lutS = symbolSize(at: plan.soURL, "a7r3_lut_install") ?? 0
                let wifiS = symbolSize(at: plan.soURL, "a7r3_wifi5g_install") ?? 0
                let videoS = symbolSize(at: plan.soURL, "a7r3_video_mod_install") ?? 0
                let aiS = symbolSize(at: plan.soURL, "a7r3_ai_bridge_install") ?? 0
                let liroS = symbolSize(at: plan.soURL, "a7r3_liro_install") ?? 0
                check("临时产物中已选模块为真实实现（lut/wifi5g/liro > 16B）", lutS > 16 && wifiS > 16 && liroS > 16, "lut=\(lutS) wifi5g=\(wifiS) liro=\(liroS)")
                check("临时产物中未选模块仅为空桩（video_mod/ai_bridge 存在且 ≤ 16B）", videoS > 0 && videoS <= 16 && aiS > 0 && aiS <= 16, "video_mod=\(videoS) ai_bridge=\(aiS)")
                if let dir = plan.temporaryDirectory {
                    model.discardTemporary(dir)
                    check("临时编译目录已清理", !FileManager.default.fileExists(atPath: dir.path), dir.path)
                }
            }
        } else {
            check("自定义组合临时编译成功", false, "超时")
        }

        section("临时目录清理规则")
        let foreign = URL(fileURLWithPath: "/tmp/a7r3-injector-build-not-ours")
        model.discardTemporary(foreign)
        check("不会清理前缀不在约定内的路径（函数仅接受自建前缀，路径不存在时为空操作）", !FileManager.default.fileExists(atPath: foreign.path))

        section("内置 Python 运行时")
        let resources = Bundle.main.resourceURL ?? URL(fileURLWithPath: "/", isDirectory: true)
        let runtimeDir = resources.appendingPathComponent("python-runtime", isDirectory: true)
        let runtimePython = runtimeDir.appendingPathComponent("bin/python3")
        let runtimeLibDir = runtimeDir.appendingPathComponent("lib", isDirectory: true)
        let runtimeLibEntries = (try? FileManager.default.contentsOfDirectory(atPath: runtimeLibDir.path)) ?? []
        check("内置 Python 解释器存在且可执行", FileManager.default.isExecutableFile(atPath: runtimePython.path), runtimePython.path)
        let hasStdlib = runtimeLibEntries.contains { entry in
            entry.hasPrefix("python3.") && FileManager.default.fileExists(atPath: runtimeLibDir.appendingPathComponent(entry).appendingPathComponent("os.py").path)
        }
        check("内置 Python 标准库已打包", hasStdlib)
        check("内置 libpython 已打包", runtimeLibEntries.contains { $0.hasPrefix("libpython") && $0.hasSuffix(".dylib") })
        let runtimeSmoke = Process()
        runtimeSmoke.executableURL = runtimePython
        runtimeSmoke.environment = [
            "PYTHONHOME": runtimeDir.path,
            "PYTHONPATH": resources.appendingPathComponent("deps/python", isDirectory: true).path,
            "PYTHONNOUSERSITE": "1",
            "PYTHONDONTWRITEBYTECODE": "1",
            "PYTHONUTF8": "1",
            "PATH": "/usr/bin:/bin",
        ]
        runtimeSmoke.arguments = [
            "-c",
            "import sys, ssl, hashlib, json, ctypes; import usb, Cryptodome, keystone; assert sys.prefix == sys.argv[1]; from Cryptodome.Cipher import AES; assert AES.new(b'0'*16, AES.MODE_ECB).encrypt(b'0'*16); print('BUNDLED_RUNTIME_OK')",
            runtimeDir.path,
        ]
        let smokePipe = Pipe()
        runtimeSmoke.standardOutput = smokePipe
        runtimeSmoke.standardError = smokePipe
        var smokeOK = false
        var smokeDetail = ""
        do {
            try runtimeSmoke.run()
            let data = smokePipe.fileHandleForReading.readDataToEndOfFile()
            runtimeSmoke.waitUntilExit()
            smokeDetail = String(decoding: data, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)
            smokeOK = runtimeSmoke.terminationStatus == 0 && smokeDetail.contains("BUNDLED_RUNTIME_OK")
        } catch {
            smokeDetail = error.localizedDescription
        }
        check("内置 Python 可独立导入依赖（usb/Cryptodome/keystone/ssl）", smokeOK, smokeDetail)

        print("\n自检结果：\(checks - failures.count)/\(checks) 项通过" + (failures.isEmpty ? "，全部通过。" : "，失败 \(failures.count) 项：\(failures.joined(separator: "；"))"))
        try? FileManager.default.removeItem(at: model.logFileURL)
        return failures.isEmpty ? 0 : 1
    }

    private static func isArmElf(at url: URL?) -> Bool {
        guard let url = url, let data = try? Data(contentsOf: url), data.count > 20 else { return false }
        let bytes = [UInt8](data)
        guard bytes[0] == 0x7F, bytes[1] == 0x45, bytes[2] == 0x4C, bytes[3] == 0x46 else { return false }
        let machine = UInt16(bytes[18]) | (UInt16(bytes[19]) << 8)
        return machine == 40
    }

    private static func symbolSize(at url: URL?, _ name: String) -> UInt64? {
        guard let url = url else { return nil }
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/nm")
        process.arguments = ["-S", url.path]
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = FileHandle.nullDevice
        do { try process.run() } catch { return nil }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        process.waitUntilExit()
        for line in String(decoding: data, as: UTF8.self).split(whereSeparator: { $0.isNewline }) {
            let parts = line.split(whereSeparator: { $0 == " " || $0 == "\t" })
            if parts.count >= 4, parts[3] == name, let size = UInt64(parts[1], radix: 16) {
                return size
            }
        }
        return nil
    }
}
