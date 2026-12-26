import Cocoa

private enum CameraState {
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

private enum SwitchOutcome {
    case success(String)
    case cancelled
    case failed(String)
}

private extension NSColor {
    convenience init(hex: UInt32, alpha: CGFloat = 1) {
        self.init(
            srgbRed: CGFloat((hex >> 16) & 0xFF) / 255.0,
            green: CGFloat((hex >> 8) & 0xFF) / 255.0,
            blue: CGFloat(hex & 0xFF) / 255.0,
            alpha: alpha
        )
    }
}

private enum ThemePreference: Int {
    case light = 0
    case dark = 1
    case system = 2

    static let defaultsKey = "A7R3Injector.appearance"

    var appearance: NSAppearance? {
        switch self {
        case .light: return NSAppearance(named: .aqua)
        case .dark: return NSAppearance(named: .darkAqua)
        case .system: return nil
        }
    }
}

private enum OutcomeTone {
    case neutral
    case success
    case danger
}

/// Claude-inspired palette: warm ivory, espresso text and the signature orange accent.
private struct ThemePalette {
    let windowBackground: NSColor
    let cardBackground: NSColor
    let cardBorder: NSColor
    let primaryText: NSColor
    let secondaryText: NSColor
    let tertiaryText: NSColor
    let accent: NSColor
    let accentSoft: NSColor
    let onAccent: NSColor
    let logBackground: NSColor
    let logBorder: NSColor
    let logText: NSColor
    let success: NSColor
    let successSoft: NSColor
    let danger: NSColor
    let dangerSoft: NSColor

    static let light = ThemePalette(
        windowBackground: NSColor(hex: 0xFAF8F4),
        cardBackground: NSColor(hex: 0xFFFEFB),
        cardBorder: NSColor(hex: 0xEADFD3),
        primaryText: NSColor(hex: 0x2D2621),
        secondaryText: NSColor(hex: 0x74685E),
        tertiaryText: NSColor(hex: 0x9B9084),
        accent: NSColor(hex: 0xD97757),
        accentSoft: NSColor(hex: 0xFBEEE7),
        onAccent: NSColor(hex: 0xFFFCF8),
        logBackground: NSColor(hex: 0xF4EFE7),
        logBorder: NSColor(hex: 0xE9DFD3),
        logText: NSColor(hex: 0x3A312B),
        success: NSColor(hex: 0x2E8A61),
        successSoft: NSColor(hex: 0xECF6F0),
        danger: NSColor(hex: 0xC0493E),
        dangerSoft: NSColor(hex: 0xFBECE8)
    )

    static let dark = ThemePalette(
        windowBackground: NSColor(hex: 0x1E1C19),
        cardBackground: NSColor(hex: 0x2A2622),
        cardBorder: NSColor(hex: 0x423A33),
        primaryText: NSColor(hex: 0xFAF3EC),
        secondaryText: NSColor(hex: 0xBCB0A3),
        tertiaryText: NSColor(hex: 0x8E8377),
        accent: NSColor(hex: 0xE18B6A),
        accentSoft: NSColor(hex: 0x3B2B24),
        onAccent: NSColor(hex: 0x211A16),
        logBackground: NSColor(hex: 0x181614),
        logBorder: NSColor(hex: 0x3B342D),
        logText: NSColor(hex: 0xEEE5DA),
        success: NSColor(hex: 0x72C99C),
        successSoft: NSColor(hex: 0x20352B),
        danger: NSColor(hex: 0xEF8B7E),
        dangerSoft: NSColor(hex: 0x3B2723)
    )
}

/// Warm, rounded card whose surface follows the selected theme.
private final class CardView: NSView {
    var fillColor: NSColor = .controlBackgroundColor { didSet { needsDisplay = true } }
    var strokeColor: NSColor = .separatorColor { didSet { needsDisplay = true } }

    override func draw(_ dirtyRect: NSRect) {
        super.draw(dirtyRect)
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let path = NSBezierPath(roundedRect: rect, xRadius: 16, yRadius: 16)
        fillColor.setFill()
        path.fill()
        strokeColor.setStroke()
        path.lineWidth = 1
        path.stroke()
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {

    // MARK: - UI

    private var window: NSWindow!
    private var rootStack: NSStackView!
    private var headingLabel: NSTextField!
    private var subtitleLabel: NSTextField!
    private var themeCaption: NSTextField!
    private var themeControl: NSSegmentedControl!
    private var cardView: CardView!
    private var statusDot: NSTextField!
    private var spinner: NSProgressIndicator!
    private var statusTitle: NSTextField!
    private var statusDetail: NSTextField!
    private var injectButton: NSButton!
    private var refreshButton: NSButton!
    private var quitButton: NSButton!
    private var openLogButton: NSButton!
    private var outcomeLabel: NSTextField!
    private var helperLabel: NSTextField!
    private var logHeaderLabel: NSTextField!
    private var logScroll: NSScrollView!
    private var footerLabel: NSTextField!
    private var logView: NSTextView!

    // MARK: - Runtime state

    private let fm = FileManager.default
    private let logFont = NSFont.monospacedSystemFont(ofSize: 11.5, weight: .regular)
    private var logHandle: FileHandle?
    private var logURL: URL?
    private var timer: Timer?
    private var cameraState: CameraState = .checking
    private var detecting = false
    private var busy = false
    private var busyHeadline = ""
    private var busyMessage = ""
    private var actionOutput = ""
    private var outcomeTone: OutcomeTone = .neutral

    private static let clockFormatter: DateFormatter = {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "HH:mm:ss"
        return f
    }()

    // MARK: - Theme

    private var storedThemePreference: ThemePreference {
        if let raw = UserDefaults.standard.object(forKey: ThemePreference.defaultsKey) as? Int,
           let pref = ThemePreference(rawValue: raw) {
            return pref
        }
        return .system
    }

    private var isDarkAppearance: Bool {
        switch storedThemePreference {
        case .light: return false
        case .dark: return true
        case .system:
            let match = NSApp.effectiveAppearance.bestMatch(from: [.aqua, .darkAqua])
            return match == .darkAqua
        }
    }

    private var palette: ThemePalette { isDarkAppearance ? .dark : .light }

    private func applyStoredThemeAppearance() {
        NSApp.appearance = storedThemePreference.appearance
    }

    private func applyTheme() {
        let pref = storedThemePreference
        NSApp.appearance = pref.appearance
        themeControl?.selectedSegment = pref.rawValue
        applyColors()
        render()
    }

    private func outcomeColor(for tone: OutcomeTone) -> NSColor {
        switch tone {
        case .neutral: return palette.secondaryText
        case .success: return palette.success
        case .danger: return palette.danger
        }
    }

    private func cardSurface(for state: CameraState) -> (fill: NSColor, stroke: NSColor) {
        let p = palette
        if busy { return (p.accentSoft, p.accent.withAlphaComponent(0.45)) }
        switch state {
        case .massStorage:
            return (p.accentSoft, p.accent.withAlphaComponent(0.45))
        case .serviceMode:
            return (p.successSoft, p.success.withAlphaComponent(0.30))
        case .failed:
            return (p.dangerSoft, p.danger.withAlphaComponent(0.30))
        default:
            return (p.cardBackground, p.cardBorder)
        }
    }

    private func applyColors() {
        let p = palette
        window?.backgroundColor = p.windowBackground
        headingLabel?.textColor = p.primaryText
        subtitleLabel?.textColor = p.secondaryText
        themeCaption?.textColor = p.secondaryText
        helperLabel?.textColor = p.secondaryText
        statusTitle?.textColor = p.primaryText
        statusDetail?.textColor = p.secondaryText
        logHeaderLabel?.textColor = p.primaryText
        footerLabel?.textColor = p.tertiaryText
        outcomeLabel?.textColor = outcomeColor(for: outcomeTone)

        let surface = cardSurface(for: cameraState)
        cardView?.fillColor = surface.fill
        cardView?.strokeColor = surface.stroke

        logScroll?.backgroundColor = p.logBackground
        logScroll?.layer?.backgroundColor = p.logBackground.cgColor
        logScroll?.layer?.borderColor = p.logBorder.cgColor
        logScroll?.layer?.borderWidth = 1
        logView?.backgroundColor = p.logBackground
        logView?.textColor = p.logText
        if let storage = logView?.textStorage {
            let count = (logView.string as NSString).length
            if count > 0 {
                storage.addAttribute(.foregroundColor, value: p.logText, range: NSRange(location: 0, length: count))
            }
        }

        injectButton?.bezelColor = p.accent
        injectButton?.contentTintColor = p.onAccent
        refreshButton?.contentTintColor = p.primaryText
        quitButton?.contentTintColor = p.primaryText
        openLogButton?.contentTintColor = p.primaryText
        themeControl?.selectedSegmentBezelColor = p.accent
    }

    @objc private func themeChanged(_ sender: NSSegmentedControl) {
        let pref = ThemePreference(rawValue: sender.selectedSegment) ?? .system
        UserDefaults.standard.set(pref.rawValue, forKey: ThemePreference.defaultsKey)
        applyTheme()
    }

    @objc private func systemAppearanceChanged(_ notification: Notification) {
        DispatchQueue.main.async { [weak self] in
            guard let self = self, self.storedThemePreference == .system else { return }
            self.applyTheme()
            self.appendLog("系统外观已变化，已切换到\(self.isDarkAppearance ? "深色" : "浅色")。")
        }
    }

    // MARK: - Bundle paths

    private var resourcesURL: URL { Bundle.main.resourceURL! }
    private var repoURL: URL { resourcesURL.appendingPathComponent("repo", isDirectory: true) }
    private var helperURL: URL { resourcesURL.appendingPathComponent("bin/switch_senser") }
    private var depsPythonURL: URL { resourcesURL.appendingPathComponent("deps/python", isDirectory: true) }
    private var libusbURL: URL { resourcesURL.appendingPathComponent("deps/lib/libusb-1.0.0.dylib") }
    private var consoleScriptURL: URL { repoURL.appendingPathComponent("tools/a7r3_addon_console.py") }

    // MARK: - App lifecycle

    func applicationDidFinishLaunching(_ notification: Notification) {
        prepareLogFile()
        applyStoredThemeAppearance()
        buildWindow()
        window.center()
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)

        DistributedNotificationCenter.default().addObserver(
            self,
            selector: #selector(systemAppearanceChanged(_:)),
            name: NSNotification.Name("AppleInterfaceThemeChangedNotification"),
            object: nil
        )
        applyTheme()

        let t = Timer(timeInterval: 4.0, repeats: true) { [weak self] _ in
            self?.timerFired()
        }
        RunLoop.main.add(t, forMode: .common)
        timer = t

        appendLog("A7R3 一键注入 已启动。")
        appendLog("提示：保持相机开机并连接 USB。只有从 Mass Storage 切换到 Service Mode 时才会请求一次管理员授权。")
        refreshCameraState(showChecking: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }

    func windowShouldClose(_ sender: NSWindow) -> Bool {
        if busy {
            warnBusy()
            return false
        }
        return true
    }

    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        if busy {
            warnBusy()
            return .terminateCancel
        }
        return .terminateNow
    }

    func applicationWillTerminate(_ notification: Notification) {
        timer?.invalidate()
        DistributedNotificationCenter.default().removeObserver(self)
        try? logHandle?.close()
        logHandle = nil
    }

    private func warnBusy() {
        NSSound.beep()
        let alert = NSAlert()
        alert.messageText = "注入正在进行中"
        alert.informativeText = "请等待当前操作完成后再关闭窗口或退出。中途断电、拔线或中断进程都可能使相机进入异常状态。"
        alert.addButton(withTitle: "知道了")
        alert.runModal()
    }

    // MARK: - Log file

    private func prepareLogFile() {
        let dir = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs/A7R3Injector", isDirectory: true)
        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
            let url = dir.appendingPathComponent("last-run.log")
            try Data().write(to: url)
            logURL = url
            logHandle = try FileHandle(forWritingTo: url)
            try? logHandle?.write(contentsOf: Data("=== A7R3 一键注入 · last-run log ===\n".utf8))
        } catch {
            logHandle = nil
        }
    }

    // MARK: - UI construction

    private func makeLabel(_ text: String, size: CGFloat, weight: NSFont.Weight = .regular, color: NSColor = .labelColor) -> NSTextField {
        let label = NSTextField(labelWithString: text)
        label.translatesAutoresizingMaskIntoConstraints = false
        label.font = NSFont.systemFont(ofSize: size, weight: weight)
        label.textColor = color
        label.lineBreakMode = .byWordWrapping
        label.maximumNumberOfLines = 0
        label.isSelectable = false
        label.cell?.wraps = true
        label.cell?.isScrollable = false
        return label
    }

    private func makeButton(_ title: String, action: Selector, primary: Bool = false) -> NSButton {
        let button = NSButton(title: title, target: self, action: action)
        button.translatesAutoresizingMaskIntoConstraints = false
        button.bezelStyle = .rounded
        button.controlSize = primary ? .large : .regular
        button.font = NSFont.systemFont(ofSize: primary ? 15 : 13, weight: primary ? .semibold : .regular)
        if primary {
            button.keyEquivalent = "\r"
            button.bezelColor = palette.accent
            button.contentTintColor = palette.onAccent
        } else {
            button.contentTintColor = palette.primaryText
        }
        return button
    }

    private func addFullWidth(_ view: NSView, to stack: NSStackView) {
        view.translatesAutoresizingMaskIntoConstraints = false
        stack.addArrangedSubview(view)
        view.widthAnchor.constraint(equalTo: stack.widthAnchor).isActive = true
    }

    private func buildWindow() {
        window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 900, height: 740),
            styleMask: [.titled, .closable, .miniaturizable, .resizable],
            backing: .buffered,
            defer: false
        )
        window.title = "A7R3 一键注入"
        window.minSize = NSSize(width: 760, height: 660)
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.backgroundColor = palette.windowBackground
        window.titlebarAppearsTransparent = true

        let content = NSView()
        window.contentView = content

        let main = NSStackView()
        main.orientation = .vertical
        main.alignment = .leading
        main.spacing = 14
        main.translatesAutoresizingMaskIntoConstraints = false
        content.addSubview(main)
        rootStack = main

        NSLayoutConstraint.activate([
            main.leadingAnchor.constraint(equalTo: content.leadingAnchor, constant: 26),
            main.trailingAnchor.constraint(equalTo: content.trailingAnchor, constant: -26),
            main.topAnchor.constraint(equalTo: content.topAnchor, constant: 20),
            main.bottomAnchor.constraint(equalTo: content.bottomAnchor, constant: -14),
        ])

        let titleLabel = makeLabel("A7R3 一键注入", size: 30, weight: .bold, color: palette.primaryText)
        headingLabel = titleLabel
        let sub = makeLabel("Sony ILCE-7RM3 · 固件 v3.10 · 纯 RAM 拓展菜单 · 非固化", size: 13, weight: .medium, color: palette.secondaryText)
        subtitleLabel = sub
        themeCaption = makeLabel("外观", size: 12, weight: .medium, color: palette.secondaryText)

        let control = NSSegmentedControl(
            labels: ["白色", "黑色", "跟随系统"],
            trackingMode: .selectOne,
            target: self,
            action: #selector(themeChanged(_:))
        )
        control.translatesAutoresizingMaskIntoConstraints = false
        control.controlSize = .small
        control.font = NSFont.systemFont(ofSize: 12, weight: .medium)
        control.selectedSegment = storedThemePreference.rawValue
        control.setContentHuggingPriority(.required, for: .horizontal)
        control.setContentCompressionResistancePriority(.required, for: .horizontal)
        themeControl = control

        let themeStack = NSStackView(views: [themeCaption, control])
        themeStack.orientation = .horizontal
        themeStack.alignment = .centerY
        themeStack.spacing = 8
        themeStack.translatesAutoresizingMaskIntoConstraints = false

        let titleRow = NSStackView()
        titleRow.orientation = .horizontal
        titleRow.alignment = .centerY
        titleRow.spacing = 12
        titleRow.translatesAutoresizingMaskIntoConstraints = false
        let spacer = NSView()
        spacer.translatesAutoresizingMaskIntoConstraints = false
        spacer.setContentHuggingPriority(NSLayoutConstraint.Priority(1), for: .horizontal)
        spacer.setContentCompressionResistancePriority(NSLayoutConstraint.Priority(1), for: .horizontal)
        titleRow.addArrangedSubview(titleLabel)
        titleRow.addArrangedSubview(spacer)
        titleRow.addArrangedSubview(themeStack)

        let header = NSStackView(views: [titleRow, sub])
        header.orientation = .vertical
        header.alignment = .leading
        header.spacing = 5
        addFullWidth(header, to: main)
        titleRow.widthAnchor.constraint(equalTo: header.widthAnchor).isActive = true

        addFullWidth(makeStatusCard(), to: main)

        let buttonRow = NSView()
        buttonRow.translatesAutoresizingMaskIntoConstraints = false
        injectButton = makeButton("一键注入（纯 RAM）", action: #selector(injectClicked), primary: true)
        refreshButton = makeButton("刷新状态", action: #selector(refreshClicked))
        quitButton = makeButton("安全卸载", action: #selector(quitClicked))
        openLogButton = makeButton("打开日志", action: #selector(openLogClicked))
        let secondaryStack = NSStackView(views: [refreshButton, quitButton, openLogButton])
        secondaryStack.orientation = .horizontal
        secondaryStack.alignment = .centerY
        secondaryStack.spacing = 8
        secondaryStack.translatesAutoresizingMaskIntoConstraints = false
        buttonRow.addSubview(injectButton)
        buttonRow.addSubview(secondaryStack)
        NSLayoutConstraint.activate([
            injectButton.leadingAnchor.constraint(equalTo: buttonRow.leadingAnchor),
            injectButton.topAnchor.constraint(equalTo: buttonRow.topAnchor),
            injectButton.bottomAnchor.constraint(equalTo: buttonRow.bottomAnchor),
            secondaryStack.trailingAnchor.constraint(equalTo: buttonRow.trailingAnchor),
            secondaryStack.centerYAnchor.constraint(equalTo: injectButton.centerYAnchor),
            injectButton.trailingAnchor.constraint(lessThanOrEqualTo: secondaryStack.leadingAnchor, constant: -12),
        ])
        addFullWidth(buttonRow, to: main)

        helperLabel = makeLabel(
            "使用前：用 USB 连接相机并开机。只有从 Mass Storage 切换到 Service Mode 时会弹出一次系统管理员授权（输入一次密码）；之后以普通用户权限写入相机 RAM，不写闪存。",
            size: 12.5,
            weight: .regular,
            color: palette.secondaryText
        )
        addFullWidth(helperLabel, to: main)

        outcomeLabel = makeLabel("", size: 13.5, weight: .medium)
        outcomeLabel.isHidden = true
        addFullWidth(outcomeLabel, to: main)

        let logHeader = makeLabel("运行日志（实时）", size: 13, weight: .semibold, color: palette.primaryText)
        logHeaderLabel = logHeader
        addFullWidth(logHeader, to: main)

        let scroll = NSScrollView()
        scroll.translatesAutoresizingMaskIntoConstraints = false
        scroll.hasVerticalScroller = true
        scroll.autohidesScrollers = true
        scroll.borderType = .noBorder
        scroll.drawsBackground = true
        scroll.backgroundColor = palette.logBackground
        scroll.wantsLayer = true
        scroll.layer?.cornerRadius = 14
        scroll.layer?.masksToBounds = true
        scroll.layer?.borderWidth = 1
        scroll.layer?.borderColor = palette.logBorder.cgColor
        scroll.heightAnchor.constraint(greaterThanOrEqualToConstant: 220).isActive = true
        scroll.setContentHuggingPriority(.defaultLow, for: .vertical)
        scroll.setContentCompressionResistancePriority(.defaultLow, for: .vertical)
        logScroll = scroll

        let textView = NSTextView()
        textView.isEditable = false
        textView.isSelectable = true
        textView.isRichText = false
        textView.drawsBackground = true
        textView.backgroundColor = palette.logBackground
        textView.textColor = palette.logText
        textView.font = logFont
        textView.textContainerInset = NSSize(width: 10, height: 10)
        textView.isVerticallyResizable = true
        textView.isHorizontallyResizable = false
        textView.autoresizingMask = [.width]
        textView.minSize = NSSize(width: 0, height: 0)
        textView.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        textView.textContainer?.widthTracksTextView = true
        textView.textContainer?.containerSize = NSSize(width: 100, height: CGFloat.greatestFiniteMagnitude)
        scroll.documentView = textView
        logView = textView
        addFullWidth(scroll, to: main)

        let footer = makeLabel("macOS 适配：Hxxx · 基于 A7R3 拓展菜单（GPL-3.0）", size: 11, weight: .regular, color: palette.tertiaryText)
        footer.alignment = .center
        footerLabel = footer
        addFullWidth(footer, to: main)

        main.setCustomSpacing(18, after: header)
        main.setCustomSpacing(10, after: buttonRow)
        main.setCustomSpacing(8, after: logHeader)

        content.layoutSubtreeIfNeeded()
        updateWrappingWidths()
        render()
    }

    private func makeStatusCard() -> NSView {
        let card = CardView()
        card.translatesAutoresizingMaskIntoConstraints = false
        cardView = card

        let indicator = NSView()
        indicator.translatesAutoresizingMaskIntoConstraints = false
        card.addSubview(indicator)

        statusDot = makeLabel("●", size: 22, weight: .bold, color: palette.tertiaryText)
        statusDot.maximumNumberOfLines = 1
        statusDot.alignment = .center
        indicator.addSubview(statusDot)

        spinner = NSProgressIndicator()
        spinner.translatesAutoresizingMaskIntoConstraints = false
        spinner.style = .spinning
        spinner.controlSize = .small
        spinner.isIndeterminate = true
        spinner.isDisplayedWhenStopped = false
        indicator.addSubview(spinner)

        statusTitle = makeLabel("正在检测相机…", size: 21, weight: .semibold, color: palette.primaryText)
        statusTitle.maximumNumberOfLines = 1
        statusTitle.lineBreakMode = .byTruncatingTail
        card.addSubview(statusTitle)

        statusDetail = makeLabel("请保持相机开机，并通过 USB 连接。", size: 12.5, weight: .regular, color: palette.secondaryText)
        card.addSubview(statusDetail)

        NSLayoutConstraint.activate([
            indicator.leadingAnchor.constraint(equalTo: card.leadingAnchor, constant: 20),
            indicator.centerYAnchor.constraint(equalTo: card.centerYAnchor),
            indicator.widthAnchor.constraint(equalToConstant: 26),
            indicator.heightAnchor.constraint(equalToConstant: 26),
            statusDot.centerXAnchor.constraint(equalTo: indicator.centerXAnchor),
            statusDot.centerYAnchor.constraint(equalTo: indicator.centerYAnchor),
            spinner.centerXAnchor.constraint(equalTo: indicator.centerXAnchor),
            spinner.centerYAnchor.constraint(equalTo: indicator.centerYAnchor),
            spinner.widthAnchor.constraint(equalToConstant: 20),
            spinner.heightAnchor.constraint(equalToConstant: 20),
            statusTitle.leadingAnchor.constraint(equalTo: indicator.trailingAnchor, constant: 8),
            statusTitle.trailingAnchor.constraint(equalTo: card.trailingAnchor, constant: -20),
            statusTitle.topAnchor.constraint(equalTo: card.topAnchor, constant: 16),
            statusDetail.leadingAnchor.constraint(equalTo: statusTitle.leadingAnchor),
            statusDetail.trailingAnchor.constraint(equalTo: card.trailingAnchor, constant: -20),
            statusDetail.topAnchor.constraint(equalTo: statusTitle.bottomAnchor, constant: 4),
            statusDetail.bottomAnchor.constraint(equalTo: card.bottomAnchor, constant: -16),
        ])
        return card
    }

    func windowDidResize(_ notification: Notification) {
        updateWrappingWidths()
    }

    private func updateWrappingWidths() {
        let width = max(300, (window.contentView?.bounds.width ?? 900) - 52)
        helperLabel.preferredMaxLayoutWidth = width
        outcomeLabel.preferredMaxLayoutWidth = width
        statusDetail.preferredMaxLayoutWidth = max(200, width - 74)
    }

    // MARK: - Rendering

    private func render() {
        var showSpinner = false
        let p = palette
        let surface = cardSurface(for: cameraState)
        cardView?.fillColor = surface.fill
        cardView?.strokeColor = surface.stroke

        if busy {
            showSpinner = true
            statusTitle.stringValue = busyHeadline
            statusDetail.stringValue = busyMessage
            statusDot.textColor = p.tertiaryText
        } else {
            switch cameraState {
            case .checking:
                showSpinner = true
                statusTitle.stringValue = "正在检测相机…"
                statusDetail.stringValue = "请保持相机开机，并通过 USB 连接。"
                statusDot.textColor = p.tertiaryText
            case .noCamera:
                statusTitle.stringValue = "未检测到相机"
                statusDetail.stringValue = "请确认相机已开机、USB 线已连接（Mass Storage 或 Service Mode）。"
                statusDot.textColor = p.tertiaryText
            case .massStorage:
                statusTitle.stringValue = "已连接 · Mass Storage（054c:0bff）"
                statusDetail.stringValue = "需要先切换到 Service Mode；若出现系统授权对话框，请输入 Mac 管理员密码（仅此一次）。"
                statusDot.textColor = p.accent
            case .serviceMode(let pid):
                statusTitle.stringValue = "已连接 · Service Mode（\(pid)）"
                statusDetail.stringValue = "相机已就绪，可直接写入 RAM；本次不会请求管理员授权。"
                statusDot.textColor = p.success
            case .failed(let message):
                statusTitle.stringValue = "检测失败"
                statusDetail.stringValue = message
                statusDot.textColor = p.danger
            }
        }

        spinner.isHidden = !showSpinner
        statusDot.isHidden = showSpinner
        if showSpinner {
            spinner.startAnimation(nil)
        } else {
            spinner.stopAnimation(nil)
        }

        injectButton.isEnabled = !busy && cameraState.canInject
        refreshButton.isEnabled = !busy
        quitButton.isEnabled = !busy && cameraState.isServiceMode
        openLogButton.isEnabled = !busy && logURL != nil
    }

    private func showOutcome(_ text: String, tone: OutcomeTone = .neutral) {
        outcomeTone = tone
        outcomeLabel.stringValue = text
        outcomeLabel.textColor = outcomeColor(for: tone)
        outcomeLabel.isHidden = false
        rootStack.layoutSubtreeIfNeeded()
        window.contentView?.layoutSubtreeIfNeeded()
    }

    private func clearOutcome() {
        outcomeTone = .neutral
        outcomeLabel.stringValue = ""
        outcomeLabel.isHidden = true
        rootStack.layoutSubtreeIfNeeded()
        window.contentView?.layoutSubtreeIfNeeded()
    }

    // MARK: - Logging

    private func appendLog(_ text: String) {
        guard let logView = logView else { return }
        let stamp = AppDelegate.clockFormatter.string(from: Date())
        let full = "[\(stamp)] \(text)\n"
        let attributes: [NSAttributedString.Key: Any] = [
            .font: logFont,
            .foregroundColor: palette.logText,
        ]
        logView.textStorage?.append(NSAttributedString(string: full, attributes: attributes))
        let end = (logView.string as NSString).length
        logView.scrollRangeToVisible(NSRange(location: end, length: 0))
        if let handle = logHandle {
            try? handle.write(contentsOf: Data(full.utf8))
        }
    }

    // MARK: - Detection

    private func timerFired() {
        if busy || detecting { return }
        refreshCameraState(showChecking: false)
    }

    private func refreshCameraState(showChecking: Bool) {
        guard !busy, !detecting else { return }
        detecting = true
        let helperPath = helperURL.path

        if showChecking {
            cameraState = .checking
            render()
        }

        DispatchQueue.global(qos: .utility).async { [weak self] in
            let result = AppDelegate.runAndCollect(executable: helperPath, arguments: ["--dry"])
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
        render()
    }

    private func conciseError(_ text: String) -> String? {
        let lines = text
            .split(whereSeparator: { $0.isNewline })
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
        guard let last = lines.last else { return nil }
        return String(last.prefix(300))
    }

    // MARK: - Button actions

    @objc private func injectClicked() {
        beginInjection()
    }

    @objc private func refreshClicked() {
        refreshCameraState(showChecking: true)
    }

    @objc private func quitClicked() {
        beginQuit()
    }

    @objc private func openLogClicked() {
        guard let url = logURL else { return }
        NSWorkspace.shared.open(url)
    }

    // MARK: - Injection flow

    private func beginInjection() {
        guard !busy, !detecting else { return }
        guard cameraState.canInject else { return }

        busy = true
        clearOutcome()
        let isMassStorage: Bool
        if case .massStorage = cameraState {
            isMassStorage = true
        } else {
            isMassStorage = false
        }

        if isMassStorage {
            busyHeadline = "正在切换到 Service Mode…"
            busyMessage = "请在系统授权对话框中输入 Mac 管理员密码（仅此一次）；完成后会自动写入相机 RAM。"
            render()
            appendLog("— 相机处于 Mass Storage，开始切换到 Service Mode")
            switchToServiceMode { [weak self] outcome in
                guard let self = self else { return }
                switch outcome {
                case .success(let text):
                    self.logSwitchOutput(text)
                    let lower = text.lowercased()
                    let pid = lower.contains("054c:02a9") ? "054c:02a9" : "054c:0336"
                    self.cameraState = .serviceMode(pid)
                    self.appendLog("— 已进入 Service Mode，准备开始纯 RAM 注入")
                    self.render()
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.6) { [weak self] in
                        self?.startDeploy()
                    }
                case .cancelled:
                    self.finishWithoutRefresh(
                        with: "已取消管理员授权，没有写入任何内容。",
                        tone: .neutral
                    )
                case .failed(let message):
                    self.appendLog("切换失败：\(message)")
                    self.finishWithoutRefresh(
                        with: "未能切换到 Service Mode：\(message)",
                        tone: .danger
                    )
                }
            }
        } else {
            startDeploy()
        }
    }

    private func logSwitchOutput(_ text: String) {
        for rawLine in text.split(whereSeparator: { $0.isNewline }) {
            let line = rawLine.trimmingCharacters(in: .whitespaces)
            if !line.isEmpty {
                appendLog("[switch_senser] \(line)")
            }
        }
    }

    private func startDeploy() {
        busy = true
        busyHeadline = "正在写入相机 RAM…"
        busyMessage = "正在部署纯 RAM 拓展菜单（含 LUT 模块）。请勿关闭相机、拔线或退出。"
        render()
        appendLog("— 开始纯 RAM 注入（deploy）")

        runConsole(["deploy"]) { [weak self] status, startupError in
            guard let self = self else { return }
            self.busy = false

            if status == 0 {
                self.showOutcome(
                    "✓ 注入完成！按相机 MENU → 顶栏第 7 大类「拓展菜单」。\n关闭相机或点「安全卸载」即可还原；没有写入相机闪存。",
                    tone: .success
                )
                self.appendLog("✓ 部署完成。请在相机上按 MENU 查看第 7 大类「拓展菜单」。")
            } else {
                let detail = self.conciseError(self.actionOutput) ?? startupError ?? "请查看下方运行日志。"
                self.showOutcome(
                    "注入失败（退出码 \(status)）。\n\(detail)",
                    tone: .danger
                )
                self.appendLog("✗ 注入失败（退出码 \(status)）。")
            }

            self.render()
            self.refreshCameraState(showChecking: true)
        }
    }

    private func beginQuit() {
        guard !busy, !detecting, cameraState.isServiceMode else { return }

        busy = true
        clearOutcome()
        busyHeadline = "正在安全卸载…"
        busyMessage = "正在通知相机中的拓展菜单退出并等待恢复全部原生钩子。请勿断电或拔线。"
        render()
        appendLog("— 开始安全卸载（quit）")

        runConsole(["quit"]) { [weak self] status, startupError in
            guard let self = self else { return }
            let noInstance = self.actionOutput.contains("无需卸载")
            let successMarker = self.actionOutput.contains("已安全卸载并恢复全部原生钩子")
            self.busy = false

            if status == 0 {
                if noInstance {
                    self.showOutcome("当前没有运行中的拓展菜单实例，无需卸载。", tone: .neutral)
                } else if successMarker {
                    self.showOutcome(
                        "✓ 已安全卸载并恢复原生钩子。\n相机仍处于 Service Mode；重启相机即可回到正常模式。",
                        tone: .success
                    )
                } else {
                    self.showOutcome("卸载命令已完成。请查看下方运行日志确认结果。", tone: .neutral)
                }
            } else {
                let detail = self.conciseError(self.actionOutput) ?? startupError ?? "请查看下方运行日志。"
                self.showOutcome("卸载失败（退出码 \(status)）。\n\(detail)", tone: .danger)
                self.appendLog("✗ 卸载失败（退出码 \(status)）。")
            }

            self.render()
            self.refreshCameraState(showChecking: true)
        }
    }

    private func finishWithoutRefresh(with text: String, tone: OutcomeTone = .neutral) {
        busy = false
        showOutcome(text, tone: tone)
        render()
        refreshCameraState(showChecking: false)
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
            let sudo = AppDelegate.runAndCollect(
                executable: "/usr/bin/sudo",
                arguments: ["-n", helperPath]
            )
            let sudoLower = sudo.text.lowercased()
            if sudo.status == 0 && (sudoLower.contains("service_mode_ok") || sudoLower.contains("already_service")) {
                DispatchQueue.main.async { completion(.success(sudo.text)) }
                return
            }

            // A single native macOS administrator dialog, only for the USB mode switch.
            let osa = AppDelegate.runAndCollect(
                executable: "/usr/bin/osascript",
                arguments: [
                    "-e", "on run argv",
                    "-e", "do shell script (quoted form of item 1 of argv) with administrator privileges with prompt \"A7R3 一键注入 需要一次管理员授权，把相机 USB 接口从 Mass Storage 切换到 Service Mode。此操作只切换 USB 模式，不写入相机存储。\"",
                    "-e", "end run",
                    "--", helperPath,
                ]
            )
            let osaLower = osa.text.lowercased()
            DispatchQueue.main.async {
                if osa.status == 0 {
                    if osaLower.contains("service_mode_ok") || osaLower.contains("already_service") {
                        completion(.success(osa.text))
                    } else {
                        completion(.failed(AppDelegate.shortSummary(osa.text, fallback: "系统授权脚本已结束，但未确认进入 Service Mode。")))
                    }
                } else if osaLower.contains("-128") || osaLower.contains("cancel") || osaLower.contains("取消") || osaLower.contains("not authori") || osaLower.contains("denied") {
                    completion(.cancelled)
                } else {
                    completion(.failed(AppDelegate.shortSummary(osa.text, fallback: "管理员授权失败（退出码 \(osa.status)）。")))
                }
            }
        }
    }

    private static func shortSummary(_ text: String, fallback: String) -> String {
        let lines = text
            .split(whereSeparator: { $0.isNewline })
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
        guard !lines.isEmpty else { return fallback }
        return String(lines.suffix(2).joined(separator: " ").prefix(400))
    }

    // MARK: - Subprocesses

    private static func runAndCollect(executable: String, arguments: [String]) -> (status: Int32, text: String) {
        let p = Process()
        p.executableURL = URL(fileURLWithPath: executable)
        p.arguments = arguments
        p.standardInput = FileHandle.nullDevice
        let pipe = Pipe()
        p.standardOutput = pipe
        p.standardError = pipe
        do {
            try p.run()
        } catch {
            return (-1, "无法启动 \(executable): \(error.localizedDescription)")
        }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        p.waitUntilExit()
        return (p.terminationStatus, String(decoding: data, as: UTF8.self))
    }

    private func findPython() -> URL? {
        var candidates: [String] = []
        if let envPython = ProcessInfo.processInfo.environment["A7R3_PYTHON"], !envPython.isEmpty {
            candidates.append((envPython as NSString).expandingTildeInPath)
        }
        let versions = ["3.14", "3.13", "3.12", "3.11", "3.10"]
        for v in versions {
            candidates.append("/Library/Frameworks/Python.framework/Versions/\(v)/bin/python3")
        }
        candidates.append("/Library/Frameworks/Python.framework/Versions/Current/bin/python3")
        for v in versions {
            candidates.append("/opt/homebrew/bin/python\(v)")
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

    private func runConsole(_ arguments: [String], completion: @escaping (Int32, String?) -> Void) {
        guard let python = findPython() else {
            DispatchQueue.main.async {
                completion(-1, "找不到可用的 Python 3。请安装 Python 3.10+（推荐 Python 3.14）。")
            }
            return
        }
        let script = consoleScriptURL
        guard fm.fileExists(atPath: script.path) else {
            DispatchQueue.main.async { completion(-1, "应用资源不完整：缺少 \(script.lastPathComponent)。") }
            return
        }

        var env = ProcessInfo.processInfo.environment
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

        let p = Process()
        p.executableURL = python
        p.arguments = ["-u", script.path] + arguments
        p.currentDirectoryURL = repoURL
        p.environment = env
        p.standardInput = FileHandle.nullDevice
        let pipe = Pipe()
        p.standardOutput = pipe
        p.standardError = pipe
        actionOutput = ""

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            do {
                try p.run()
            } catch {
                DispatchQueue.main.async {
                    completion(-1, "无法启动 Python：\(error.localizedDescription)")
                }
                return
            }

            let handle = pipe.fileHandleForReading
            var pending: [UInt8] = []
            while true {
                let data = handle.availableData
                if data.isEmpty { break }
                pending.append(contentsOf: data)
                while let newlineIndex = pending.firstIndex(of: 0x0A) {
                    let lineBytes = pending[pending.startIndex..<newlineIndex]
                    pending.removeSubrange(pending.startIndex...newlineIndex)
                    var line = String(decoding: lineBytes, as: UTF8.self)
                    if line.hasSuffix("\r") { line.removeLast() }
                    DispatchQueue.main.async {
                        self?.consumeOutputLine(line)
                    }
                }
            }
            if !pending.isEmpty {
                var line = String(decoding: pending, as: UTF8.self)
                if line.hasSuffix("\r") { line.removeLast() }
                DispatchQueue.main.async {
                    self?.consumeOutputLine(line)
                }
            }
            p.waitUntilExit()
            let status = p.terminationStatus
            DispatchQueue.main.async {
                completion(status, nil)
            }
        }
    }

    private func consumeOutputLine(_ raw: String) {
        var line = raw
        if line.hasSuffix("\r") { line.removeLast() }
        actionOutput += line + "\n"
        if line.trimmingCharacters(in: .whitespaces).isEmpty { return }
        appendLog(line)
    }
}
