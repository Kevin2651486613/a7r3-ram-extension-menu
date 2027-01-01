import AppKit
import SwiftUI

extension Color {
    init(hex: UInt32, opacity: Double = 1) {
        self.init(
            .sRGB,
            red: Double((hex >> 16) & 0xFF) / 255,
            green: Double((hex >> 8) & 0xFF) / 255,
            blue: Double(hex & 0xFF) / 255,
            opacity: opacity)
    }
}

extension NSColor {
    convenience init(hex: UInt32) {
        self.init(
            srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
            green: CGFloat((hex >> 8) & 0xFF) / 255,
            blue: CGFloat(hex & 0xFF) / 255,
            alpha: 1)
    }
}

/// 与拾影同一套色板：白天是纸面，夜里是暗房，跟随系统外观自动切换。
private func adaptive(light: UInt32, dark: UInt32) -> Color {
    Color(nsColor: NSColor(name: nil) { appearance in
        let isDark = appearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
        return NSColor(hex: isDark ? dark : light)
    })
}

enum Theme {
    static let canvas = adaptive(light: 0xF2EEE4, dark: 0x151310)
    static let sheet = adaptive(light: 0xFCFAF4, dark: 0x1D1A16)
    static let tint = adaptive(light: 0xEFE7D6, dark: 0x27231C)

    static let ink = adaptive(light: 0x1F1C17, dark: 0xEDE6D8)
    static let inkSecondary = adaptive(light: 0x6B6558, dark: 0xA69D8B)
    static let inkTertiary = adaptive(light: 0x817967, dark: 0x8C8372)

    static let hairline = adaptive(light: 0xE1DACA, dark: 0x2C2822)
    static let lineStrong = adaptive(light: 0xCFC5B1, dark: 0x3B352C)

    static let accent = adaptive(light: 0xC0452A, dark: 0xE2603C)
    static let accentHover = adaptive(light: 0xAB371F, dark: 0xEF7752)
    static let onAccent = adaptive(light: 0xFFF9F0, dark: 0x1B100B)
    static let danger = adaptive(light: 0xB23A22, dark: 0xF08D72)

    static let sealInk = Color(hex: 0xFFF6EC)

    static let canvasNSColor = NSColor(name: nil) { appearance in
        let isDark = appearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
        return NSColor(hex: isDark ? 0x151310 : 0xF2EEE4)
    }
}

extension Font {
    /// 宋体标题：只用于少量强调，界面其余部分仍然用系统字体。
    static func songti(_ size: CGFloat, black: Bool = false) -> Font {
        .custom(black ? "STSongti-SC-Black" : "STSongti-SC-Bold", size: size)
    }

    static func monoLabel(_ size: CGFloat = 10.5, weight: Font.Weight = .medium) -> Font {
        .system(size: size, weight: weight, design: .monospaced)
    }
}
