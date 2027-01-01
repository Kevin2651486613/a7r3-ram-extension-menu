import SwiftUI

struct RootView: View {
    @ObservedObject var model: AppModel
    @State private var showAbout = false

    var body: some View {
        VStack(spacing: 0) {
            TopBar(model: model, onAbout: { showAbout = true })
                .padding(.leading, 96)
                .padding(.trailing, 26)
                .padding(.top, 16)
                .padding(.bottom, 14)

            ScrollView(.vertical) {
                VStack(alignment: .leading, spacing: 20) {
                    StatusSheet(model: model)
                    FeatureSheet(model: model)
                    LogSheet(model: model)
                }
                .padding(.horizontal, 30)
                .padding(.top, 6)
                .padding(.bottom, 28)
                .frame(maxWidth: 960)
                .frame(maxWidth: .infinity)
            }

            FooterNote()
                .padding(.horizontal, 34)
                .padding(.bottom, 14)
                .frame(maxWidth: 960, alignment: .leading)
                .frame(maxWidth: .infinity)
        }
        .background(Theme.canvas.ignoresSafeArea())
        .sheet(isPresented: $showAbout) {
            AboutView(version: model.appVersion,
                      upstreamRepo: model.upstreamRepo,
                      upstreamTag: model.upstreamTag,
                      upstreamCommit: model.upstreamCommit,
                      onClose: { showAbout = false })
        }
    }
}

// MARK: - Top bar

struct TopBar: View {
    @ObservedObject var model: AppModel
    let onAbout: () -> Void

    var body: some View {
        HStack(spacing: 10) {
            SealMark(size: 30)
            VStack(alignment: .leading, spacing: 0) {
                Text("A7R3 一键注入")
                    .font(.songti(21, black: true))
                    .foregroundStyle(Theme.ink)
                Text("拓展菜单 · 纯内存注入")
                    .font(.system(size: 10, weight: .medium))
                    .tracking(0.8)
                    .foregroundStyle(Theme.inkTertiary)
            }
            Spacer()
            AppearanceMenu(model: model)
            Button("关于", action: onAbout)
                .buttonStyle(TextButtonStyle())
                .help("查看版本信息")
        }
        .frame(height: 32)
    }
}

struct AppearanceMenu: View {
    @ObservedObject var model: AppModel
    @State private var hovering = false
    @State private var isPresented = false

    var body: some View {
        Button {
            isPresented.toggle()
        } label: {
            HStack(spacing: 6) {
                Text("外观")
                    .font(.system(size: 12))
                    .foregroundStyle(Theme.inkTertiary)
                Text(model.theme.title)
                    .font(.system(size: 12, weight: .medium))
                    .foregroundStyle(Theme.ink)
                Image(systemName: "chevron.down")
                    .font(.system(size: 8, weight: .semibold))
                    .foregroundStyle(Theme.inkTertiary)
                    .rotationEffect(.degrees(isPresented ? 180 : 0))
            }
            .padding(.horizontal, 7)
            .frame(height: 26)
            .background(
                RoundedRectangle(cornerRadius: 6, style: .continuous)
                    .fill(Theme.ink.opacity(hovering || isPresented ? 0.05 : 0)))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .fixedSize()
        .onHover { hovering = $0 }
        .popover(isPresented: $isPresented, arrowEdge: .bottom) {
            AppearanceList(model: model) {
                isPresented = false
            }
        }
        .help("切换界面外观：白色 / 黑色 / 跟随系统")
    }
}

private struct AppearanceList: View {
    @ObservedObject var model: AppModel
    let dismiss: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 1) {
            Text("界面外观")
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(Theme.inkTertiary)
                .padding(.horizontal, 12)
                .padding(.top, 10)
                .padding(.bottom, 5)

            ForEach(ThemePreference.allCases, id: \.self) { preference in
                OptionRow(
                    title: preference.title,
                    selected: model.theme == preference,
                    action: {
                        model.setTheme(preference)
                        dismiss()
                    })
            }
        }
        .frame(width: 176)
        .padding(.bottom, 8)
        .background(Theme.sheet)
    }
}

private struct OptionRow: View {
    let title: String
    let selected: Bool
    let action: () -> Void
    @State private var hovering = false

    var body: some View {
        Button(action: action) {
            HStack(spacing: 8) {
                Image(systemName: "checkmark")
                    .font(.system(size: 9.5, weight: .bold))
                    .foregroundStyle(Theme.accent)
                    .frame(width: 12)
                    .opacity(selected ? 1 : 0)
                Text(title)
                    .font(.system(size: 12.5, weight: selected ? .semibold : .regular))
                    .foregroundStyle(Theme.ink)
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 8)
            .frame(height: 26)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(
                RoundedRectangle(cornerRadius: 6, style: .continuous)
                    .fill(Theme.ink.opacity(hovering ? 0.05 : 0)))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .padding(.horizontal, 5)
        .onHover { hovering = $0 }
    }
}

// MARK: - Status & action sheet

struct StatusSheet: View {
    @ObservedObject var model: AppModel

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .center, spacing: 12) {
                StatusGlyph(model: model)
                VStack(alignment: .leading, spacing: 3) {
                    Text(statusTitle)
                        .font(.system(size: 15, weight: .semibold))
                        .foregroundStyle(Theme.ink)
                    Text(statusDetail)
                        .font(.system(size: 12))
                        .foregroundStyle(Theme.inkSecondary)
                        .lineSpacing(2)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                Button("刷新") {
                    model.refreshCameraState(showChecking: true)
                }
                .buttonStyle(TextButtonStyle())
                .disabled(model.busy)
                .help("立即重新检测相机 USB 状态")
            }
            .padding(.leading, 20)
            .padding(.trailing, 12)
            .padding(.vertical, 14)
            .frame(minHeight: 62)

            Rectangle()
                .fill(Theme.hairline)
                .frame(height: 1)

            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("注入内容")
                        .font(.system(size: 12))
                        .foregroundStyle(Theme.inkTertiary)
                    Text(model.selectionSummary)
                        .font(.system(size: 12.5, weight: .medium))
                        .foregroundStyle(Theme.ink)
                        .lineLimit(1)
                }
                Spacer(minLength: 8)
                Button("安全卸载") {
                    model.beginQuit()
                }
                .buttonStyle(SecondaryButtonStyle(compact: true))
                .disabled(!model.canSafelyUnload)
                .help("通知相机中的拓展菜单退出并恢复全部原生钩子（仅 Service Mode 可用）")
                Button {
                    model.inject()
                } label: {
                    HStack(spacing: 6) {
                        if model.busy {
                            ProgressView()
                                .controlSize(.mini)
                                .tint(Theme.onAccent)
                        }
                        Text(model.busy ? "处理中…" : "一键注入")
                    }
                }
                .buttonStyle(PrimaryButtonStyle(compact: true))
                .disabled(!model.canInjectNow)
                .keyboardShortcut(.return, modifiers: [.command])
                .help("把勾选的功能纯内存注入相机（⌘↩）")
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 10)
            .frame(minHeight: 52)

            if let outcome = model.outcome {
                Rectangle()
                    .fill(Theme.hairline)
                    .frame(height: 1)
                OutcomeRow(outcome: outcome)
            } else if let loadError = model.manifestLoadError {
                Rectangle()
                    .fill(Theme.hairline)
                    .frame(height: 1)
                OutcomeRow(outcome: Outcome(text: "功能清单读取失败：\(loadError)", tone: .danger))
            } else if model.busy {
                ProgressRail(progress: 0.42)
            }
        }
        .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Theme.sheet))
        .overlay(
            RoundedRectangle(cornerRadius: 12, style: .continuous)
                .stroke(model.busy ? Theme.accent.opacity(0.6) : Theme.hairline, lineWidth: 1))
        .shadow(color: Color.black.opacity(0.025), radius: 2, y: 1)
        .animation(.easeOut(duration: 0.15), value: model.busy)
        .animation(.easeOut(duration: 0.15), value: model.outcome)
    }

    private var statusTitle: String {
        if model.busy { return model.busyHeadline }
        switch model.cameraState {
        case .checking: return "正在检测相机…"
        case .noCamera: return "未检测到相机"
        case .massStorage: return "已连接 · Mass Storage"
        case .serviceMode: return "已连接 · Service Mode"
        case .failed: return "检测失败"
        }
    }

    private var statusDetail: String {
        if model.busy { return model.busyMessage }
        switch model.cameraState {
        case .checking:
            return "正在读取 USB 连接状态…"
        case .noCamera:
            return "请用数据线连接 ILCE-7RM3（固件 v3.10）并开机，USB 连接设为「大容量存储」或保持 Service Mode。"
        case .massStorage:
            return "054c:0bff · 注入时会请求一次管理员授权，把 USB 切换到 Service Mode。"
        case .serviceMode(let pid):
            return "\(pid) · 已就绪，可直接把勾选的功能写入相机内存。"
        case .failed(let message):
            return message
        }
    }
}

private struct StatusGlyph: View {
    @ObservedObject var model: AppModel

    var body: some View {
        Group {
            if model.busy || model.cameraState == .checking {
                ProgressView()
                    .controlSize(.small)
                    .tint(Theme.accent)
            } else {
                Circle()
                    .fill(color)
                    .frame(width: 8, height: 8)
            }
        }
        .frame(width: 16, height: 16)
    }

    private var color: Color {
        switch model.cameraState {
        case .massStorage, .serviceMode:
            return Theme.accent
        case .noCamera:
            return Theme.inkTertiary
        case .failed:
            return Theme.danger
        case .checking:
            return Theme.accent
        }
    }
}

struct OutcomeRow: View {
    let outcome: Outcome

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Image(systemName: icon)
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(color)
            Text(outcome.text)
                .font(.system(size: 12.5))
                .lineSpacing(2.5)
                .foregroundStyle(outcome.tone == .danger ? Theme.danger : Theme.ink)
                .fixedSize(horizontal: false, vertical: true)
                .textSelection(.enabled)
            Spacer(minLength: 0)
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 12)
        .transition(.opacity)
    }

    private var icon: String {
        switch outcome.tone {
        case .neutral: return "info.circle"
        case .success: return "checkmark.circle.fill"
        case .danger: return "exclamationmark.triangle"
        }
    }

    private var color: Color {
        switch outcome.tone {
        case .neutral: return Theme.inkSecondary
        case .success: return Theme.accent
        case .danger: return Theme.danger
        }
    }
}

// MARK: - Feature selection sheet

struct FeatureSheet: View {
    @ObservedObject var model: AppModel

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                Text("注入功能")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(Theme.ink)
                Text("只编译并注入你勾选的模块；未勾选的模块不编译，拓展菜单里也不会出现。")
                    .font(.system(size: 11.5))
                    .foregroundStyle(Theme.inkTertiary)
                    .lineLimit(1)
                Spacer(minLength: 8)
                Text("\(model.selectedIDs.count) / \(model.catalog.features.count) 项 · 约 \(model.estimatedKB) KB")
                    .font(.monoLabel(10.5))
                    .foregroundStyle(Theme.inkTertiary)
                    .fixedSize()
            }
            .padding(.horizontal, 18)
            .padding(.top, 16)
            .padding(.bottom, 11)

            HStack(spacing: 8) {
                ForEach(model.catalog.profiles) { profile in
                    PresetPill(
                        title: profile.title,
                        count: model.catalog.profileSet(profile).count,
                        selected: model.activeProfile?.id == profile.id,
                        action: { model.applyPreset(profile) })
                        .disabled(model.busy)
                }
                PresetPill(
                    title: "自定义",
                    count: nil,
                    selected: model.isCustomMode,
                    action: { model.applyCustom() })
                    .disabled(model.busy)
                Spacer(minLength: 0)
                if model.selectedIDs.isEmpty && !model.catalog.features.isEmpty {
                    Text("至少勾选一项才能注入")
                        .font(.system(size: 11.5, weight: .medium))
                        .foregroundStyle(Theme.danger)
                }
            }
            .padding(.horizontal, 18)
            .padding(.bottom, 13)

            Rectangle()
                .fill(Theme.hairline)
                .frame(height: 1)

            if model.isCustomMode {
                HStack(spacing: 8) {
                    Text("逐项勾选所需功能")
                        .font(.system(size: 11, weight: .medium))
                        .foregroundStyle(Theme.accent)
                    Spacer(minLength: 8)
                    ListActionButton(title: "全选", action: { model.selectAllFeatures() })
                    ListActionButton(title: "全不选", action: { model.clearAllFeatures() })
                }
                .padding(.horizontal, 18)
                .padding(.vertical, 9)
                .disabled(model.busy)
            }

            ForEach(model.catalog.groups) { group in
                categoryHeader(group)
                ForEach(group.features, id: \.id) { feature in
                    FeatureRow(model: model, feature: feature)
                }
            }

            Rectangle()
                .fill(Theme.hairline)
                .frame(height: 1)
                .padding(.top, 4)

            Text("勾选某项会自动带上它依赖的基础模块；取消基础模块时，依赖它的已选功能会一起取消。未勾选的模块不参与编译，不占相机内存，拓展菜单里只显示已勾选的功能。自定义组合在注入时于本机临时编译（需 LLVM 与 v3.10 固件库），产物用后即删，不保存、不固化。")
                .font(.system(size: 11))
                .lineSpacing(3)
                .foregroundStyle(Theme.inkTertiary)
                .fixedSize(horizontal: false, vertical: true)
                .padding(.horizontal, 18)
                .padding(.vertical, 12)
        }
        .sheet()
    }

    private func categoryHeader(_ group: FeatureCatalog.CategoryGroup) -> some View {
        let chosen = group.features.filter { model.selectedIDs.contains($0.id) }.count
        return HStack(spacing: 8) {
            Text(group.title)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(Theme.inkTertiary)
            Text("\(chosen)/\(group.features.count)")
                .font(.monoLabel(10))
                .foregroundStyle(Theme.inkTertiary)
            Rectangle()
                .fill(Theme.hairline)
                .frame(height: 1)
        }
        .padding(.horizontal, 18)
        .padding(.top, 15)
        .padding(.bottom, 4)
    }
}

struct PresetPill: View {
    let title: String
    let count: Int?
    let selected: Bool
    let action: () -> Void
    @Environment(\.isEnabled) private var enabled
    @State private var hovering = false

    var body: some View {
        Button(action: action) {
            HStack(spacing: 5) {
                Text(title)
                    .font(.system(size: 12.5, weight: selected ? .semibold : .medium))
                if let count {
                    Text("\(count)")
                        .font(.monoLabel(10))
                        .opacity(selected ? 0.85 : 0.7)
                }
            }
            .foregroundStyle(selected ? Theme.accent : Theme.inkSecondary)
            .padding(.horizontal, 11)
            .frame(height: 28)
            .background(
                RoundedRectangle(cornerRadius: 8, style: .continuous)
                    .fill(selected ? Theme.accent.opacity(0.11) : (hovering && enabled ? Theme.tint : Color.clear)))
            .overlay(
                RoundedRectangle(cornerRadius: 8, style: .continuous)
                    .stroke(selected ? Theme.accent.opacity(0.35) : Theme.lineStrong.opacity(hovering && enabled ? 1 : 0.7), lineWidth: 1))
            .opacity(enabled ? 1 : 0.45)
            .animation(.easeOut(duration: 0.12), value: hovering)
            .animation(.easeOut(duration: 0.15), value: selected)
        }
        .buttonStyle(.plain)
        .onHover { hovering = $0 }
        .help(count.map { "切换到「\(title)」预设（\($0) 项功能）" } ?? "进入自定义模式：默认全不选，逐项勾选所需功能")
    }
}

struct ListActionButton: View {
    let title: String
    let action: () -> Void
    @Environment(\.isEnabled) private var enabled
    @State private var hovering = false

    var body: some View {
        Button(action: action) {
            Text(title)
                .font(.system(size: 11.5, weight: .medium))
                .foregroundStyle(Theme.inkSecondary)
                .padding(.horizontal, 10)
                .frame(height: 24)
                .background(
                    RoundedRectangle(cornerRadius: 7, style: .continuous)
                        .fill(hovering && enabled ? Theme.tint : Color.clear))
                .overlay(
                    RoundedRectangle(cornerRadius: 7, style: .continuous)
                        .stroke(Theme.lineStrong.opacity(hovering && enabled ? 1 : 0.7), lineWidth: 1))
                .opacity(enabled ? 1 : 0.45)
                .animation(.easeOut(duration: 0.12), value: hovering)
        }
        .buttonStyle(.plain)
        .onHover { hovering = $0 }
    }
}

struct FeatureRow: View {
    @ObservedObject var model: AppModel
    let feature: FeatureDefinition
    @State private var hovering = false

    private var checked: Bool {
        model.selectedIDs.contains(feature.id)
    }

    private var removal: Int {
        model.removalCount(for: feature.id)
    }

    var body: some View {
        Button {
            model.toggleFeature(feature.id)
        } label: {
            HStack(alignment: .center, spacing: 10) {
                checkbox
                VStack(alignment: .leading, spacing: 2) {
                    Text(feature.nameZh)
                        .font(.system(size: 12.5, weight: checked ? .medium : .regular))
                        .foregroundStyle(checked ? Theme.ink : Theme.inkSecondary)
                        .lineLimit(1)
                    Text(feature.descriptionZh)
                        .font(.system(size: 11))
                        .foregroundStyle(Theme.inkTertiary)
                        .lineLimit(1)
                        .truncationMode(.tail)
                }
                Spacer(minLength: 8)
                if checked && removal > 1 {
                    Text("联动 \(removal) 项")
                        .font(.system(size: 10.5, weight: .medium))
                        .foregroundStyle(Theme.inkTertiary)
                        .fixedSize()
                        .help("取消这一项会同时取消依赖它的其他 \(removal - 1) 项已选功能")
                }
                if feature.requiresKmod {
                    Text("内核模块")
                        .font(.system(size: 10, weight: .medium))
                        .foregroundStyle(Theme.inkTertiary)
                        .padding(.horizontal, 6)
                        .padding(.vertical, 2)
                        .overlay(
                            RoundedRectangle(cornerRadius: 4, style: .continuous)
                                .stroke(Theme.lineStrong, lineWidth: 1))
                        .fixedSize()
                        .help("使用这一项会同时加载 a7r3_fl4.ko 内核模块")
                }
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 6)
            .frame(minHeight: 42)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(
                RoundedRectangle(cornerRadius: 6, style: .continuous)
                    .fill(hovering && !model.busy ? Theme.ink.opacity(0.04) : Color.clear))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .disabled(model.busy)
        .opacity(model.busy ? 0.55 : 1)
        .padding(.horizontal, 8)
        .onHover { hovering = $0 }
        .help(tooltip)
    }

    private var checkbox: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 4, style: .continuous)
                .fill(checked ? Theme.accent : Color.clear)
                .frame(width: 15, height: 15)
            RoundedRectangle(cornerRadius: 4, style: .continuous)
                .stroke(checked ? Theme.accent : Theme.lineStrong, lineWidth: 1)
                .frame(width: 15, height: 15)
            Image(systemName: "checkmark")
                .font(.system(size: 8.5, weight: .bold))
                .foregroundStyle(Theme.sealInk)
                .opacity(checked ? 1 : 0)
        }
        .frame(width: 16, height: 18)
        .animation(.easeOut(duration: 0.12), value: checked)
    }

    private var tooltip: String {
        var lines = [feature.descriptionZh]
        if !feature.requires.isEmpty {
            let names = feature.requires.map { model.catalog.feature($0)?.nameZh ?? $0 }
            lines.append("依赖：" + names.joined(separator: "、"))
        }
        lines.append("预估内存：约 \(feature.bssEstKb) KB")
        if feature.requiresKmod {
            lines.append("需要内核模块 a7r3_fl4.ko")
        }
        return lines.joined(separator: "\n")
    }
}

// MARK: - Log sheet

struct LogSheet: View {
    @ObservedObject var model: AppModel
    @State private var expanded = true

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 8) {
                Text("运行日志")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(Theme.ink)
                Text("本次运行的控制台输出，同时写入本机日志文件")
                    .font(.system(size: 11.5))
                    .foregroundStyle(Theme.inkTertiary)
                    .lineLimit(1)
                Spacer(minLength: 8)
                Button("打开日志文件") {
                    model.openLog()
                }
                .buttonStyle(TextButtonStyle(size: 12))
                .help("用默认应用打开 ~/Library/Logs/A7R3Injector/last-run.log")
                Button(expanded ? "收起" : "展开") {
                    expanded.toggle()
                }
                .buttonStyle(TextButtonStyle(size: 12))
                .help(expanded ? "收起运行日志" : "展开运行日志")
            }
            .padding(.horizontal, 18)
            .padding(.top, 14)
            .padding(.bottom, 10)

            if expanded {
                Rectangle()
                    .fill(Theme.hairline)
                    .frame(height: 1)
                LogTextView(text: model.logText)
            }
        }
        .sheet()
    }
}

struct LogTextView: View {
    let text: String

    var body: some View {
        ScrollViewReader { proxy in
            ScrollView(.vertical) {
                VStack(alignment: .leading, spacing: 0) {
                    Text(text.isEmpty ? "等待操作…" : text)
                        .font(.system(size: 11, design: .monospaced))
                        .foregroundStyle(text.isEmpty ? Theme.inkTertiary : Theme.inkSecondary)
                        .lineSpacing(2.5)
                        .textSelection(.enabled)
                        .frame(maxWidth: .infinity, alignment: .leading)
                    Color.clear
                        .frame(height: 1)
                        .id("log-bottom")
                }
                .padding(.horizontal, 18)
                .padding(.vertical, 12)
            }
            .frame(height: 150)
            .onChange(of: text) { _ in
                DispatchQueue.main.async {
                    proxy.scrollTo("log-bottom", anchor: .bottom)
                }
            }
        }
    }
}

struct FooterNote: View {
    var body: some View {
        HStack(spacing: 14) {
            Text("只写相机 RAM，不改动闪存与 NAND")
            Spacer(minLength: 12)
            Text("MENU → 第 7 大类「拓展菜单」")
                .font(.system(size: 10.5, design: .monospaced))
            Spacer(minLength: 12)
            Text("重启相机即恢复原厂菜单")
        }
        .font(.system(size: 11))
        .foregroundStyle(Theme.inkTertiary)
    }
}
